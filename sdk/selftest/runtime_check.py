"""OneOCR standalone runtime check WITHOUT models (Python 3.8+, standard library): can this machine load the package?
Meant for machines and CI runners that have no model folder (e.g. macOS / Windows ARM64 runners); the OCR check itself
is selftest.py (needs your model folder).

    python selftest/runtime_check.py

Checks: 1. the oneocr_core library loads and exports the C API; 2. the shipped ONNX Runtime library loads, its
version, and OrtApi version 17 (the one the engine asks for); 3. the system ICU the engine uses (Windows icu.dll,
Linux libicuuc.so.NN, macOS libicucore) has every function it needs, looked up the way the engine does; 4. oc_create
with a missing model folder returns an error (no crash). Exit code 0 when every check passes."""
import ctypes
import glob
import os
import platform
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PKG = os.path.dirname(HERE)
WIN, MAC = sys.platform == "win32", sys.platform == "darwin"
LIBDIR = os.path.join(PKG, "bin" if WIN else "lib")
API = ["oc_create", "oc_set_threads", "oc_set_mode", "oc_run", "oc_free", "oc_error", "oc_last_error", "oc_destroy"]
ICU_REQUIRED = ["ubidi_open", "ubidi_close", "ubidi_setReorderingMode", "ubidi_setReorderingOptions", "ubidi_setPara",
                "ubidi_getResultLength", "ubidi_writeReordered", "ubidi_getVisualMap", "ublock_getCode", "ubrk_open",
                "ubrk_close", "ubrk_first", "ubrk_next", "unorm2_getNFCInstance", "unorm2_normalize"]
ICU_OPTIONAL = ["unorm2_getNFDInstance", "u_charType", "u_getIntPropertyValue", "u_hasBinaryProperty", "u_strToLower",
                "u_strToUpper"]
results = []


def check(name, ok, detail=""):
    results.append(ok)
    print(f"{'PASS' if ok else 'FAIL'}  {name}{': ' + str(detail) if detail else ''}")


def load(path):
    return ctypes.WinDLL(path) if WIN else ctypes.CDLL(path)


def sym(lib, name):
    try:
        return getattr(lib, name)
    except AttributeError:
        return None


def main():
    print(f"{platform.system()} {platform.release()} {platform.machine()}, Python {platform.python_version()}")
    core_name = {"win32": "oneocr_core.dll", "darwin": "oneocr_core.dylib"}.get(sys.platform, "oneocr_core.so")
    core_path = os.path.join(LIBDIR, core_name)
    try:
        core = ctypes.CDLL(core_path)
        missing = [f for f in API if sym(core, f) is None]
        check("oneocr_core loads and exports the C API", not missing, core_path + (f" (missing {missing})" if missing else ""))
    except OSError as e:
        core = None
        check("oneocr_core loads", False, e)
    pats = ["onnxruntime.dll"] if WIN else ["libonnxruntime.*.dylib"] if MAC else ["libonnxruntime.so.*"]
    ort = next((p for pat in pats for p in sorted(glob.glob(os.path.join(LIBDIR, pat))) if not os.path.islink(p)), None)
    try:
        o = ctypes.CDLL(ort)
        o.OrtGetApiBase.restype = ctypes.c_void_p
        base = o.OrtGetApiBase()
        fns = ctypes.cast(base, ctypes.POINTER(ctypes.c_void_p))
        get_api = ctypes.CFUNCTYPE(ctypes.c_void_p, ctypes.c_uint32)(fns[0])
        get_ver = ctypes.CFUNCTYPE(ctypes.c_char_p)(fns[1])
        check("ONNX Runtime loads, OrtApi 17 available", bool(get_api(17)), f"{ort}, version {get_ver().decode()}")
    except (OSError, TypeError, AttributeError) as e:
        check("ONNX Runtime loads", False, f"{ort}: {e}")
    names = (["icu.dll", "icuuc.dll"] if WIN else ["/usr/lib/libicucore.dylib", "libicucore.dylib"] if MAC
             else ["libicuuc.so"] + [f"libicuuc.so.{v}" for v in range(90, 49, -1)])
    if os.environ.get("ONEOCR_ICU_LIB"):
        names.insert(0, os.environ["ONEOCR_ICU_LIB"])
    shipped = os.path.join(LIBDIR, "libicuuc.so.72")  # Linux packages: used by ./oneocr and sdk/python when the
    if not WIN and not MAC and os.path.exists(shipped):  # system has no ICU (a C / C++ program sets ONEOCR_ICU_LIB)
        names.append(shipped)
    found = None
    for n in names:
        try:
            lib = load(n)
        except OSError:
            continue
        sfx = next((s for s in [""] + [f"_{v}" for v in range(90, 39, -1)] if sym(lib, "ubidi_open" + s)), None)
        if sfx is None:
            continue
        miss = [f for f in ICU_REQUIRED if not sym(lib, f + sfx)]
        if miss:
            continue
        opt = [f for f in ICU_OPTIONAL if not sym(lib, f + sfx)]
        found = (n, sfx, opt)
        break
    check(("shipped" if found and found[0] == shipped else "system") + " ICU has the functions the engine needs",
          found is not None,
          f"{found[0]} (suffix '{found[1]}')" + (f", optional missing {found[2]}" if found and found[2] else "")
          if found else f"none of {names[:4]}...")
    if core is not None:
        core.oc_create.restype = ctypes.c_void_p
        core.oc_create.argtypes = [ctypes.c_char_p, ctypes.c_char_p, ctypes.c_int]
        core.oc_last_error.restype = ctypes.c_char_p
        h = core.oc_create(os.path.join(HERE, "no_such_model_dir").encode(), (ort or "").encode(), 1)
        err = (core.oc_last_error() or b"").decode("utf-8", "replace")
        check("oc_create on a missing model folder returns an error", not h and bool(err), err[:160])
    print("PASS" if all(results) else "FAIL")
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
