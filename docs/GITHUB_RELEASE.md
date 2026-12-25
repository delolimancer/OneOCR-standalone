**OneOCR Standalone ports Microsoft OneOCR from Windows Snipping Tool to Linux, macOS and the browser.** It also runs natively on Windows. The portable C++ implementation uses the original OneOCR model and works offline without `oneocr.dll` or a Microsoft cloud service.

### New in 1.2.0

- **Crop mode no longer makes up text.** `--crop` returns no lines when the picture holds no text. On 2,332 pictures without text, `--crop --best` reported text on 14. Without the check it was 815.
- **Better Vietnamese with `--best`.** Diacritics are chosen from the picture and the word before. VinText rose from 82.93 to 85.97, although most of its images also helped to design this.
- The default mode still returns the results of 1.0.0.

**Upgrading from 1.1.0?** An app that uses crop mode must now accept an empty `lines` list. The check also drops about 5 right words in 1,000, and 5 in 100 when the crop is a single letter or digit. Use `--no-crop-check` when every crop is known to hold text. [Details](https://github.com/delolimancer/OneOCR-standalone/blob/main/BENCHMARKS.md#pictures-without-text)

### Best accuracy mode

**`--best` reads doubtful text again and settles it with word lists.** It uses the same model file, and nothing was trained.

| Sample | Default | `--best` | Best other engine | Its score |
| --- | ---: | ---: | --- | ---: |
| 150 handwritten lines (IAM) | 71.27 | **92.22** | PaddleOCR v6 small | 88.36 |
| 150 words at an angle (SVTP) | 73.33 | **93.33** | PP-OCRv6 medium recognizer | 90.67 |
| 300 Japanese lines (XFUND-ja) | 85.89 | **97.88** | Hayai, Japanese only | 96.41 |
| 25 French forms (XFUND-fr) | 91.50 | **95.26** | PaddleOCR GPU | 94.60 |
| 60 documents (OmniDocBench) | 96.27 | 97.07 | PaddleOCR GPU | **97.29** |

Bold marks the higher score. The first three rows used `--crop --best`. Across 20 samples, `--best` was clearly ahead of the best other engine on 11 and too close to call on 9. A page takes about 28% longer. [All datasets, method and limits](https://github.com/delolimancer/OneOCR-standalone/blob/main/BENCHMARKS.md#best-accuracy-mode)

Your extracted `model/` folder works as it is. To use the mode in your own app, also ship the `wordlists/` folder and credit its sources (CC BY-SA 4.0 and ODC-BY 1.0).

### Speed against the original DLL

On Windows x64, the port handled **4.77 images/s** against **3.98 images/s** for the original DLL. That’s **19.9% higher throughput** with **14.0% fewer CPU cycles** on the same 250 images across four rounds. [See the measurements and the separate 20,160-image compatibility test](https://github.com/delolimancer/OneOCR-standalone/blob/main/BENCHMARKS.md).

**Bring your own `oneocr.onemodel`.** Extract it once and use the same local `model/` folder with any of the eight SDKs. The downloads exclude Microsoft’s original model, extracted resources and `oneocr.dll`.

### Choose a package

| Platform | Download | Test coverage |
| --- | --- | --- |
| Windows | [x64](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.2.0/oneocr-1.2.0-nomodel-win-x64.zip) · [ARM64](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.2.0/oneocr-1.2.0-nomodel-win-arm64.zip) | x64 tested on hardware. ARM64 cross-built only. |
| Linux | [x64](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.2.0/oneocr-1.2.0-nomodel-linux-x64.tar.gz) · [ARM64](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.2.0/oneocr-1.2.0-nomodel-linux-arm64.tar.gz) | Both architectures tested under QEMU. |
| macOS | [Intel](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.2.0/oneocr-1.2.0-nomodel-macos-x64.tar.gz) · [Apple silicon](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.2.0/oneocr-1.2.0-nomodel-macos-arm64.tar.gz) | Both cross-built. Runtime testing still needed. |
| Browser | [WebAssembly](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.2.0/oneocr-1.2.0-nomodel-wasm.zip) · [WebGPU](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.2.0/oneocr-1.2.0-nomodel-webgpu.zip) | CPU recommended. WebGPU requires JSPI and is experimental. |

[Source with all eight SDKs and current documentation](https://github.com/delolimancer/OneOCR-standalone/archive/refs/heads/main.zip) · [Checksums](https://github.com/delolimancer/OneOCR-standalone/blob/v1.2.0/SHA256SUMS)

### First run

- **Windows** — Extract the entire ZIP, open `OneOCR-Setup.exe` and drop in your model. Setup verifies the files and reads a sample image. No Python required.
- **Linux and macOS** — Reuse the prepared folder or extract your original file with `oneocr_extract.py` and PyCryptodome. See the [quick start](https://github.com/delolimancer/OneOCR-standalone/blob/main/QUICKSTART.md).
- **Browser** — Use `createOCR` from `sdk.js` with the extracted folder. Both browser SDKs include a demo and TypeScript declarations. [Browser integration](https://github.com/delolimancer/OneOCR-standalone/blob/main/WEB.md)

The [desktop integration guide](https://github.com/delolimancer/OneOCR-standalone/blob/main/sdk/desktop/INTEGRATE.md) covers CMake, C, C++17 and Python. The optional Chrome / Edge extension is in the source tree. Both automatic source downloads below contain the versioned SDKs under `packages/`.
