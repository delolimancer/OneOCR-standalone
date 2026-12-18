Choose **one SDK** for your app, or download the **[complete source with all eight SDKs](https://github.com/delolimancer/OneOCR-standalone/archive/refs/tags/v1.0.0.zip)**. Each SDK is prebuilt and runs OCR locally.

**Bring your own `oneocr.onemodel`.** The original file, extracted resources and `oneocr.dll` are excluded from every download. Keep them on your device. The same extracted folder works across the eight packages.

| Download | Package | Coverage or requirements |
|---|---|---|
| [Windows x64](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.0.0/oneocr-1.0.0-nomodel-win-x64.zip) | `oneocr-1.0.0-nomodel-win-x64.zip` | Tested on Windows x64 |
| [Windows ARM64](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.0.0/oneocr-1.0.0-nomodel-win-arm64.zip) | `oneocr-1.0.0-nomodel-win-arm64.zip` | Cross-built, runtime unverified |
| [Linux x64](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.0.0/oneocr-1.0.0-nomodel-linux-x64.tar.gz) | `oneocr-1.0.0-nomodel-linux-x64.tar.gz` | Tested under QEMU |
| [Linux ARM64](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.0.0/oneocr-1.0.0-nomodel-linux-arm64.tar.gz) | `oneocr-1.0.0-nomodel-linux-arm64.tar.gz` | Tested under QEMU |
| [macOS Intel](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.0.0/oneocr-1.0.0-nomodel-macos-x64.tar.gz) | `oneocr-1.0.0-nomodel-macos-x64.tar.gz` | Cross-built, runtime unverified |
| [macOS Apple Silicon](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.0.0/oneocr-1.0.0-nomodel-macos-arm64.tar.gz) | `oneocr-1.0.0-nomodel-macos-arm64.tar.gz` | Cross-built, runtime unverified |
| [Browser · WebAssembly](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.0.0/oneocr-1.0.0-nomodel-wasm.zip) | `oneocr-1.0.0-nomodel-wasm.zip` | CPU, automatic single-thread fallback |
| [Browser · WebGPU](https://github.com/delolimancer/OneOCR-standalone/releases/download/v1.0.0/oneocr-1.0.0-nomodel-webgpu.zip) | `oneocr-1.0.0-nomodel-webgpu.zip` | Experimental, needs JSPI and WebGPU |

### First run

- **Windows** — Extract the entire ZIP. Open `OneOCR-Setup.exe` and drop in your model. Setup verifies the extracted files and reads a sample image. No Python required.
- **Linux or macOS** — Reuse the extracted folder or use `oneocr_extract.py` with PyCryptodome. See `QUICKSTART.md`.
- **Desktop integration** — Read `INTEGRATE.md` for CMake, C, C++17 and Python examples. Pass your own model directory to the engine.
- **Browser integration** — Use `createOCR` from `sdk.js` and select the extracted folder. Each package includes TypeScript declarations, a demo and a local server. WebGPU needs cross-origin isolation and a compatible browser.

The Chrome / Edge extension is available in the source tree. The two automatic GitHub source downloads include the same eight files under `packages/`.

[Checksums](https://github.com/delolimancer/OneOCR-standalone/blob/v1.0.0/SHA256SUMS) · [Quick start](https://github.com/delolimancer/OneOCR-standalone/blob/v1.0.0/QUICKSTART.md) · [Compatibility and tests](https://github.com/delolimancer/OneOCR-standalone/blob/v1.0.0/SUPPORT.md)
