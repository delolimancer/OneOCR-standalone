# Changelog

All notable changes to OneOCR standalone. Versions follow [Semantic Versioning](https://semver.org/).

## [1.2.0] — 2026-12-25

The default mode is unchanged: it returned the same results as 1.0.0 on every image compared.

### Changed

- **`--crop` returns no lines when the picture holds no text.** Until now crop mode took every picture for text and often
  made something up. On 2,332 pictures without text, `--crop --best` reported text on 815 before and on 14 now. **An app
  that uses crop mode must expect an empty `lines` list.**
  - The check also leaves out a few right words: about 5 in 1,000 overall, but 5 in 100 when the crop is a single letter or digit.
  - Turn it off when every crop is known to hold text: `--no-crop-check`, `oc_set_mode(handle, "crop_check", "0")`,
    `OneOCR(..., crop_check=False)`, `modes: { crop_check: "0" }` or `ONEOCR_CROP_CHECK=0`. No crop is left out then.
- **Better Vietnamese with `--best` and `--lexicon`.** The marks of a word are chosen from the picture and from the word
  before it, for the whole line at once. Letters are never changed. VinText rose from 82.93 to 85.97. Most of its
  images also helped to design this.
- Other languages with diacritics also gain a little, and `n.°` is written `n.º` in Spanish and Portuguese.
- `wordlists/wordseq.oolx` also holds Vietnamese syllable pairs and grew from 5.9 to 8.1 MB.

### Added

- `--crop-min-conf CONF` (mode `crop_min_conf`): leave out a cropped line whose words are less certain than this on average.

### Compatibility

- The C API and the JSON format have not changed. `oc_set_mode` accepts two more names.
- The same extracted `model/` folder works. Ship the new `wordlists/` with the new library.

## [1.1.0] — 2026-12-24

The default mode is unchanged: it returned the same results as 1.0.0 on every image compared.

### Added

- **`best` mode** (`--best`): the most accurate reading. It turns on `accents`, `lexicon`, `smalltext` and `sizefix`. With
  `--crop --best` it reads single words and lines. Scores and cost are in [`BENCHMARKS.md`](BENCHMARKS.md#best-accuracy-mode).
- **`lexicon` mode** (`--lexicon`): doubtful lines are read by several of the model's own recognizers, from several crops,
  and settled with word lists. It covers printed and handwritten Latin text, Japanese and Chinese.
- **`smalltext` mode** (`--smalltext`): a page of very small text is detected again on an enlarged image.
- With `--crop --best`: stacked letters, slanted and curved words, crops that hold two rows of text, and ruled form lines.
- `wordlists/` in every package: `lexicon.oolx` (CC BY-SA 4.0, from wordfreq) and `wordseq.oolx` (ODC-BY 1.0, counted from
  FineWeb). The engine finds them next to its library, so an existing `model/` folder works as it is.
- The Python binding takes `best=True`, `lexicon=True` and `smalltext=True`. The browser SDKs take `modes: { best: "1" }`.
- A **Best accuracy** checkbox in both browser demos and in the Chrome / Edge extension.
- The self-test also checks the `best` mode.
- A release workflow that starts every desktop package on its own system, Windows ARM64 and macOS included, before publishing.

### Changed

- **Try an image** in the Windows setup app now uses the best accuracy mode.
- The CMake helper `oneocr_stage_runtime` also copies `wordlists/` beside the executable.

### Compatibility

- The C API and the JSON format have not changed. `oc_set_mode` accepts three more names.
- No new model files. The same extracted `model/` folder works with 1.0.0 and 1.1.0.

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
