# OneOCR standalone 1.2.0 — quick start

This guide covers every package: Windows, Linux, macOS, the browser, the Chrome / Edge extension, Python, C and C++.
What was tested on each platform is in [`SUPPORT.md`](SUPPORT.md).

## 1. Prepare your own model

You need your own `oneocr.onemodel` from Windows Snipping Tool. The location varies by version.
On the tested installation it was under `C:\Program Files\WindowsApps\Microsoft.ScreenSketch_*\SnippingTool\`.

### Windows desktop

1. Extract **all** files from the Windows ZIP to a writable folder. Keep `bin/`, `selftest/` and `wordlists/` next to Setup.
2. Double-click **`OneOCR-Setup.exe`**. Choose the original file or drag it onto the window.
3. The app extracts the files locally and checks their SHA-256 hashes after writing them. It runs the bundled CLI
   against a sample image and expects “Small single line 42”. Only then does it publish the new `model/` folder.
4. Click **Try an image** to read your own image with the best accuracy mode, then **Copy text**. You can also drop an image into the ready window.
   **Open model folder** shows the directory you can reuse in the SDK, web demo or extension.

Setup works offline and needs neither Python nor administrator privileges. You can switch between English and
Vietnamese at the top of the window. Reopening the app runs the sample check on the existing model.
For a different model, rename the old folder first or use a fresh copy of the package. Setup never replaces it.

### Portable Python extractor

For Linux, macOS or an alternative on Windows, use `oneocr_extract.py` in the source, desktop or web download.
Run these commands from its folder, using `python3` if needed.

```sh
python -m pip install pycryptodome
python oneocr_extract.py "/path/to/oneocr.onemodel" model
```

You can also supply the original file in the working directory under its original name and run
`python oneocr_extract.py`. The extractor reads local files only. Use a new or empty output directory.
The result contains `model/manifest.json`, `model/config.pb` and `model/resources/`. Reuse this directory on future runs.
The CLI and SDK take the **directory** as input. A different model version may change the self-test results.

Keep the original and extracted files on your own machine. Exclude them from Git, release uploads, hosted web
assets and issue attachments. To keep the output outside the project, replace `model` with the desired local
path in both the extraction and OCR commands. On a public web host, publish only the web page, JavaScript and WebAssembly assets. See section 5.

### Check downloads

Compare your archive with the matching entry in the [release checksums](https://github.com/delolimancer/OneOCR-standalone/blob/v1.2.0/SHA256SUMS). Each desktop and web package also has an internal
`SHA256SUMS` for the shipped files.

```sh
sha256sum oneocr-1.2.0-nomodel-linux-x64.tar.gz
shasum -a 256 oneocr-1.2.0-nomodel-macos-arm64.tar.gz
```

```powershell
Get-FileHash oneocr-1.2.0-nomodel-win-x64.zip -Algorithm SHA256
```

## 2. Windows (x64, ARM64)

Status: x64 REGRESSION VERIFIED. ARM64 BUILD VERIFIED, runtime UNVERIFIED (it starts, but has never read an image).

Requirements:
- Windows 10 version 1903 or later (it provides ICU).
- The package includes the Visual C++ runtime DLLs in `bin/`. The native Setup app and CLI need no Python.

```
Expand-Archive oneocr-1.2.0-nomodel-win-x64.zip -DestinationPath .
cd oneocr-1.2.0-nomodel-win-x64
.\OneOCR-Setup.exe                         # select the file and complete setup once
bin\oneocr_cli.exe model page.png                     # JSON, one object per image
bin\oneocr_cli.exe --text model page.png              # text only
bin\oneocr_cli.exe model --list images.txt            # many images in one process (one path per line)
bin\oneocr_cli.exe --best model page.png              # best accuracy, slower (off by default)
bin\oneocr_cli.exe --crop --best model word.png       # one cropped word or line
```

`onnxruntime.dll` and the Visual C++ runtime DLLs sit next to the executable in `bin/`.

For unattended use, run `OneOCR-Setup.exe --install "C:\path\to\oneocr.onemodel"` from the Windows package
with a process launcher that waits for the exit code. Use `--check` to repeat the OCR sample test.
Zero indicates success. A nonzero code indicates a failed operation. The switch `--install` requires a fresh
destination with no existing `model/` directory.

To check the package without Python, run the PowerShell self-test below. The Python self-test is optional.

```
python selftest\selftest.py model
powershell -ExecutionPolicy Bypass -File selftest\selftest.ps1 model    # without Python (line texts only)
```

On ARM64, run the self-test first and keep `selftest\selftest_report.json` if it does not pass.

## 3. Linux (x64, ARM64)

Status: RUNTIME VERIFIED, in QEMU emulation of Debian 13 (no real hardware).

Requirements:
- glibc 2.17 or later.
- ICU: the system's `libicuuc` when there is one. Otherwise `./oneocr` and `sdk/python/oneocr.py` use
  `lib/libicuuc.so.72` (ICU 72.1, shipped). A C / C++ program that loads `lib/oneocr_core.so` itself sets
  `ONEOCR_ICU_LIB=<package>/lib/libicuuc.so.72` on a machine without ICU.

```
tar xzf oneocr-1.2.0-nomodel-linux-x64.tar.gz
cd oneocr-1.2.0-nomodel-linux-x64
# Prepare the model here as in section 1, or point the engine at your existing folder.
./oneocr model page.png
./oneocr --text model page.png
./oneocr --best --text model page.png      # best accuracy, slower (off by default)
python3 selftest/selftest.py model
```

`./oneocr` runs `bin/oneocr_cli` with the ONNX Runtime shipped in `lib/`. Set `ONEOCR_ORT_LIB` to use another one.

**Memory:** with the default kernel settings (overcommit), the kernel's OOM killer may end the process before an
allocation can fail.
- To get an error from `oc_run` instead, limit the address space (`ulimit -v`) or turn overcommit off
  (`vm.overcommit_memory=2`).
- A service that must survive memory pressure should run the engine in a worker process it can restart.

## 4. macOS (Intel, Apple Silicon)

Status: BUILD VERIFIED, runtime UNVERIFIED (it starts, but has never read an image on a Mac). Run the self-test first.

Requirements:
- macOS 14.0 or later on Apple Silicon, 13.4 or later on Intel. The shipped ONNX Runtime builds need these versions.
- ICU: the system's `libicucore`.

The binaries are not notarized. The Apple Silicon binary is ad-hoc signed.

```
tar xzf oneocr-1.2.0-nomodel-macos-arm64.tar.gz
cd oneocr-1.2.0-nomodel-macos-arm64
# Prepare the model here as in section 1, or point the engine at your existing folder.
./oneocr model page.png
python3 selftest/selftest.py model
```

## 5. Browser

Unpack `oneocr-1.2.0-nomodel-wasm.zip` for CPU or `oneocr-1.2.0-nomodel-webgpu.zip` for experimental GPU recognition.
Run `python serve.py` in that folder. Open <http://127.0.0.1:8765/>, choose the extracted model folder and an image, and click **Read image**.
The model and images stay local. The demo uses a local web server. Your own app can serve the SDK files without Python.
Use `createOCR` from `sdk.js` as shown in the browser package README. For the GPU package use a browser with WebGPU and WebAssembly JSPI and enable cross-origin isolation.

## 6. Chrome / Edge extension

From the full source download run `python tools/web/build_extension.py`. Enable developer mode at `chrome://extensions` or `edge://extensions`,
click **Load unpacked** and select `build/extension/`. In the extension's options, import the extracted model folder once.
The extension stores the files in browser-private storage. Use the popup or the image context menu to read text.

## 7. Python

`sdk/python/oneocr.py` uses ctypes and needs no other package (Pillow only for `run_file`). It finds the library and
ONNX Runtime of the package it is in. From the extracted desktop package root, after `python -m pip install pillow`,
run the following code. When embedding, pass the path to the user’s local model directory.

```python
import sys
sys.path.insert(0, "sdk/python")
from oneocr import OneOCR

with OneOCR("model") as ocr:
    result = ocr.run_file("page.png")             # or ocr.run(rgb_bytes, width, height)
    for line in result["lines"]:
        print(line["text"])
```

## 8. C and C++

See `INTEGRATE.md` in the desktop package for CMake integration, runtime deployment and example tests.

The build lines are also at the top of `sdk/c/example.c` and `sdk/cpp/example.cpp`. The examples read a binary PPM;
real programs decode the image themselves and pass RGB pixels to `oc_run`.

```
# Linux
cc example.c -I../../include -L../../lib -l:oneocr_core.so -Wl,-rpath,'$ORIGIN/../../lib' -o example
# macOS
cc example.c -I../../include ../../lib/oneocr_core.dylib -Wl,-rpath,@executable_path/../../lib -o example
# Windows (MSVC; run next to bin\oneocr_core.dll)
cl example.c /I..\..\include ..\..\lib\oneocr_core.lib

./example ../../model image.ppm [ORT_LIBRARY]
```

To ship a program: Windows, put every file of `bin/` (the engine, ONNX Runtime and the Visual C++ runtime DLLs)
next to your executable; Linux and macOS, keep `lib/` where the rpath points. Pass the model folder's path to
`oc_create`. On Linux without a system ICU, set `ONEOCR_ICU_LIB` to `lib/libicuuc.so.72` before the first `oc_create`.

C++: `sdk/cpp/oneocr.hpp` is a header-only C++17 RAII wrapper (`oneocr::Engine`) that throws `oneocr::Error` (a
`std::runtime_error`) instead of returning NULL. Build it like the C example, with `-std=c++17` (MSVC: `/EHsc /std:c++17`).

## 9. Best accuracy

`--best` turns on every option that reads better: `--accents`, `--lexicon`, `--smalltext` and `--sizefix`. Add `--crop`
when the image is a single word or line. See the [scores and the cost](BENCHMARKS.md#best-accuracy-mode).

`--crop` returns no lines when the picture holds no text, so be ready for an empty `lines` list. If you know that every crop
holds text, add `--no-crop-check` (C and C++: mode `crop_check` set to `0`, Python: `crop_check=False`). It then keeps the
few words that the check would drop, mostly single letters or digits and blurred words. [What the check does](BENCHMARKS.md#pictures-without-text).

| Where | How |
|---|---|
| CLI | `--best` |
| C | `oc_set_mode(handle, "best", "1")` before the first image |
| C++ | `engine.set_mode("best", "1")` |
| Python | `OneOCR("model", best=True)` |
| Browser | `createOCR(files, { modes: { best: "1" } })` |

The mode reads two word lists from `wordlists/` in the package. A `model/` folder made with 1.0.0 works as it is. When
you ship the library in your own app, keep `wordlists/` next to it, or put both `.oolx` files into the model folder.
They have their own licenses, listed in [`wordlists/README.md`](wordlists/README.md).

## 10. Errors

| Message | Meaning |
|---|---|
| `image size WxH outside 50..10000` | The default mode refuses such images, as the DLL does. Use `--sizefix`. |
| No lines for a crop that does hold text | `--crop` took the picture for one without text. Add `--no-crop-check`. |
| `lexicon mode: cannot read ...lexicon.oolx` | `--best` and `--lexicon` need the word lists. Keep the package's `wordlists/` folder next to `bin/` or `lib/`. |
| `cannot read manifest.json` | Run the extractor first and pass the directory that contains `manifest.json`. |
| `... bad_alloc` / `bad allocation` | Out of memory during a page. The handle stays usable. |
| `a model could not be loaded (out of memory?): create a new handle` | Destroy the handle and create a new one. |

If the self-test reports DIFF, open an issue with `selftest/selftest_report.json` and your platform. Do not attach
model files.
