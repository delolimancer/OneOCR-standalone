# OneOCR Standalone

**An optimized, cross-platform C++ port of Microsoft OneOCR from Windows Snipping Tool.**

OneOCR Standalone runs the original OneOCR model offline on Linux, macOS, Windows and in the browser.

The port replaces `oneocr.dll` with C++ code that detects text, recognizes lines, locates words, scores confidence and determines reading order. The SDKs include ONNX Runtime for inference. Your app can run OneOCR without installing Windows or Snipping Tool and without calling a Microsoft service.

**You supply `oneocr.onemodel`.** Extract it once with the included tool and reuse the same `model/` folder on all eight targets. Microsoft’s model and original DLL are excluded from the downloads.

[Download an SDK](#downloads) · [Quick start](#quick-start) · [Integration](#embed-in-an-app) · [Full benchmarks](BENCHMARKS.md) · [Build from source](BUILD.md)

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

## Downloads

| Platform | Download | Test coverage |
| --- | --- | --- |
| Windows | [x64](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.0.0/oneocr-1.0.0-nomodel-win-x64.zip) · [ARM64](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.0.0/oneocr-1.0.0-nomodel-win-arm64.zip) | x64 tested on hardware. ARM64 cross-built only. |
| Linux | [x64](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.0.0/oneocr-1.0.0-nomodel-linux-x64.tar.gz) · [ARM64](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.0.0/oneocr-1.0.0-nomodel-linux-arm64.tar.gz) | Both architectures tested under QEMU. |
| macOS | [Intel](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.0.0/oneocr-1.0.0-nomodel-macos-x64.tar.gz) · [Apple silicon](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.0.0/oneocr-1.0.0-nomodel-macos-arm64.tar.gz) | Both cross-built. Runtime testing still needed. |
| Browser | [WebAssembly](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.0.0/oneocr-1.0.0-nomodel-wasm.zip) · [WebGPU](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.0.0/oneocr-1.0.0-nomodel-webgpu.zip) | CPU recommended. WebGPU requires JSPI and is experimental. |

[All releases](https://github.com/delolimancer/OneOCR-standalone/releases) · [Source code with all eight SDKs](https://github.com/delolimancer/OneOCR-standalone/archive/refs/heads/main.zip) · [SHA-256 checksums](SHA256SUMS) · [Platform requirements](SUPPORT.md)

Each archive in [`packages/`](packages/) matches its v1.0.0 release download. Extract the entire archive for your target before running the examples.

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

**Web** — Both browser SDKs expose the same JavaScript API. Use a directory picker for the model and a file input for the image.

```js
import { createOCR } from "./oneocr/sdk.js";

const ocr = await createOCR(folderInput.files);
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
| Latin text with missing diacritics | `--accents` | Rechecks lines for dropped accents. |
| Images outside the 50–10,000 px range | `--sizefix` | Adapts the input and maps boxes back to the original image. |
| A single cropped word or line | `--crop` | Skips page detection and runs the recognizer directly. |
| Low-confidence crops | `--crop --crop-fallback 0.5` | Retries recognition below 0.5 confidence. Experimental. |

[Mode benchmarks](BENCHMARKS.md#optional-modes) · [CLI and self-tests](QUICKSTART.md) · [Native API notes](docs/NATIVE.md) · [Release notes](RELEASE_NOTES.md) · [Changelog](CHANGELOG.md)

## License

This independent project is unaffiliated with Microsoft. The [MIT license](LICENSE) covers the project’s own code and documentation. Microsoft retains the rights to its model and `oneocr.dll`. Keep the original file and extracted resources local.

See [third-party notices](THIRD_PARTY_NOTICES.md) for ONNX Runtime and the other bundled components.
