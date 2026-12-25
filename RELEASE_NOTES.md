# OneOCR standalone 1.2.0 — release notes

Released 2026-12-25.

**New: crop mode no longer makes up text.** `--crop` now returns no lines when the picture holds no text. On 2,332 pictures without text, `--crop --best` reported text on 14. Without the check it was 815.

**Better Vietnamese with `--best`.** Diacritics are chosen from the picture and the word before. VinText rose from 82.93 to 85.97, although most of its images also helped to design this.

The default mode still returns the results of 1.0.0. Nothing was trained.

OneOCR Standalone ports Microsoft OneOCR from Windows Snipping Tool to Linux, macOS and the web. The same C++ implementation runs on Windows without `oneocr.dll`. It uses the original OneOCR model and processes images locally.

**Model setup.** Supply your own `oneocr.onemodel` from Windows Snipping Tool. Extract the complete Windows
ZIP, open `OneOCR-Setup.exe` and choose your file. The app runs offline without Python. Other platforms can use
`oneocr_extract.py` as described in `QUICKSTART.md`. This release excludes the original model, extracted
resources and `oneocr.dll`. The project is independent of Microsoft.

## Highlights

- **Much better on hard text.** On the comparison samples, `--best` raised handwritten lines (IAM) from 71.27 to 92.22, angled words (SVTP) from 73.33 to 93.33, Japanese lines from 85.89 to 97.88 and French forms from 91.50 to 95.26. Across 20 samples it was clearly ahead of the best other engine on 11 and too close to call on 9. See [scores, method and limits](BENCHMARKS.md#best-accuracy-mode).
- **It costs some time.** A page took 385 ms instead of 301 ms, a cropped word 14 ms instead of 6 ms, and pages used 642 MB of memory instead of 568 MB. Vietnamese pages take about 9% longer than other pages with `--best`. The word lists add about 12 MB to each download.
- **On every platform.** The mode is in the CLI, C, C++, Python, both browser SDKs and the browser extension.
- **One C++ port, eight targets.** Windows, Linux and macOS each have x64 and ARM64 SDKs. The two browser packages provide WebAssembly on CPU and experimental WebGPU recognition.
- **Windows x64 performance.** The port processed 4.77 images/s against 3.98 for the original DLL, a 19.9% throughput gain over four rounds of 250 images. CPU cycles dropped by 14.0% and peak private memory fell from 1,550 to 1,337 MiB.
- **Compatibility.** On 20,160 inputs, 19,568 full results matched `oneocr.dll`, both implementations rejected the same 29 images, and 563 outputs differed. See [benchmarks and methodology](BENCHMARKS.md).
- **Robust under memory pressure.**
  - Out of memory gives an error, never a crash or a page with lines missing.
  - Handles can be created and destroyed without leaking.
  - The browser runtime restarts its worker after an out-of-memory error.
- **Opt-in improved modes:** `best`, `accents`, `lexicon`, `smalltext`, `sizefix`, `crop` (with `crop_check` and `crop_min_conf`), and `crop_fallback` (EXPERIMENTAL).

## Platform support

The labels were reached with 1.0.0. [What was checked again for 1.2.0](SUPPORT.md#checked-for-120) is in the support matrix.

| Platform | Status | What ran |
|---|---|---|
| Windows x64 | REGRESSION VERIFIED | real hardware: 21,520 default-mode inputs and separate mode tests, performance, out of memory, lifecycle, threads, clean package test |
| Windows ARM64 | BUILD VERIFIED, runtime UNVERIFIED | static checks and a start without a model; no image read (no ARM64 Windows machine) |
| Linux x64 | RUNTIME VERIFIED (QEMU) | self-test, C / C++ examples, Python binding, lifecycle, out of memory; 200-image sample × 5 modes |
| Linux ARM64 | RUNTIME VERIFIED (QEMU) | the same, with a 353-image sample × 5 modes |
| macOS Intel / Apple Silicon | BUILD VERIFIED, runtime UNVERIFIED | static checks and a start without a model; no image read (no Mac) |
| Browser, WebAssembly CPU | REGRESSION VERIFIED (Node), RUNTIME VERIFIED (Chrome, Edge, Firefox) | every benchmark image in Node; three browsers; extension lifecycle |
| Browser, WebGPU | EXPERIMENTAL | separate SDK with GPU recognition enabled, tested in Chromium with JSPI and WebGPU. Slower in earlier benchmarks |
| Safari | UNVERIFIED | no Apple machine |

No platform is labelled PRODUCTION READY.

- On UNVERIFIED platforms, run `selftest/` from the package before relying on it.
- QEMU runs prove that the binaries work; they give no performance figures.

## Accuracy

Full figures are in `SUPPORT.md`.

- **Windows x64.**
  - The port and the project's Python reference agreed on all 21,520 default-mode inputs, including 146 shared rejections. All 175 accuracy metrics matched.
  - `accents`, `sizefix` and `crop` also agree with the Python reference on their respective test sets.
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
- `--crop` drops a few right words along with the pictures that hold no text: about 5 in 1,000, and 5 in 100 when the crop is
  a single letter or digit. Use `--no-crop-check` when every crop is known to hold text.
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
| `oneocr-1.2.0-nomodel-win-x64.zip`, `oneocr-1.2.0-nomodel-win-arm64.zip` | CLI, `oneocr_core.dll` + import library, ONNX Runtime 1.27.0, Visual C++ runtime DLLs, `OneOCR-Setup.exe`, `oneocr_extract.py` |
| `oneocr-1.2.0-nomodel-linux-x64.tar.gz`, `oneocr-1.2.0-nomodel-linux-arm64.tar.gz` | CLI, `oneocr_core.so`, ONNX Runtime 1.27.0, ICU 72.1 (used when the system has none), `oneocr` launcher, `oneocr_extract.py` |
| `oneocr-1.2.0-nomodel-macos-x64.tar.gz`, `oneocr-1.2.0-nomodel-macos-arm64.tar.gz` | CLI, `oneocr_core.dylib`, ONNX Runtime (1.23.2 on Intel, 1.27.0 on Apple Silicon), `oneocr` launcher, `oneocr_extract.py` |
| `oneocr-1.2.0-nomodel-wasm.zip` | Threaded CPU WebAssembly, automatic single-thread fallback, JS and TypeScript API, worker, demo, extractor |
| `oneocr-1.2.0-nomodel-webgpu.zip` | Experimental WebGPU recognition, JS and TypeScript API, worker, demo, extractor |

The source archive includes the matching eight downloads in `packages/` and their hashes in `SHA256SUMS`.
The optional Chrome / Edge extension can be built directly from the source archive.

Every package has `wordlists/`. Every desktop package also has `INTEGRATE.md`, a CMake package, the C header, the SDKs (Python, C, C++), `selftest/`, `QUICKSTART.md`, `SUPPORT.md`,
`CHANGELOG.md`, `LICENSE`, `THIRD_PARTY_NOTICES.md`, `licenses/` and its own `SHA256SUMS`.

## Upgrading

The C API and the result format have not changed, and your extracted `model/` folder works as it is. Replace the
libraries. To use `best`, also ship the `wordlists/` folder next to them and credit its sources
([`wordlists/README.md`](wordlists/README.md)).

- **From 1.1.0:** if your app uses crop mode, it must accept an empty `lines` list. Set `crop_check` to `0` to keep
  every crop. Replace `wordlists/` as well: `wordseq.oolx` has new Vietnamese data.

## Licence

OneOCR standalone is released under the MIT License (`LICENSE`). The licence covers this project's own code and
documentation. It grants no rights to Microsoft's models or to `oneocr.dll`, which are not part of the project. The word
lists keep their own licences.

## Third-party software

| Component | Licence |
|---|---|
| ONNX Runtime | MIT |
| libjpeg-turbo | IJG, BSD-3-Clause and zlib |
| stb_image | MIT or public domain |
| ICU | Unicode licence (browser and Linux builds) |
| Emscripten | MIT / University of Illinois NCSA (browser builds only) |
| Dawn | BSD-3-Clause (WebGPU build only) |
| Word list from wordfreq | CC BY-SA 4.0 |
| Word sequences from FineWeb and FineWeb-2 | ODC-BY 1.0 |

The details and licence texts are in each package's `THIRD_PARTY_NOTICES.md` and `licenses/`.
