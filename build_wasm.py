"""Build oneocr_core for WebAssembly (port M3): build/wasm/oneocr.mjs + oneocr.wasm (ES module, pthreads + SIMD).

    python build_wasm.py [--jobs N] [--webgpu | --single]

--webgpu (port M4, research/port/M4_WEBGPU.md): build/wasm_gpu/oneocr_gpu.mjs + .wasm against ONNX Runtime 1.27's
WASM + WebGPU static library (G:\\tools\\ort_wasm_webgpu, ORT_WEBGPU_DIR=...) with JSPI: oc_create, oc_run and
ow_run_image return Promises there, and oc_set_mode(h, "webgpu", roles) puts model roles on the WebGPU EP. Browsers
only (Chrome / Edge with JSPI and WebGPU). Objects in build/wasm_gpu/obj (the library uses the new wasm exceptions).

--single (port M5, research/port/M5_RELEASE.md): build/wasm_st/oneocr_st.mjs + .wasm, the fallback for pages without
SharedArrayBuffer (not cross-origin isolated): no pthreads, against ONNX Runtime 1.27 built without
--enable_wasm_threads (G:\\tools\\ort_wasm_st, ORT_WASM_ST_LIB=...). The engine runs every line and model on the
calling thread (oc_create threads = 1; web/worker.js picks this build when SharedArrayBuffer is missing). Objects in
build/wasm_st/obj (ICU and libjpeg-turbo compiled without -pthread: the linker refuses atomics objects otherwise).

Needs (downloaded into G:\\tools, research/port/PLAN.md):
- emsdk 4.0.23 (ONNX Runtime 1.27's pinned version): G:\\tools\\ort_src\\cmake\\external\\emsdk (EMSDK=...)
- ONNX Runtime 1.27.0 built as a WASM static library (SIMD, threads, wasm exceptions):
  G:\\tools\\ort_wasm\\Release\\libonnxruntime_webassembly.a (ORT_WASM_LIB=...)
- ICU 72.1 source (Windows' icu.dll version) and a data package with only the Thai word break data:
  G:\\tools\\icu\\src\\icu\\source, G:\\tools\\icu\\thai\\icudt72l.dat (ICU_SRC=..., ICU_DAT=...)
ICU and libjpeg-turbo objects are cached in build/wasm/obj (rebuilt when their sources are newer).
The model is not part of the build: the page / test script writes the user's extracted/ folder into the module's
file system (PLAN.md section 11)."""
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
EMSDK = os.environ.get("EMSDK", r"G:\tools\ort_src\cmake\external\emsdk")
ORT_LIB = os.environ.get("ORT_WASM_LIB", r"G:\tools\ort_wasm\Release\libonnxruntime_webassembly.a")
ORT_INC = os.environ.get("ORT_INC", r"G:\tools\ort_src\include\onnxruntime\core\session")
ICU_SRC = os.environ.get("ICU_SRC", r"G:\tools\icu\src\icu\source")
ICU_DAT = os.environ.get("ICU_DAT", r"G:\tools\icu\thai\icudt72l.dat")
OUT = os.path.join(HERE, "build", "wasm")
OBJ = os.path.join(OUT, "obj")
JPEG = os.path.join(HERE, "third_party", "libjpeg-turbo")
# code generation shared by every object: the ORT library is built with the same (SIMD, pthreads, wasm exceptions)
CODEGEN = ["-O3", "-msimd128", "-pthread", "-fwasm-exceptions", "-ffp-contract=off", "-fno-fast-math"]
EXPORTS = ["oc_create", "oc_run", "oc_error", "oc_last_error", "oc_free", "oc_destroy", "oc_set_threads", "oc_set_mode",
           "ow_run_image", "ow_version", "malloc", "free"]


def env():
    e = dict(os.environ)
    e["EMSDK"] = EMSDK
    e["EM_CONFIG"] = os.path.join(EMSDK, ".emscripten")
    e["EM_CACHE"] = os.path.join(EMSDK, "upstream", "emscripten", "cache")
    return e


def tool(name):
    py = os.path.join(EMSDK, "python", "3.13.3_64bit", "python.exe")
    return [py if os.path.exists(py) else sys.executable, os.path.join(EMSDK, "upstream", "emscripten", name + ".py")]


def run(cmd):
    r = subprocess.run(cmd, env=env(), capture_output=True, text=True)
    if r.returncode != 0:
        print(" ".join(cmd[-6:]))
        print((r.stdout + r.stderr)[-4000:])
    return r.returncode == 0


def objects(name, sources, flags, jobs, deps=()):
    """Compile sources (C or C++) to build/wasm/obj/<name>/*.o, skipping objects newer than their source and every
    file in deps (the files a source includes); their paths or None."""
    d = os.path.join(OBJ, name)
    os.makedirs(d, exist_ok=True)
    dep_t = max((os.path.getmtime(p) for p in deps), default=0)

    def one(src):
        o = os.path.join(d, os.path.splitext(os.path.basename(src))[0] + ".o")
        if os.path.exists(o) and os.path.getmtime(o) >= max(os.path.getmtime(src), dep_t):
            return o
        cc = tool("em++" if src.endswith(".cpp") else "emcc")
        return o if run(cc + CODEGEN + flags + ["-c", src, "-o", o]) else None

    with ThreadPoolExecutor(jobs) as ex:
        objs = list(ex.map(one, sources))
    return None if any(o is None for o in objs) else objs


def icu_data_inc():
    """build/wasm/icu_data.inc: the ICU data package as C array initialisers."""
    p = os.path.join(OUT, "icu_data.inc")
    if os.path.exists(p) and os.path.getmtime(p) >= os.path.getmtime(ICU_DAT):
        return p
    data = open(ICU_DAT, "rb").read()
    with open(p, "w") as f:
        for i in range(0, len(data), 32):
            f.write(",".join(str(b) for b in data[i:i + 32]) + ",\n")
    return p


def main(argv):
    global ORT_LIB, OUT, OBJ, CODEGEN
    jobs = int(argv[argv.index("--jobs") + 1]) if "--jobs" in argv else max(1, min(6, os.cpu_count() or 1))
    gpu = "--webgpu" in argv
    single = "--single" in argv
    if gpu and single:
        sys.exit("--webgpu and --single are separate builds")
    gpu_link, core_def, out_name, envs = [], [], "oneocr.mjs", "web,worker,node"
    pool = ["-sPTHREAD_POOL_SIZE=Module['oneocrPool']||Math.min(48,((globalThis.navigator&&navigator.hardwareConcurrency)||8)*3)"]
    if single:
        ORT_LIB = os.environ.get("ORT_WASM_ST_LIB", r"G:\tools\ort_wasm_st\Release\libonnxruntime_webassembly.a")
        OUT = os.path.join(HERE, "build", "wasm_st")
        OBJ = os.path.join(OUT, "obj")
        CODEGEN = [f for f in CODEGEN if f != "-pthread"]
        out_name, pool = "oneocr_st.mjs", []
    if gpu:
        ort = os.environ.get("ORT_WEBGPU_DIR", r"G:\tools\ort_wasm_webgpu\Release")
        ORT_LIB = os.path.join(ort, "libonnxruntime_webassembly.a")
        OUT = os.path.join(HERE, "build", "wasm_gpu")
        OBJ = os.path.join(OUT, "obj")
        CODEGEN = CODEGEN + ["-sWASM_LEGACY_EXCEPTIONS=0"]
        dsrc = os.path.join(ort, "_deps", "dawn-src", "third_party", "emdawnwebgpu")
        dgen = os.path.join(ort, "_deps", "dawn-build", "gen", "src", "emdawnwebgpu")
        js = [os.path.join(dgen, f"library_webgpu_{k}.js") for k in ("enum_tables", "generated_sig_info",
                                                                      "generated_struct_info")]
        js.append(os.path.join(dsrc, "pkg", "webgpu", "src", "library_webgpu.js"))
        dawn = os.path.join(ort, "_deps", "dawn-build", "src", "emdawnwebgpu", "libemdawnwebgpu_c.a")
        miss = [p for p in js + [dawn] if not os.path.exists(p)]
        if miss:
            sys.exit(f"missing Dawn files {miss}")
        gpu_link = [dawn, "-sJSPI=1", "-sJSPI_EXPORTS=['oc_create','oc_run','ow_run_image']"] + [
            f"--js-library={p}" for p in js]
        core_def, out_name, envs = ["-DONEOCR_WEBGPU"], "oneocr_gpu.mjs", "web,worker"
    for p, what in ((ORT_LIB, "ONNX Runtime WASM static library"), (ICU_SRC, "ICU 72.1 source"),
                    (ICU_DAT, "ICU data package"), (os.path.join(EMSDK, ".emscripten"), "activated emsdk")):
        if not os.path.exists(p):
            sys.exit(f"missing {what}: {p}")
    os.makedirs(OUT, exist_ok=True)
    common = os.path.join(ICU_SRC, "common")
    icu_srcs = sorted(os.path.join(common, f) for f in os.listdir(common) if f.endswith(".cpp")) + [
        os.path.join(ICU_SRC, "stubdata", "stubdata.cpp")]
    icu = objects("icu", icu_srcs, ["-std=c++17", "-DU_COMMON_IMPLEMENTATION=1", "-DU_STATIC_IMPLEMENTATION",
                                    "-DU_USING_ICU_NAMESPACE=0", "-DU_NO_DEFAULT_INCLUDE_UTF_HEADERS=1",
                                    "-DUNISTR_FROM_CHAR_EXPLICIT=explicit", "-DUNISTR_FROM_STRING_EXPLICIT=explicit",
                                    "-Wno-deprecated-declarations", f"-I{common}"], jobs)
    if icu is None:
        sys.exit("ICU build failed")
    jpeg_srcs = [os.path.join(JPEG, s) for s in open(os.path.join(JPEG, "sources.txt")).read().split()]
    jpeg = objects("jpeg", jpeg_srcs, [f"-I{os.path.join(JPEG, 'config')}", f"-I{os.path.join(JPEG, 'src')}"], jobs)
    if jpeg is None:
        sys.exit("libjpeg-turbo build failed")
    inc = icu_data_inc()
    core = objects("core", [os.path.join(HERE, "core", "web.cpp")], core_def + [
        "-std=c++17", "-DONEOCR_ORT_STATIC", "-DONEOCR_ICU_STATIC", f'-DONEOCR_ICU_DATA_INC="{inc.replace(os.sep, "/")}"',
        "-DU_STATIC_IMPLEMENTATION", f"-I{common}", f"-I{os.path.join(JPEG, 'config')}",
        f"-I{os.path.join(JPEG, 'src')}"], 1,
        deps=[os.path.join(HERE, "oneocr_core.cpp"), os.path.join(HERE, "oneocr_native.cpp"), inc] + [
            os.path.join(HERE, "core", f) for f in os.listdir(os.path.join(HERE, "core")) if f.endswith(".inc")])
    if core is None:
        sys.exit("core build failed")
    out = os.path.join(OUT, out_name)
    link = tool("em++") + CODEGEN + core + icu + jpeg + [ORT_LIB] + gpu_link + ["-o", out,
        "-sMODULARIZE=1", "-sEXPORT_ES6=1", "-sEXPORT_NAME=OneOCRModule", f"-sENVIRONMENT={envs}",
        "-sALLOW_MEMORY_GROWTH=1", "-sMAXIMUM_MEMORY=4GB", f"-sINITIAL_MEMORY={os.environ.get('ONEOCR_WASM_INITIAL_MB', '256')}MB", "-sSTACK_SIZE=5MB",
        # pthread Workers started with the module (`pool`): Module.oneocrPool when the page gives one (web/worker.js:
        # 2 * threads + 2, the most the engine uses), else hardwareConcurrency * 3 (at most 48); none in --single
        *pool,
        "-sEXPORTED_FUNCTIONS=" + ",".join("_" + f for f in EXPORTS),
        "-sEXPORTED_RUNTIME_METHODS=FS,UTF8ToString,stringToUTF8,lengthBytesUTF8,HEAPU8,ENV",
        "-sFORCE_FILESYSTEM=1", "-sWASM_BIGINT=1",
        "-lworkerfs.js"]  # (web/worker.js mounts a picked model folder's File objects instead of copying them)
    if not run(link):
        sys.exit("link failed")
    for f in (out_name, out_name[:-4] + ".wasm"):
        p = os.path.join(OUT, f)
        print(f"built {p} ({os.path.getsize(p):,} B)")


if __name__ == "__main__":
    main(sys.argv[1:])
