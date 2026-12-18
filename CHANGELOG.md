# Changelog

All notable changes to OneOCR standalone. Versions follow [Semantic Versioning](https://semver.org/).

## SDK distribution for 1.0.0

- The full source download includes all eight prebuilt SDK archives plus SHA-256 checksums.
- Six desktop SDKs include a CMake package, runnable C and C++ examples and integration instructions.
- The CPU and experimental GPU web SDKs have separate archives with a common `createOCR` entry point.
- The optional Chrome / Edge extension builds from the source tree using the packaged CPU runtime.

## Windows setup update for 1.0.0

- Both Windows packages include `OneOCR-Setup.exe`. It works offline with a file picker, drag and drop, English
  and Vietnamese controls, a sample OCR check and an image reader with text copying.
- Windows users can prepare their own model without Python. The portable Python tool remains available.
- The engine and its model format are unchanged. All downloads still exclude the Microsoft model.

## [1.0.0] — 2026-12-15

First release. The binaries are those of release candidate 7: the binaries that went through the release
regression are shipped unchanged.

### Added

- A full C++ engine for 8 targets, built from one code base.
  - Desktop: Windows x64 / ARM64, Linux x64 / ARM64, macOS Intel / Apple Silicon.
  - Browser: WebAssembly with threads and SIMD, a single-thread WebAssembly build, and an EXPERIMENTAL WebGPU build.
- The C API (`include/oneocr_core.h`): `oc_create`, `oc_set_threads`, `oc_set_mode`, `oc_run`, `oc_free`,
  `oc_error`, `oc_last_error`, `oc_destroy`.
- `oneocr_cli`, a command-line tool. It decodes PNG, JPEG, BMP, GIF, TGA and PNM, and can take a list of images
  (`--list`).
- Bindings: Python (ctypes, no dependencies), a header-only C++17 wrapper, C and C++ examples.
- `oneocr.js`, a JavaScript API. The engine runs in a worker, with cancellation and restart after out of memory.
- A Chrome / Edge Manifest V3 extension. It works offline once the model folder is imported.
- Opt-in modes: `accents`, `sizefix`, `crop`, and `crop_fallback` (EXPERIMENTAL).
- `oneocr_extract.py` creates a local model folder from your own `oneocr.onemodel`.
- A self-test kit in every desktop package (`selftest/`) and a GitHub Actions workflow template for runtime checks.

### Fixed during the release candidates

- **rc2:** the detector dropped a text line when a one-segment chain had a vertical edge (a degenerate
  least-squares fit). It now uses the minimum-norm solution, as the reference engine does. 13 large pages changed,
  all to the reference result.
- **rc3, rc4:** under memory pressure, an allocation failure inside the engine's own allocator could crash the
  process. An allocation that cannot be served now goes to ONNX Runtime's allocator. That allocator reports the
  failure as an error of the run, the same way on every platform.
- **rc5:** the Linux library had no SONAME, and the macOS library recorded the build machine's path as its install
  name. They are now `oneocr_core.so` and `@rpath/oneocr_core.dylib`. The macOS packages now state the real minimum
  version that the shipped ONNX Runtime needs: 14.0 on Apple Silicon, 13.4 on Intel.
- **rc6:** running out of memory while reading one line gave a page with that line missing. Now the whole page fails
  with an error.
- **rc7:** `oc_destroy` did not free the handle's models and ONNX Runtime sessions, so about 25 MB stayed allocated
  per destroyed handle (present since rc2). Memory now stays flat over any number of create / destroy cycles.

### Packaging (1.0.0)

- Released under the MIT License. Every package includes `LICENSE`.
- The `nomodel` downloads omit Microsoft’s model and all extracted resources. The source tree, desktop packages
  and web package include a local extractor. The extension imports the extracted folder once.
- The Windows packages include the Visual C++ runtime DLLs. The Linux packages include ICU 72.1 for machines
  without a system ICU. The engine binaries are unchanged.
- The public demo server serves only web assets. Users choose a local directory in the browser.
- `sdk/python/oneocr.py` and `selftest/runtime_check.py`: on Linux, when no system ICU loads, they use the ICU in
  `lib/` (as `./oneocr` does). The README's example now reads `OneOCR("model")`.
- The extension's `manifest.json` reports version 1.0.0; the release candidates reported `1.0.0-rc2`.
- The extension package now carries `THIRD_PARTY_NOTICES.md` and the licence texts of the components compiled into
  it: ONNX Runtime, ICU, Emscripten, libjpeg-turbo and stb_image.
- The `SHA256SUMS` file next to the packages uses LF line endings, so `sha256sum -c` works on Linux and macOS.
- Every desktop package and the web package now include `QUICKSTART.md`, `CHANGELOG.md` and `RELEASE_NOTES.md`.

### Known deviations, accepted for 1.0.0

- Windows x64: 563 of 20,160 benchmark images differ from `oneocr.dll`. The reference engine differs in exactly the
  same way, so the gap predates the port.
- WebAssembly and Linux ARM64: small numerical drift from the Windows x64 results.
- `crop_fallback` (EXPERIMENTAL): slightly lower accuracy than the reference engine on 4 of 7 crop datasets.

The figures are in `SUPPORT.md` and `RELEASE_NOTES.md`.
