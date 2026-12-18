# OneOCR standalone 1.0.0

OneOCR standalone is an OCR engine that reproduces the text-recognition pipeline of Windows Snipping Tool's
`oneocr.dll`: detector, line reading, rejection and reading order. It is a portable C++ library with a C API, a
command-line tool, Python / C / C++ bindings, a WebAssembly module for the browser and a Chrome / Edge extension.
It needs neither the DLL nor Windows.

> **Bring your own `oneocr.onemodel`.** This project ships an extractor. Microsoft’s original model,
> the extracted files and `oneocr.dll` are excluded from the source tree and all release downloads.
> This project is independent of Microsoft.

## Downloads

**[Get the complete source and all eight SDKs](https://github.com/delolimancer/OneOCR-standalone/archive/refs/tags/v1.0.0.zip)** or pick one archive below. The source includes the C++ engine, CLI, Windows Setup, extractors, bindings, browser code and extension. Each file in [`packages/`](packages/) matches the corresponding [Release download](https://github.com/delolimancer/OneOCR-standalone/releases/tag/v1.0.0) byte for byte.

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

Extract one package for your target. **You can reuse a single local `model/` folder across all eight builds.**
The engine and runtimes are prebuilt. No model download occurs. See [checksums](SHA256SUMS) and [test coverage](SUPPORT.md).

## Windows quick start

1. Download the Windows ZIP for your computer and **extract the entire ZIP** to a writable folder.
2. Open **`OneOCR-Setup.exe`**. Drop your own `oneocr.onemodel` from Windows Snipping Tool into the window or
   click **Choose model file**. You can leave the original file where it is.
3. Setup verifies the saved files, reads a sample image and creates `model/` beside the app.
   Click **Try an image** to read text, then **Copy text** to copy it.

![OneOCR Setup showing the file picker and drop area](docs/windows-setup.png)

Setup and OCR work offline with no Python installation. Reopen Setup to use the existing model.
The window supports English and Vietnamese. Keep the original and extracted files on your machine.

## Linux and macOS

Use a `model/` folder prepared on Windows or extract the original file once. Run these commands inside the unpacked SDK. Only the extraction step uses Python.

```sh
python3 -m pip install pycryptodome
python3 oneocr_extract.py "/path/to/oneocr.onemodel" model
./oneocr --text model selftest/images/en_small_line.png
```

## Embed in an app

**Desktop** — Follow [INTEGRATE.md](sdk/desktop/INTEGRATE.md) in your unpacked SDK. Use the C ABI, C++17 wrapper or Python binding. With CMake, set `-DOneOCR_DIR=/path/to/unpacked-sdk` and add the following after defining your app target.

```cmake
find_package(OneOCR CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE OneOCR::Core)
oneocr_stage_runtime(my_app)
```

At runtime pass the path to the user's extracted folder and the ONNX Runtime library to the engine.
The helper copies only runtime libraries. It leaves model selection to your app.

**Browser** — Pick [WebAssembly](sdk/browser/wasm/README.md) for CPU or [WebGPU](sdk/browser/webgpu/README.md) for experimental GPU recognition. Copy the files listed in that SDK's README into your web app. Given a folder picker (`webkitdirectory`) and an image file input, call

```js
import { createOCR } from "./oneocr/sdk.js";
const ocr = await createOCR(folderInput.files);
const { lines } = await ocr.run(imageInput.files[0]);
console.log(lines.map(line => line.text).join("\n"));
ocr.terminate(); // Or reuse the instance for more images before terminating it.
```

For a local demo, run `python serve.py` in the browser package and select the extracted folder. See [WEB.md](WEB.md) for hosting, the optional Chrome / Edge extension and GPU requirements.

## Compatibility

- **Default mode = the DLL's behaviour.** On Windows x64 the default result equals the reference engine's bit for
  bit on all 21,520 benchmark images, and `oneocr.dll`'s on 19,597 of 20,160. The other 563 differ from the DLL
  exactly as the reference engine always has (a known parity gap, mostly large pages); see `SUPPORT.md`.
- **Other platforms** run the same code with another compiler, libm and ONNX Runtime build. Their small numerical
  differences are measured and listed in `SUPPORT.md`.
- **Improved modes are opt-in** and differ from the DLL by design: `accents`, `sizefix`, `crop`. `crop_fallback`
  and the WebGPU backend are EXPERIMENTAL.

## Command-line output

[`QUICKSTART.md`](QUICKSTART.md) has the steps for each platform: Windows, Linux, macOS, the browser, the extension,
Python, C and C++.
What changed: [`CHANGELOG.md`](CHANGELOG.md) and [`RELEASE_NOTES.md`](RELEASE_NOTES.md).

```
bin\oneocr_cli.exe model page.png            # Windows
./oneocr model page.png                      # Linux / macOS
```

For plain text add `--text`. In JSON mode each CLI record includes `image` and either `result` or `error`. The C API returns the recognition result directly. Its `lines` array contains text, boxes, word confidences and other metadata.

## Public C API

`include/oneocr_core.h`:

```
void* oc_create(const char* model_dir, const char* ort_library, int threads);   // NULL: oc_last_error()
int   oc_set_threads(void* h, int threads, int det_threads);
int   oc_set_mode(void* h, const char* name, const char* value);               // accents / sizefix / crop / ...
char* oc_run(void* h, const uint8_t* rgb, int width, int height, int stride);   // JSON, free with oc_free
void  oc_free(char* s);
const char* oc_error(void* h);
const char* oc_last_error(void);
void  oc_destroy(void* h);
```

- **Handles:**
  - A handle runs one `oc_run` at a time and already uses every core. Use one handle per thread for concurrent
    pages.
  - Handles can be created and destroyed any number of times; `oc_destroy` frees all of a handle's memory.
- **Image size:** the default mode refuses images outside 50..10000 px, as the DLL does. `sizefix` reads them.
- **`fallback`** counts places where an image would need a code path that only the reference engine has. It was 0
  on every benchmark image.
- **Out of memory:**
  - `oc_run` returns NULL with an error that says where, for example `line run: ... bad_alloc`.
  - A line that fails fails the whole page, so a result never has lines missing.
  - The handle stays usable.
  - If a model cannot be loaded on first use, that handle keeps failing: destroy it and create a new one.
  - On Linux an allocation fails like this only under an address-space limit or with overcommit off. Otherwise the
    kernel's OOM killer may end the process (`SUPPORT.md`).

## Bindings

- **Python:** `sdk/python/oneocr.py` uses ctypes and needs no package; Pillow is needed only for `run_file`.
- **C:** `sdk/c/example.c`.
- **C++:** `sdk/cpp/oneocr.hpp`, a header-only C++17 RAII wrapper that throws exceptions instead of returning NULL,
  with `sdk/cpp/example.cpp`.
- **JavaScript:** `sdk.js` wraps `oneocr.js`, an ES module (types in `oneocr.d.ts`) that runs the engine in a worker. The API is in
  [`WEB.md`](WEB.md).

## Modes

| Mode | CLI | What | Default |
|---|---|---|---|
| default | — | `oneocr.dll`'s behaviour | on |
| `accents` | `--accents` | re-reads Latin lines whose accents the default reading drops | off |
| `sizefix` | `--sizefix [asis\|scaleN\|padN]` | reads images outside 50..10000 px | off |
| `crop` | `--crop` | reads a single word or line crop without the detector | off |
| `crop_fallback` | `--crop-fallback CONF` | EXPERIMENTAL: re-reads a crop at a smaller scale when its confidence is below CONF | off |

## Self-test

Every desktop package has a `selftest/` directory. Run the checks from the package root.

- `python selftest/selftest.py model` OCRs synthetic pages in the default and accents modes. It compares the results with the
  Windows x64 build's and checks the Python binding. The pages cover Latin, Vietnamese, Chinese, Japanese, Korean
  and Cyrillic text, plus rotated, inverted and JPEG pages.
- `python selftest/runtime_check.py` needs no model folder. It checks that the library, ONNX Runtime and the system ICU load.
- `selftest/selftest.ps1` (Windows) needs no Python.

`docs/ci/github-actions-runtime-check.yml` is a workflow template that runs `runtime_check.py` on hosted runners for
every desktop platform. It is not enabled and never uploads models.

## Building from source

For a custom build, see [`BUILD.md`](BUILD.md). Windows builds use MSVC. Linux and macOS are cross-built with zig. WebAssembly uses
emsdk 4.0.23 with ONNX Runtime 1.27.0 static libraries.

## Licences

OneOCR standalone is released under the [MIT License](LICENSE). The licence covers this project's own code and
documentation. It grants no rights to Microsoft's models or to `oneocr.dll`, which are not part of the project.

Third-party components keep their own licences. `THIRD_PARTY_NOTICES.md` lists the third-party components with their versions and licences. The licence texts are in
`licenses/`.

| Component | Licence | Where |
|---|---|---|
| ONNX Runtime | MIT, with its own third-party notices | every package |
| libjpeg-turbo | IJG, BSD-3-Clause and zlib | every package |
| stb_image | MIT or public domain | every package |
| ICU | Unicode licence | web package, extension, Linux packages |
| Emscripten | MIT / University of Illinois | web package and extension |
| Dawn | BSD-3-Clause | WebGPU build only |
| Microsoft Visual C++ runtime | Visual Studio redistributable files | Windows packages |
| OneOCR models (`model/`) | Microsoft's, not covered by the MIT licence | supplied and extracted locally by the user |

Windows and macOS use the system ICU. The Linux packages ship ICU 72.1 for machines without one; a system ICU is
used first.

## Not included

- `oneocr.onemodel`, the contents of `model/` and `oneocr.dll`.
- The project's research code and benchmark data.
