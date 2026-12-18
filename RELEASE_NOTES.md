# OneOCR standalone 1.0.0 — release notes

Engine release 2026-12-15. This is the first public SDK release.

OneOCR standalone is a portable reimplementation of the OCR pipeline of Windows Snipping Tool's `oneocr.dll`. It
runs as a C++ library, a command-line tool, Python / C / C++ bindings, a WebAssembly module and a Chrome / Edge
extension, without the DLL and without Windows.

**Model setup.** Supply your own `oneocr.onemodel` from Windows Snipping Tool. Extract the complete Windows
ZIP, open `OneOCR-Setup.exe` and choose your file. The app runs offline without Python. Other platforms can use
`oneocr_extract.py` as described in `QUICKSTART.md`. This release excludes the original model, extracted
resources and `oneocr.dll`. The project is independent of Microsoft.

## Highlights

- **One C++ engine for 8 targets**, with no Python, NumPy or OpenCV at run time:
  - Windows x64 / ARM64, Linux x64 / ARM64, macOS Intel / Apple Silicon;
  - WebAssembly with threads and SIMD, a single-thread fallback, and an EXPERIMENTAL WebGPU build.
- **DLL-compatible by default.** On Windows x64 the default mode returns the reference engine's result bit for bit
  on all 21,520 benchmark images. It returns `oneocr.dll`'s result on 19,597 of 20,160.
- **Faster than the DLL.** On Windows x64 it takes 0.83 times the DLL's time (4.77 against 3.98 images per second)
  and uses 0.86 times its CPU cycles. Peak memory is lower: 1337 against 1550 MB private. Cold start is 0.35 s
  against 0.95 s.
- **Robust under memory pressure.**
  - Out of memory gives an error, never a crash or a page with lines missing.
  - Handles can be created and destroyed without leaking.
  - The browser runtime restarts its worker after an out-of-memory error.
- **Opt-in improved modes:** `accents`, `sizefix`, `crop`, and `crop_fallback` (EXPERIMENTAL).

## Platform support

| Platform | Status | What ran |
|---|---|---|
| Windows x64 | REGRESSION VERIFIED | real hardware: 21,520 images × every mode, performance, out of memory, lifecycle, threads, clean package test |
| Windows ARM64 | BUILD VERIFIED, runtime UNVERIFIED | static checks; never run (no ARM64 Windows machine) |
| Linux x64 | RUNTIME VERIFIED (QEMU) | self-test, C / C++ examples, Python binding, lifecycle, out of memory; 200-image sample × 5 modes |
| Linux ARM64 | RUNTIME VERIFIED (QEMU) | the same, with a 353-image sample × 5 modes |
| macOS Intel / Apple Silicon | BUILD VERIFIED, runtime UNVERIFIED | static checks; never run (no Mac) |
| Browser, WebAssembly CPU | REGRESSION VERIFIED (Node), RUNTIME VERIFIED (Chrome, Edge, Firefox) | every benchmark image in Node; three browsers; extension lifecycle |
| Browser, WebGPU | EXPERIMENTAL | separate SDK with GPU recognition enabled, tested in Chromium with JSPI and WebGPU. Slower in earlier benchmarks |
| Safari | UNVERIFIED | no Apple machine |

No platform is labelled PRODUCTION READY.

- On UNVERIFIED platforms, run `selftest/` from the package before relying on it.
- QEMU runs prove that the binaries work; they give no performance figures.

## Accuracy

Full figures are in `SUPPORT.md`.

- **Windows x64.**
  - The default mode equals the reference engine on 21,520 / 21,520 images, with all 175 accuracy values equal.
  - `accents`, `sizefix` and `crop` also equal the reference engine on every image.
- **Accepted deviations.**
  - **563 images differ from `oneocr.dll`** on Windows x64, exactly as the reference engine always has. In metrics
    this is 19 values lower and 22 higher than the DLL's. The largest is OmniDocBench precision −0.151 (Chinese
    −0.235), with recall +0.538. Every other lower value is within 0.03.
  - **WebAssembly drift.**
    - Over the 25 datasets, 10 are lower, 9 higher and 6 equal. No dataset moves by 0.1 or more; the largest are
      IAM CER +0.072, CC-OCR Portuguese −0.063 and IC15w −0.048.
    - On 120-image samples of the other modes, VinText moves −0.11 to −0.13 and CC-OCR Arabic −0.22. On the same
      images the default build moves just as much, but over the whole datasets only −0.034 and −0.028. The cause is
      four VinText images (one line rejected just past the threshold, three one-character changes) and two Arabic
      images (diacritics).
  - **Linux ARM64 drift.** On a 353-image sample, 7 images differ in text (spacing or one or two characters, in both
    directions).
  - **Linux x64.** On a 200-image sample, no text differs.
  - **`crop_fallback`** (EXPERIMENTAL) is slightly below the reference engine on 4 of 7 crop datasets, for example
    IAM CER +0.097. The reason is the reference's closed-source image resizing (Intel IPP).

## Known limitations

- The default mode refuses images outside 50..10000 px, as the DLL does. Use `sizefix` to read them.
- One `oc_run` at a time per handle; a handle already uses every core.
- **Linux:** with default kernel settings the OOM killer may end the process before an allocation fails. Use
  `ulimit -v`, `vm.overcommit_memory=2`, or a restartable worker process.
- **macOS:** the packages are not notarized; Apple Silicon binaries are ad-hoc signed. The shipped ONNX Runtime needs
  macOS 14.0 (Apple Silicon) or 13.4 (Intel). Out-of-memory behaviour is UNVERIFIED.
- **Browser:** WebAssembly memory never shrinks; `terminate()` or a new worker gives it back.
  - The single-thread fallback is about 3 times slower.
  - WebGPU is slower and uses more memory than the CPU build on every machine measured.

## Packages

| File | Contents |
|---|---|
| `oneocr-1.0.0-nomodel-win-x64.zip`, `oneocr-1.0.0-nomodel-win-arm64.zip` | CLI, `oneocr_core.dll` + import library, ONNX Runtime 1.27.0, Visual C++ runtime DLLs, `OneOCR-Setup.exe`, `oneocr_extract.py` |
| `oneocr-1.0.0-nomodel-linux-x64.tar.gz`, `oneocr-1.0.0-nomodel-linux-arm64.tar.gz` | CLI, `oneocr_core.so`, ONNX Runtime 1.27.0, ICU 72.1 (used when the system has none), `oneocr` launcher, `oneocr_extract.py` |
| `oneocr-1.0.0-nomodel-macos-x64.tar.gz`, `oneocr-1.0.0-nomodel-macos-arm64.tar.gz` | CLI, `oneocr_core.dylib`, ONNX Runtime (1.23.2 on Intel, 1.27.0 on Apple Silicon), `oneocr` launcher, `oneocr_extract.py` |
| `oneocr-1.0.0-nomodel-wasm.zip` | Threaded CPU WebAssembly, automatic single-thread fallback, JS and TypeScript API, worker, demo, extractor |
| `oneocr-1.0.0-nomodel-webgpu.zip` | Experimental WebGPU recognition, JS and TypeScript API, worker, demo, extractor |

The source archive includes the matching eight downloads in `packages/` and their hashes in `SHA256SUMS`.
The optional Chrome / Edge extension can be built directly from the source archive.

Every desktop package also has `INTEGRATE.md`, a CMake package, the C header, the SDKs (Python, C, C++), `selftest/`, `QUICKSTART.md`, `SUPPORT.md`,
`CHANGELOG.md`, `LICENSE`, `THIRD_PARTY_NOTICES.md`, `licenses/` and its own `SHA256SUMS`.

## Upgrading from a release candidate

The C API and the result format have not changed. The binaries are those of release candidate 7. Compared with
rc6, the only change is that `oc_destroy` now frees the handle's memory.

## Licence

OneOCR standalone is released under the MIT License (`LICENSE`). The licence covers this project's own code and
documentation. It grants no rights to Microsoft's models or to `oneocr.dll`, which are not part of the project.

## Third-party software

| Component | Licence |
|---|---|
| ONNX Runtime | MIT |
| libjpeg-turbo | IJG, BSD-3-Clause and zlib |
| stb_image | MIT or public domain |
| ICU | Unicode licence (browser and Linux builds) |
| Emscripten | MIT / University of Illinois NCSA (browser builds only) |
| Dawn | BSD-3-Clause (WebGPU build only) |

The details and licence texts are in each package's `THIRD_PARTY_NOTICES.md` and `licenses/`.
