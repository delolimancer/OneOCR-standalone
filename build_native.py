"""Build oneocr_native (the optional C++ speed-up loaded by oneocr_onnx.py).

    python build_native.py                      # this machine -> oneocr_native.dll / .so / .dylib next to this file
    python build_native.py --target T [T ...]   # cross builds -> build/<T>/oneocr_native.<ext>
    python build_native.py --target all
    python build_native.py --core [...]         # the full C++ engine (oneocr_core.cpp) instead, same options
    python build_native.py --cli [...]          # oneocr_cli: the engine as a command (core/cli.cpp), same options

Targets: win-x64, win-arm64, linux-x64, linux-arm64, macos-x64, macos-arm64.

Windows: MSVC (Visual Studio / Build Tools with the C++ workload, found through vswhere), linked to the shared CRT
(/MD) so cos/sin/atan2 come from the same ucrtbase.dll as Python's math module. win-arm64 is cross-compiled with the
newest MSVC toolset that has the ARM64 libraries (vcvarsall x64_arm64 -vcvars_ver=...).
Linux / macOS on this machine: zig (clang with its own libc / libc++; ZIG=path, else G:\\tools\\zig-*\\zig.exe, else
zig on PATH). Linux targets glibc 2.17, macOS 11.0. On a Linux / macOS machine without --target: g++ or clang++.
Flags keep IEEE float semantics: no fast-math and no fused multiply-add contraction, so the library reproduces the
Python reference bit for bit (the explicit std::fma / std::fmaf calls are the DLL's own fused operations)."""
import glob
import os
import platform
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
LIB = "oneocr_native"  # --core: "oneocr_core", --cli: "oneocr_cli"
EXE = False  # --cli: an executable
SRC = os.path.join(HERE, "oneocr_native.cpp")
TARGETS = ("win-x64", "win-arm64", "linux-x64", "linux-arm64", "macos-x64", "macos-arm64")
ZIG_TRIPLE = {"linux-x64": "x86_64-linux-gnu.2.17", "linux-arm64": "aarch64-linux-gnu.2.17",
              "macos-x64": "x86_64-macos.11.0", "macos-arm64": "aarch64-macos.11.0"}
GCC_FLAGS = ["-O2", "-std=c++17", "-shared", "-fPIC", "-ffp-contract=off", "-fno-fast-math", "-pthread"]


JPEG = os.path.join(HERE, "third_party", "libjpeg-turbo")  # (--cli) libjpeg-turbo's decoder, compiled in


def _jpeg_sources():
    if not EXE:
        return []
    return [os.path.join(JPEG, s) for s in open(os.path.join(JPEG, "sources.txt")).read().split()]


def _jpeg_inc():
    return [os.path.join(JPEG, "config"), os.path.join(JPEG, "src")] if EXE else []


def _c_objects(cc, flags, objdir):
    """Compile the C sources (each its own object; libjpeg-turbo builds some files once per sample precision
    through wrapper files) with `cc` (a command list) in parallel; returns the object paths, None on a failure."""
    from concurrent.futures import ThreadPoolExecutor
    os.makedirs(objdir, exist_ok=True)
    inc = [f"-I{d}" for d in _jpeg_inc()]

    def one(src):
        obj = os.path.join(objdir, os.path.splitext(os.path.basename(src))[0] + ".o")
        r = subprocess.run(cc + flags + inc + ["-c", src, "-o", obj], capture_output=True, text=True)
        if r.returncode != 0:
            print(r.stdout + r.stderr)
            return None
        return obj

    with ThreadPoolExecutor(max(1, min(8, os.cpu_count() or 1))) as ex:
        objs = list(ex.map(one, _jpeg_sources()))
    return None if any(o is None for o in objs) else objs


def _gcc_flags():
    return [f for f in GCC_FLAGS if not (EXE and f in ("-shared", "-fPIC"))]


def _vs_roots(component):
    vswhere = os.path.join(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"),
                           r"Microsoft Visual Studio\Installer\vswhere.exe")
    if not os.path.exists(vswhere):
        return []
    return subprocess.run([vswhere, "-all", "-products", "*", "-requires", component, "-sort", "-property",
                           "installationPath"], capture_output=True, text=True).stdout.strip().splitlines()


def _vcvars():
    """vcvars of the newest Visual Studio for this machine's own architecture (the default build)."""
    arm = platform.machine().upper() in ("ARM64", "AARCH64")
    comp = "Microsoft.VisualStudio.Component.VC.Tools." + ("ARM64" if arm else "x86.x64")
    for root in _vs_roots(comp):
        p = os.path.join(root, r"VC\Auxiliary\Build", "vcvarsarm64.bat" if arm else "vcvars64.bat")
        if os.path.exists(p):
            return p
    return None


def _vcvars_arm64_cross():
    """(vcvarsall.bat, toolset version) of the newest MSVC toolset that has the ARM64 C++ runtime libraries; a
    toolset can have the ARM64 compiler without them (lib\\arm64\\msvcprt.lib), and then cannot link /MD."""
    best = None
    for root in _vs_roots("Microsoft.VisualStudio.Component.VC.Tools.ARM64") or _vs_roots(
            "Microsoft.VisualStudio.Component.VC.Tools.x86.x64"):
        bat = os.path.join(root, r"VC\Auxiliary\Build\vcvarsall.bat")
        for d in glob.glob(os.path.join(root, r"VC\Tools\MSVC", "*")):
            if os.path.exists(bat) and os.path.exists(os.path.join(d, r"lib\arm64\msvcprt.lib")) and \
                    os.path.exists(os.path.join(d, r"bin\Hostx64\arm64\cl.exe")):
                ver = os.path.basename(d)
                key = tuple(int(v) for v in ver.split("."))
                if best is None or key > best[0]:
                    best = (key, bat, ".".join(ver.split(".")[:2]))
    return (best[1], best[2]) if best else None


def _zig():
    z = os.environ.get("ZIG")
    if z and os.path.exists(z):
        return z
    found = sorted(glob.glob(r"G:\tools\zig-*\zig.exe"))
    return found[-1] if found else shutil.which("zig")


def _msvc(setup, out):
    obj = os.path.splitext(out)[0] + ".obj"
    objdir = os.path.splitext(out)[0] + "_obj"
    extra = ""
    if EXE:  # C sources of libjpeg-turbo in the same cl call (compiled as C, one object each, in parallel)
        os.makedirs(objdir, exist_ok=True)
        extra = " /MP " + " ".join(f'/I"{d}"' for d in _jpeg_inc()) + " " + " ".join(f'"{s}"' for s in _jpeg_sources())
        obj = objdir + "\\\\"  # (two backslashes before the closing quote: one in the path, quote kept)
    cmd = (f'{setup} >nul 2>&1 && cl /nologo /O2 /fp:precise /EHsc /std:c++17 /MD {"" if EXE else "/LD"} "{SRC}"{extra} '
           f'/Fe:"{out}" /Fo:"{obj}" /link /NOLOGO')
    r = subprocess.run(cmd, shell=True, cwd=os.path.dirname(out))
    for ext in (".obj", ".lib", ".exp"):
        p = os.path.splitext(out)[0] + ext
        if os.path.exists(p):
            os.remove(p)
    shutil.rmtree(objdir, ignore_errors=True)
    return r.returncode


def build_host():
    if sys.platform == "win32":
        vc = _vcvars()
        if vc is None:
            sys.exit("MSVC not found: install Visual Studio Build Tools with the C++ workload")
        out = os.path.join(HERE, LIB + (".exe" if EXE else ".dll"))
        rc = _msvc(f'call "{vc}"', out)
    else:
        cxx = shutil.which("g++") or shutil.which("clang++")
        if cxx is None:
            sys.exit("no C++ compiler found (g++ or clang++)")
        out = os.path.join(HERE, LIB + ("" if EXE else ".dylib" if sys.platform == "darwin" else ".so"))
        cc = shutil.which("gcc") or shutil.which("clang") or "cc"
        objs = _c_objects([cc], ["-O2", "-fPIC"], out + "_obj")
        if objs is None:
            sys.exit("build failed (C sources)")
        rc = subprocess.run([cxx] + _gcc_flags() + [f"-I{d}" for d in _jpeg_inc()] + [SRC] + objs + ["-o", out]
                            + (["-ldl"] if sys.platform.startswith("linux") else [])).returncode
    if rc != 0:
        sys.exit("build failed")
    print("built", out)


def build_target(t):
    d = os.path.join(HERE, "build", t)
    os.makedirs(d, exist_ok=True)
    if t.startswith("win-"):
        if sys.platform != "win32":
            return f"{t}: needs MSVC on Windows"
        out = os.path.join(d, LIB + (".exe" if EXE else ".dll"))
        if t == "win-x64":
            vc = _vcvars() if platform.machine().upper() not in ("ARM64", "AARCH64") else None
            if vc is None:
                return f"{t}: MSVC x64 not found"
            rc = _msvc(f'call "{vc}"', out)
        else:
            cross = _vcvars_arm64_cross()
            if cross is None:
                return f"{t}: no MSVC toolset with the ARM64 libraries (lib\\arm64\\msvcprt.lib)"
            rc = _msvc(f'call "{cross[0]}" x64_arm64 -vcvars_ver={cross[1]}', out)
    else:
        zig = _zig()
        if zig is None:
            return f"{t}: zig not found (set ZIG or put it in G:\\tools)"
        out = os.path.join(d, LIB + ("" if EXE else "." + ("dylib" if t.startswith("macos") else "so")))
        env = dict(os.environ)
        env.setdefault("ZIG_GLOBAL_CACHE_DIR", os.path.join(os.path.dirname(zig), "cache"))
        objs = _c_objects([zig, "cc", "-target", ZIG_TRIPLE[t]], ["-O2", "-g0"], os.path.join(d, LIB + "_obj"))
        if objs is None:
            return f"{t}: build failed (C sources)"
        cmd = [zig, "c++", "-target", ZIG_TRIPLE[t]] + _gcc_flags() + ["-g0", "-s"] + [
            f"-I{x}" for x in _jpeg_inc()] + [SRC] + objs + ["-o", out]
        if t.startswith("linux"):
            cmd.append("-ldl")
        if not EXE:  # the name a program linked against the library records (not the build path on this machine)
            cmd.append(f"-Wl,-install_name,@rpath/{os.path.basename(out)}" if t.startswith("macos")
                       else f"-Wl,-soname,{os.path.basename(out)}")
        rc = subprocess.run(cmd, cwd=d, env=env).returncode
        shutil.rmtree(os.path.join(d, LIB + "_obj"), ignore_errors=True)
    if rc != 0:
        return f"{t}: build failed"
    print("built", out)
    return None


def main(argv):
    global LIB, SRC, EXE
    if "--core" in argv:
        argv = [a for a in argv if a != "--core"]
        LIB, SRC = "oneocr_core", os.path.join(HERE, "oneocr_core.cpp")
    if "--cli" in argv:
        argv = [a for a in argv if a != "--cli"]
        LIB, SRC, EXE = "oneocr_cli", os.path.join(HERE, "core", "cli.cpp"), True
    if "--target" not in argv:
        build_host()
        return
    ts = argv[argv.index("--target") + 1:]
    if ts == ["all"]:
        ts = list(TARGETS)
    bad = [t for t in ts if t not in TARGETS]
    if bad or not ts:
        sys.exit(f"unknown target {bad}; choose from {', '.join(TARGETS)} or all")
    errs = [e for e in map(build_target, ts) if e]
    for e in errs:
        print("FAILED", e)
    if errs:
        sys.exit(1)


if __name__ == "__main__":
    main(sys.argv[1:])
