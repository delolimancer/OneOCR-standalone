# Embed OneOCR in a desktop app

Choose the SDK for your **app's** operating system and CPU architecture. Extract the complete archive.
It contains a prebuilt library, ONNX Runtime, C and C++ headers, examples and a Python binding.
The native API runs offline without Python. The optional CMake helper builds your app against the supplied binaries.

## 1. Prepare the model once

- **Windows** — Open `OneOCR-Setup.exe` in the extracted package and choose your own `oneocr.onemodel`.
  Setup checks the output, tests a sample and creates `model/` beside the EXE.
- **Linux and macOS** — Use the folder you prepared on Windows or run the portable extractor described in `QUICKSTART.md`.

Have your app ask the user for the folder containing `manifest.json`, `config.pb` and `resources/`.
Keep that directory on the user's machine. Exclude the original and extracted files from application builds,
installers, Git and release uploads. Leave the model files accessible while the engine is running, since some
models load on first use.

## 2. Test the prebuilt SDK

From the package root, with CMake 3.18 or later and a C/C++ toolchain for your target, run

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
cd build
ctest -C Release --output-on-failure
```

For a different model location, add `-DONEOCR_MODEL_DIR="/absolute/path/to/model"` to the first command.
Both examples read the bundled `selftest/images/en_small_line.ppm` and should print JSON containing
`Small single line 42`. The examples use a minimal P6 reader for this fixture. Use your app's image decoder
for external images.

## 3. Link your app

In your project's `CMakeLists.txt`, after creating your executable target `my_app`, use

```cmake
find_package(OneOCR CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE OneOCR::Core)
target_compile_features(my_app PRIVATE cxx_std_17)
oneocr_stage_runtime(my_app)
```

Configure your project with `-DOneOCR_DIR="/absolute/path/to/unpacked-sdk"`. C projects omit the
`target_compile_features` line. The optional `oneocr_stage_runtime` command copies the core, ONNX Runtime and
support libraries into the build output next to the executable. Use it in the directory that defines `my_app`.
It can replace files with the same names there. Your app's installer should explicitly include the runtime
libraries and third-party notices. No model files are copied by the helper.

| Target | Core library | ONNX Runtime filename after staging |
|---|---|---|
| Windows | `bin/oneocr_core.dll`, link `lib/oneocr_core.lib` | `onnxruntime.dll` |
| Linux | `lib/oneocr_core.so` | `libonnxruntime.so` |
| macOS | `lib/oneocr_core.dylib` | `libonnxruntime.dylib` |

Pass the **absolute UTF-8 path** to the staged ONNX Runtime file as `ortPath`. This avoids depending on
the app's working directory or a system runtime. For manual deployment, keep the DLLs from `bin/` together
on Windows. On Linux and macOS, preserve `lib/` with its symbolic links and configure the executable's
runtime search path for the final layout. For libraries beside the executable use `$ORIGIN` on Linux
and `@loader_path` on macOS. On Linux without system ICU, set `ONEOCR_ICU_LIB` to the absolute path of
the packaged `libicuuc.so.72` before the first engine is created.

**Word lists.** The `best` and `lexicon` modes read `lexicon.oolx` and `wordseq.oolx`. The engine looks in the model folder,
next to its own library, in `wordlists/` beside the library, and in `wordlists/` one folder up, as in this package.
`oneocr_stage_runtime` copies them into `wordlists/` beside your executable. The default mode does not use them.
Credit their sources as `wordlists/README.md` asks when you ship them.

## 4. Call the engine

The C++17 wrapper in `sdk/cpp/oneocr.hpp` manages the handle and returns an owned string. Create one engine
when the model folder is selected, then reuse it. Both path arguments below are UTF-8 strings.

```cpp
#include <oneocr.hpp>

oneocr::Engine engine(modelDir, ortPath);
// Repeat for each frame. Catch oneocr::Error in your application's error handler.
std::string json = engine.run(rgb, width, height, strideBytes);
```

Use interleaved 8-bit RGB pixels in row order. A tightly packed row has `width * 3` bytes.
Convert BGR, RGBA or encoded image bytes to this format first. By default each side must be
50–10,000 pixels. To read other sizes, call `engine.set_mode("sizefix", "1")` before recognition.
For the best accuracy, call `engine.set_mode("best", "1")` once after creating the engine. It includes `sizefix`, takes about
28% longer per page, and needs the word lists described above.
For a picture that is one word or line, also set `crop` to `1`. `lines` is then empty when the picture holds no text. Set
`crop_check` to `0` when every picture is known to hold some.
The UTF-8 JSON contains `lines[].text`, line and word boxes and `lines[].words[].conf`.

For C or FFI, use `include/oneocr_core.h`. See `sdk/c/example.c` and `sdk/cpp/example.cpp` for executable examples.

1. `oc_create(modelDir, ortPath, 0)` returns a handle. On failure read `oc_last_error()`.
2. Call `oc_run(handle, rgb, width, height, strideBytes)`. On failure read `oc_error(handle)`.
3. Copy or parse each successful JSON result, then call `oc_free(result)`. Error strings belong to the engine.
4. Allow one call at a time per handle. Use a separate handle per concurrent worker and call `oc_destroy(handle)`
   after its final call returns.

For Python, add `sdk/python/` to the import path and keep the original package layout. The binding locates
its libraries automatically. Supplying RGB bytes directly uses the Python standard library.

```python
from oneocr import OneOCR

with OneOCR(model_dir) as engine:
    page = engine.run(rgb_bytes, width, height)
    print("\n".join(line["text"] for line in page["lines"]))
```

See `SUPPORT.md` for platform test coverage. Windows ARM64 and macOS builds still need testing on real hardware.
