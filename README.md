# OneOCR Standalone

**An optimized, cross-platform C++ port of Microsoft OneOCR from Windows Snipping Tool.**

OneOCR Standalone runs the original OneOCR model offline on Linux, macOS, Windows and in the browser.

The port replaces `oneocr.dll` with C++ code that detects text, recognizes lines, locates words, scores confidence and determines reading order. The SDKs include ONNX Runtime for inference. Your app can run OneOCR without installing Windows or Snipping Tool and without calling a Microsoft service.

**You supply `oneocr.onemodel`.** Extract it once with the included tool and reuse the same `model/` folder on all eight targets. Microsoft’s model and original DLL are excluded from the downloads.

[Download an SDK](#downloads) · [Quick start](#quick-start) · [Integration](#embed-in-an-app) · [Best accuracy](#best-accuracy-mode) · [Other OCR engines](#oneocr-vs-other-ocr-engines) · [Release benchmarks](BENCHMARKS.md) · [Build from source](BUILD.md)

## Performance against Microsoft OneOCR

On Windows x64, the port processed **19.9% more images per second** than `oneocr.dll` while using **14.0% fewer CPU cycles**. Across 250 images, the OCR calls took **52.39 seconds** with the port and **62.83 seconds** with the DLL.

| Windows x64, CPU | Microsoft `oneocr.dll` | OneOCR Standalone |
| --- | ---: | ---: |
| Throughput | 3.98 images/s | **4.77 images/s** |
| Median latency | 163 ms | **138 ms** |
| 95th percentile latency | 632 ms | **523 ms** |
| Peak private memory | 1,550 MiB | **1,337 MiB** |

These are warm runs on an Intel Core i5-12400F, with 10 images from each of 25 datasets and four rounds in alternating order. The port processes text lines in parallel and reuses temporary buffers during detection and recognition. Performance on other platforms will vary.

**How closely does it match the DLL?** In a separate test on 20,160 images, the two implementations returned identical text, geometry, styles and confidence values on 19,568 images. Both rejected 29 inputs. The remaining 563 results differed, mostly on large pages. [See results by dataset, accuracy scores and browser timings](BENCHMARKS.md).

## Best accuracy mode

**`--best` reads doubtful text again and usually gets it right.** It uses the same model file as the default mode, plus two word lists that come with the SDK. Nothing was trained.

**New in 1.2.0:** Vietnamese diacritics are chosen in context, and `--crop` no longer makes up text for pictures that hold none.

| Sample | Default | `--best` | Best other engine | Its score |
| --- | ---: | ---: | --- | ---: |
| IAM · 150 handwritten lines | 71.27 | **92.22** | PaddleOCR v6 small | 88.36 |
| SVTP · 150 words at an angle | 73.33 | **93.33** | PP-OCRv6 medium recognizer | 90.67 |
| XFUND-ja · 300 Japanese lines | 85.89 | **97.88** | Hayai, Japanese only | 96.41 |
| XFUND-fr · 25 French forms | 91.50 | **95.26** | PaddleOCR GPU | 94.60 |
| OmniDocBench · 60 documents | 96.27 | 97.07 | PaddleOCR GPU | **97.29** |

Bold marks the higher score. The first three rows used `--crop --best`. Across 20 samples, `--best` was clearly ahead of the best other engine on **11** (95% interval above zero). The other **9** were too close to call. On three of those the other engine scored slightly higher: OmniDocBench, ScreenParse and IIIT5K. On IC13 the scores were equal. [All 25 datasets, method and limits](BENCHMARKS.md#best-accuracy-mode).

**What it costs.** A page took 385 ms instead of 301 ms on the test PC, about 28% longer. A cropped word took 14 ms instead of 6 ms. Vietnamese pages take about 9% longer than that.

```sh
./oneocr --best --text model page.png          # a page or photo
./oneocr --crop --best --text model word.png   # one word or line, already cropped
```

**Crops without text.** `--crop` first checks that the picture holds text, and returns no lines if it does not. On 2,332 pictures without text, `--crop --best` still reported something on 14. Without the check it was 815. The check also drops about 5 right words in 1,000. Single letters and digits suffer most: it drops 5 in 100 of those, even clear ones such as a house number. Add `--no-crop-check` when every crop is known to hold text.

The mode is off by default, because the default mode follows Microsoft's DLL.

## OneOCR vs other OCR engines

This section covers the **default mode**. OneOCR performed especially well on Vietnamese signs and text in photographs. **Handwriting, blur and perspective** were harder, which is what `--best` improves. Across 18 page and scene-text datasets, the 95% confidence intervals favored OneOCR on **8**, favored the other engine on **3** and were inconclusive on **7**. The comparison engine varied by dataset.

**Which version?** The December 9, 2026 study used the earlier Python implementation with C++ acceleration. We checked its saved default results against v1.0.0 on all 2,075 inputs. The two builds returned identical line and word records on 2,038 images and rejected the same 37 inputs outside the size limits. The default mode of v1.2.0 returned the same results as v1.0.0 on every image we compared. The [release timings](#performance-against-microsoft-oneocr) above come from a separate test of the C++ port.

<details>
<summary><strong>Pages and scene text</strong> · 18 datasets with paired confidence intervals</summary>

Each pair used the same images. Scores measure pooled token F1 against labeled text, including diacritics. They ignore reading order and layout. **Δ is OneOCR minus the other engine**, in points, calculated before rounding. Bold scores mark 95% intervals that exclude zero.

| Dataset | Images | OneOCR | Other engine | Score | Δ [95% interval] |
| --- | ---: | ---: | --- | ---: | ---: |
| VinText | 40 | **78.02** | EasyOCR (CPU) | 47.96 | +30.06 [+25.20, +35.89] |
| CC-OCR | 55 | **90.26** | SumoOCR tiny (CPU) | 80.37 | +9.90 [+5.00, +16.61] |
| TextOCR | 60 | **77.79** | PaddleOCR (GPU) | 68.28 | +9.51 [+2.45, +18.90] |
| HierText | 60 | **79.46** | PaddleOCR (GPU) | 75.90 | +3.56 [+0.46, +6.93] |
| CORD | 40 | **95.41** | docTR (CPU) | 92.36 | +3.05 [+1.22, +4.89] |
| SROIE | 40 | **95.47** | PaddleOCR (GPU) | 94.55 | +0.92 [+0.35, +1.56] |
| ROBUST | 180 | **92.54** | SumoOCR tiny (CPU) | 92.04 | +0.50 [+0.09, +1.01] |
| XFUND-ja | 25 | **98.32** | PaddleOCR (GPU) | 98.01 | +0.31 [+0.08, +0.60] |
| ICDAR2015 | 40 | 73.43 | PaddleOCR (GPU) | 68.37 | +5.06 [−2.55, +12.07] |
| FUNSD | 40 | 92.97 | PaddleOCR (GPU) | 92.47 | +0.49 [−0.01, +1.13] |
| XFUND-it | 25 | 97.07 | SumoOCR tiny (CPU) | 95.97 | +1.10 [−0.02, +2.54] |
| XFUND-de | 25 | 97.26 | SumoOCR tiny (CPU) | 96.96 | +0.30 [−1.66, +2.71] |
| XFUND-zh | 25 | 98.60 | PaddleOCR (GPU) | 98.64 | −0.04 [−0.29, +0.33] |
| XFUND-pt | 25 | 96.44 | SumoOCR tiny (CPU) | 96.55 | −0.11 [−0.70, +0.72] |
| ScreenParse | 40 | 66.42 | SumoOCR tiny (CPU) | 67.27 | −0.85 [−4.07, +2.06] |
| XFUND-es | 25 | 97.91 | PaddleOCR v5 server (GPU) | **98.33** | −0.42 [−0.80, −0.02] |
| OmniDocBench | 60 | 96.27 | PaddleOCR (GPU) | **97.29** | −1.01 [−2.03, −0.49] |
| XFUND-fr | 25 | 91.50 | PaddleOCR (GPU) | **94.60** | −3.10 [−4.58, −1.23] |

- Each interval uses 400 paired bootstrap samples of the shared images, without a correction for multiple comparisons. An interval containing zero leaves the difference uncertain.
- CC-OCR covers 55 images shared with SumoOCR across French, Spanish, Italian, German and Portuguese. ROBUST covers nine variants of 20 pages. Resampling individual variants may understate uncertainty.
- PaddleOCR GPU used the PaddleOCR 3.8 defaults, primarily PP-OCRv6 medium. XFUND-es used the v5 server configuration. Against the default configuration on XFUND-es the result was inconclusive.
- Missing accents accounted for much of the gap on Spanish and French forms. Three handwritten pages accounted for about 70% of the summed per-page gap on OmniDocBench.

</details>

<details>
<summary><strong>Diacritics</strong> · when to enable <code>--accents</code></summary>

Microsoft’s DLL and the port sometimes read `teléfono` as `telefono` or `année` as `annee`. In a separate check on 250 XFUND pages across five languages, they agreed on which accented tokens they recovered. The optional mode uses the same model to reread selected Latin lines with more space around the letters.

On the 40 VinText images above, `--accents` raised token F1 by **1.03 points**. It slightly reduced F1 on TextOCR. These scores use the v1.0.0 mode results on the matching image IDs.

| Matched sample | Images | Default F1 | With `--accents` | Change |
| --- | ---: | ---: | ---: | ---: |
| VinText | 40 | 78.02 | 79.05 | +1.03 |
| XFUND-fr | 25 | 91.50 | 92.44 | +0.94 |
| XFUND-es | 25 | 97.91 | 98.43 | +0.52 |
| XFUND-pt | 25 | 96.44 | 96.93 | +0.49 |
| XFUND-de | 25 | 97.26 | 97.58 | +0.32 |
| XFUND-it | 25 | 97.07 | 97.11 | +0.04 |
| TextOCR | 60 | 77.79 | 77.75 | −0.04 |

An earlier prototype recovered 4,300 of 4,807 accented tokens on 570 held-out pages, up from 4,150. The [release benchmark](BENCHMARKS.md#diacritics) covers 18 page datasets with up to 120 images each.

</details>

<details>
<summary><strong>Cropped words and lines</strong> · 7 datasets with <code>--crop</code>, before <code>--best</code> existed</summary>

A page detector can miss or split tightly cropped text. If your app already isolates a word or line, use `--crop --best`, which scores higher than everything in this table ([results](BENCHMARKS.md#best-accuracy-mode)). Plain `--crop` only skips detection. On 300 Japanese lines this reduced character error rate from **14.11% to 5.01%**. The optional `--crop --crop-fallback 0.5` retry helped on blurry IC15w words but hurt on SVT.

The first five rows show word accuracy. The last two show **100 − character error rate**. Higher is better in both cases. The optional columns use the release tests on the same image IDs. The default pipeline received resized and padded word images, while crop mode used the originals.

| Dataset | Images | Default | `--crop` | With retry | Other engine | Score |
| --- | ---: | ---: | ---: | ---: | --- | ---: |
| IIIT5K | 150 | 89.33 | 88.67 | 89.33 | PaddleOCR (GPU) | 93.33 |
| IC13 | 150 | 86.67 | 93.33 | 93.33 | PaddleOCR (GPU) | 96.00 |
| IC15w | 150 | 64.67 | 72.67 | 75.33 | PaddleOCR (GPU) | 82.67 |
| SVT | 150 | 85.33 | 91.33 | 90.00 | PaddleOCR (GPU) | 91.33 |
| SVTP | 150 | 73.33 | 75.33 | 79.33 | PaddleOCR (GPU) | 89.33 |
| XFUND-ja-lines | 300 | 85.89 | 94.99 | 94.99 | Hayai (GPU) | 96.41 |
| IAM | 150 | 71.27 | 73.03 | 74.75 | PaddleOCR v6 small (CPU) | 88.36 |

See the [full 11,299-image crop benchmark](BENCHMARKS.md#words-and-lines) for the larger release test, which reports character error rate directly.

</details>

<details>
<summary><strong>Speed, CPU and memory</strong> · 8 configurations on the same 40 ICDAR2015 images</summary>

In the December 9 study, OneOCR on CPU averaged **86 ms per image** and PaddleOCR on GPU averaged **84 ms**. Tesseract fast used less CPU time but scored much lower on this scene-text sample.

| Configuration | Token F1 | Mean (ms) | p95 (ms) | CPU (ms) | Peak commit (MiB) | Cold start (s) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| OneOCR (CPU) | 73.43 | 86 | 113 | 543 | 610 | 0.55 |
| PaddleOCR (GPU) | 68.37 | 84 | 106 | 97 | 3,211 | 3.80 |
| PaddleOCR v6 small (CPU) | 63.52 | 397 | 479 | 4,333 | 1,981 | 4.05 |
| EasyOCR (CPU) | 30.32 | 2,298 | 2,652 | 13,645 | 2,195 | 9.19 |
| RapidOCR v6 tiny (OpenVINO, CPU) | 47.86 | 82 | 108 | 315 | 1,193 | 1.45 |
| SumoOCR tiny (CPU) | 46.95 | 85 | 100 | 924 | 719 | 0.52 |
| Tesseract fast (CPU) | 3.54 | 49 | 71 | 49 | 418 | 0.49 |
| docTR (GPU) | 50.13 | 46 | 53 | 275 | 3,297 | 5.47 |

The test ran one engine at a time on Windows 11 with an Intel Core i5-12400F, 32 GB RAM and a GeForce RTX 3070 with 8 GB VRAM. Mean and p95 measure elapsed OCR time after three warm-up calls, excluding image decoding. CPU time adds up work across threads. Peak commit measures process memory and excludes VRAM. Cold start is the median of three fresh launches to read one FUNSD page.

</details>

<details>
<summary><strong>GPU vision-language models</strong> · results and hardware limits</summary>

The study tested smaller subsets, about 10% or 25% of the main samples. Each row counts datasets with at least three images in common. The same paired 95% interval rule applies. Sample sizes vary across models.

| GPU model | OneOCR higher | Inconclusive | GPU model higher | Datasets favoring the GPU model |
| --- | ---: | ---: | ---: | --- |
| Surya (CUDA) | 8 | 9 | 1 | IAM |
| HunyuanOCR | 2 | 12 | 4 | ScreenParse, FUNSD, IC15w, SVTP |
| DeepSeek-OCR-2 (official) | 6 | 12 | 0 | — |
| Unlimited-OCR | 11 | 7 | 0 | — |
| LightOnOCR-2 1B (official) | 7 | 9 | 2 | ROBUST, IAM |
| GLM-OCR | 9 | 12 | 2 | CORD, SVT |
| PaddleOCR-VL 1.8 (official) | 10 | 9 | 4 | XFUND-de, XFUND-es, ROBUST, SVT |

Surya scored 96.5 against OneOCR’s 70.8 on 15 handwritten IAM lines (100 − character error rate). GLM-OCR scored 97.4 against 95.6 on 10 CORD receipts (token F1). These small samples make individual images especially influential.

DeepSeek-OCR-2, Unlimited-OCR and the official PaddleOCR-VL pipeline exceeded the card’s 8 GB of VRAM and used system memory. Their timings depend heavily on that hardware limit. Surya was tested on CUDA only.

</details>

## Downloads

| Platform | Download | Test coverage |
| --- | --- | --- |
| Windows | [x64](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.2.0/oneocr-1.2.0-nomodel-win-x64.zip) · [ARM64](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.2.0/oneocr-1.2.0-nomodel-win-arm64.zip) | x64 tested on hardware. ARM64 cross-built only. |
| Linux | [x64](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.2.0/oneocr-1.2.0-nomodel-linux-x64.tar.gz) · [ARM64](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.2.0/oneocr-1.2.0-nomodel-linux-arm64.tar.gz) | Both architectures tested under QEMU. |
| macOS | [Intel](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.2.0/oneocr-1.2.0-nomodel-macos-x64.tar.gz) · [Apple silicon](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.2.0/oneocr-1.2.0-nomodel-macos-arm64.tar.gz) | Both cross-built. Runtime testing still needed. |
| Browser | [WebAssembly](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.2.0/oneocr-1.2.0-nomodel-wasm.zip) · [WebGPU](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.2.0/oneocr-1.2.0-nomodel-webgpu.zip) | CPU recommended. WebGPU requires JSPI and is experimental. |

[All releases](https://github.com/delolimancer/OneOCR-standalone/releases) · [Source code with all eight SDKs](https://github.com/delolimancer/OneOCR-standalone/archive/refs/heads/main.zip) · [SHA-256 checksums](SHA256SUMS) · [Platform requirements](SUPPORT.md)

Each archive in [`packages/`](packages/) matches its v1.2.0 release download. Extract the entire archive for your target before running the examples.

## Quick start

### Windows

1. Open **`OneOCR-Setup.exe`** in the extracted folder. No Python installation is needed.
2. Drag your copy of `oneocr.onemodel` from Snipping Tool into the window or click **Choose model file**.
3. Setup creates `model/`, verifies the extracted files and reads a sample image. Click **Try an image** to read your own file.

<details>
<summary>Show the Windows model picker</summary>

![OneOCR Setup with the model picker and drop area](docs/windows-setup.png)

</details>

### Linux and macOS

Copy an existing `model/` into the unpacked SDK, or run the extractor once with Python and PyCryptodome.

```sh
python3 -m pip install pycryptodome
python3 oneocr_extract.py "/path/to/oneocr.onemodel" model
```

The native CLI runs without Python. Try the included image from the SDK directory.

```sh
./oneocr --text model selftest/images/en_small_line.png
# Small single line 42
```

On Windows the equivalent command is `.\bin\oneocr_cli.exe --text model selftest\images\en_small_line.png`. Omit `--text` to get JSON with line and word boxes, reading order and confidence scores.

### Browser

Start with the WebAssembly package. Run `python serve.py` in its directory, open <http://127.0.0.1:8765/> and select the extracted `model/` folder and an image. The browser reads both locally. An existing web app can serve the SDK files directly.

## Embed in an app

**Desktop** — Link the prebuilt library through the [C API](include/oneocr_core.h) or use the [C++17 wrapper](sdk/cpp/oneocr.hpp) or [Python binding](sdk/python/oneocr.py). The [desktop integration guide](sdk/desktop/INTEGRATE.md) covers CMake, runtime libraries and working examples.

```cpp
#include <oneocr.hpp>

// Pass the extracted model folder and the ONNX Runtime library from the SDK.
oneocr::Engine ocr(modelDir, ortPath);
// Reuse the instance for each image. Input pixels are interleaved 8-bit RGB.
std::string json = ocr.run(rgb, width, height, strideBytes);
```

Call `ocr.set_mode("best", "1")` before the first image for the best accuracy. In Python, pass `best=True`.

**Web** — Both browser SDKs expose the same JavaScript API. Use a directory picker for the model and a file input for the image.

```js
import { createOCR } from "./oneocr/sdk.js";

const ocr = await createOCR(folderInput.files);   // or createOCR(files, { modes: { best: "1" } })
try {
  const { lines } = await ocr.run(imageInput.files[0]);
  console.log(lines.map(line => line.text).join("\n"));
} finally {
  ocr.terminate();
}
```

[WebAssembly example](sdk/browser/wasm/README.md) · [WebGPU example](sdk/browser/webgpu/README.md) · [Hosting and Chrome / Edge extension](WEB.md)

## Optional recognition modes

Default mode follows Microsoft OneOCR’s behavior. Enable these options when the input calls for them.

| Input | CLI option | What changes |
| --- | --- | --- |
| Anything, when accuracy matters most | `--best` | Turns on the next four: `--accents`, `--lexicon`, `--smalltext` and `--sizefix`. |
| Latin text with doubtful words, handwriting | `--lexicon` | Reads doubtful lines with several of the model's own recognizers and settles them with word lists. |
| Pages with very small text | `--smalltext` | Finds the text again on an enlarged page. |
| Latin text with missing diacritics | `--accents` | Rechecks lines for dropped accents. |
| Images outside the 50–10,000 px range | `--sizefix` | Adapts the input and maps boxes back to the original image. |
| A single cropped word or line | `--crop`, best with `--best` | Skips page detection and runs the recognizer directly. Returns no lines when the picture holds no text. |
| Crops that all hold text | `--crop --no-crop-check` | Reads every crop, however doubtful. |
| Low-confidence crops | `--crop --crop-fallback 0.5` | Retries recognition below 0.5 confidence. Experimental. `--crop --best` is more accurate. |

[Mode benchmarks](BENCHMARKS.md#other-optional-modes) · [CLI and self-tests](QUICKSTART.md) · [Native API notes](docs/NATIVE.md) · [Release notes](RELEASE_NOTES.md) · [Changelog](CHANGELOG.md)

## License

This independent project is unaffiliated with Microsoft. The [MIT license](LICENSE) covers the project’s own code and documentation. Microsoft retains the rights to its model and `oneocr.dll`. Keep the original file and extracted resources local.

The [word lists](wordlists/README.md) used by `--best` keep their own licenses: CC BY-SA 4.0 (wordfreq) and ODC-BY 1.0 (FineWeb).

See [third-party notices](THIRD_PARTY_NOTICES.md) for ONNX Runtime and the other bundled components.
