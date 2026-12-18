# Building OneOCR standalone from source

Every 1.0.0 binary was built on one Windows 11 x64 machine, cross-compiling the other platforms. The commands below
are the ones that made the release candidates. The build needs no OCR model. For recognition, run
Windows Setup or `oneocr_extract.py` on your own `oneocr.onemodel` and pass the resulting directory to the engine.
[Quick start](QUICKSTART.md) covers the extraction step.

## Tools

| Tool | Version used | For |
|---|---|---|
| Python | 3.12.10 | build scripts (no packages needed to build) |
| Visual Studio (C++ workload) | MSVC 14.52 (VS 18, x64); 14.44 for ARM64 (newest toolset with the ARM64 libraries) | win-x64, win-arm64 |
| zig | 0.17.1 | linux-x64, linux-arm64 (glibc 2.17), macos-x64, macos-arm64 (macOS 11.0; the shipped ONNX Runtime needs 13.4 on Intel and 14.0 on Apple Silicon, so the packages say so) |
| emsdk | 4.0.23 (ONNX Runtime 1.27's pinned version) | WebAssembly |
| ONNX Runtime source | 1.27.0 | WebAssembly static libraries |
| ICU source | 72.1 (Windows' `icu.dll` version) | WebAssembly (statically linked) |
| ONNX Runtime release packages | 1.27.0 (macOS Intel: 1.23.2, the last Intel build) | shipped next to the desktop binaries |

Paths default to `G:\tools\...`; each script takes environment variables to point elsewhere (see its docstring).

## Windows setup app

Open a Visual Studio developer prompt for the target architecture, with the C++ workload and Windows SDK installed.
Run `tools\windows\build.cmd` from the repository root. MSVC 14.44 was used for both architectures.
The output is `build\win-x64\OneOCR-Setup.exe` or `build\win-arm64\OneOCR-Setup.exe`.
The app uses Win32, GDI+ and Windows CNG. The C++ runtime is linked statically.

Put the EXE at the top level of the matching Windows package. It uses `bin\oneocr_cli.exe`, the runtime DLLs
next to that CLI and `selftest\images\en_small_line.png`. It creates `model\` only after a successful test.
The GUI accepts a file picker or drag and drop. For automated checks, see `QUICKSTART.md`.

## Desktop (6 targets)

```
python build_native.py --core --target all     # build/<target>/oneocr_core.<dll|so|dylib>   (the engine library)
python build_native.py --cli  --target all     # build/<target>/oneocr_cli[.exe]              (the command)
python build_native.py --target all            # build/<target>/oneocr_native.*  (hot loops only; used by the reference Python engine, not needed here)
```

Targets: `win-x64 win-arm64 linux-x64 linux-arm64 macos-x64 macos-arm64`. Without `--target` the script builds for
the machine it runs on (MSVC on Windows; g++ / clang++ on Linux and macOS).

Compiler flags keep IEEE float semantics (`-ffp-contract=off -fno-fast-math`, MSVC `/fp:precise`): on Windows x64 the
engine matches the reference engine in default mode. See `SUPPORT.md` for the measured differences with `oneocr.dll`. Do not add `-ffast-math` or FMA contraction.

Run-time dependencies (not linked): the ONNX Runtime shared library (passed to `oc_create` / `--ort`, or found by
its default name), ICU from the system (Windows 10 1903+ `icu.dll`, Linux `libicuuc.so.NN`, macOS `libicucore`).
`ONEOCR_ICU_LIB` names an ICU library to try first.

## WebAssembly

1. ONNX Runtime 1.27.0 static libraries (from `G:\tools\ort_src`, `tools\ci_build\build.py`):
   - CPU, threads (main browser build):
     `--build_dir G:/tools/ort_wasm --config Release --build_wasm_static_lib --enable_wasm_simd --enable_wasm_threads --disable_wasm_exception_catching --skip_tests --skip_submodule_sync --parallel 4 --cmake_generator Ninja --emsdk_version 4.0.23 --cmake_extra_defines CMAKE_C_FLAGS=-fwasm-exceptions CMAKE_CXX_FLAGS=-fwasm-exceptions`
   - CPU, single thread (fallback without SharedArrayBuffer): the same without `--enable_wasm_threads`, build dir
     `G:/tools/ort_wasm_st`.
   - WebGPU (experimental): `--build_dir G:/tools/ort_wasm_webgpu --config Release --build_wasm_static_lib --enable_wasm_simd --enable_wasm_threads --skip_tests --skip_submodule_sync --parallel 4 --cmake_generator Ninja --emsdk_version 4.0.23 --use_webgpu --enable_wasm_jspi`
2. ICU 72.1 data package with only the word-break rules and the Thai dictionary (`G:\tools\icu\thai\icudt72l.dat`,
   317 KB; items: `brkitr/res_index.res brkitr/root.res brkitr/word.brk brkitr/thaidict.dict res_index.res
   pool.res`, packed with ICU's `icupkg`). NFC, bidi and character properties are compiled into ICU itself.
3. The module:

```
python build_wasm.py              # build/wasm/oneocr.mjs + oneocr.wasm      (pthreads + SIMD; main browser runtime)
python build_wasm.py --single     # build/wasm_st/oneocr_st.mjs + .wasm    (no SharedArrayBuffer needed)
python build_wasm.py --webgpu     # build/wasm_gpu/oneocr_gpu.mjs + .wasm  (EXPERIMENTAL; needs JSPI + WebGPU)
python tools/web/build_extension.py      # build/extension/ (Chrome / Edge Manifest V3)
```

`wasm-opt` (Binaryen, inside emsdk) has crashed once with 0xC0000409 on the WebGPU link, leaving an unoptimized
module; a rerun succeeded. Check the output size against the release notes.

## Release packages

The eight files in `packages/` are ready to use. The same files are attached to the v1.0.0 release.
The engine binaries come from the tested release candidate 7 build. In the Windows CLI and the three WebAssembly data sections,
a local build directory in a diagnostic string has been replaced with a generic path of the same length.
All executable code sections are unchanged. In the Windows CLI and the three WebAssembly data sections,
a local build directory in a diagnostic string has been replaced with a generic path of the same length.
All executable code sections are unchanged. The files in `sdk/desktop/` sit at
the root of each desktop archive. In browser packages, the selected `sdk/browser/<target>/` files sit next
to `web/oneocr.js`, `web/oneocr.d.ts`, `web/worker.js` and the matching compiled WebAssembly module pairs.
Run `python tools/verify_packages.py` to verify the archives. To prepare the extension from the checked-in
CPU archive run `python tools/web/build_extension.py`. Add `--local` to use your own `build/wasm/` instead.

Keep model files and their extracted contents out of source and binary archives. Distribute the extractor with the runtime.

- Windows: the Visual C++ runtime DLLs the binaries import (`msvcp140.dll`, `msvcp140_1.dll`, `vcruntime140.dll`,
  and on x64 `vcruntime140_1.dll`), from Visual Studio's redistributable folder of the toolset that built them
  (x64 14.52, ARM64 14.44).
- Linux: `lib/libicuuc.so.72`, ICU 72.1 `common` built with zig for glibc 2.17 (`-shared -fPIC`,
  `U_ENABLE_DYLOAD=0`), with the same ICU data package as the WebAssembly build linked in as `icudt72_dat`. It needs
  only libc, libm, libdl and libpthread. `./oneocr` and `sdk/python/oneocr.py` use it only when no system
  `libicuuc` loads.

The root `SHA256SUMS` covers all eight archives. Each SDK has a separate `SHA256SUMS` for its regular files.

## Library names

The shared libraries record a name that does not depend on the build machine: `oneocr_core.so` (SONAME) on Linux and
`@rpath/oneocr_core.dylib` (install name) on macOS (`build_native.py`, since RC5). A program linked against them finds
the library through its rpath (examples: the build lines at the top of `sdk/c/example.c` and `sdk/cpp/example.cpp`).
On Apple Silicon the zig linker signs the binaries ad hoc, which macOS requires to run them; they are not notarized.
