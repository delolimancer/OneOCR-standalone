# Native SDK reference

Start with the [desktop integration guide](../sdk/desktop/INTEGRATE.md) for CMake and deployment.

## Public C API

The [public header](../include/oneocr_core.h) defines the following calls.

```c
void* oc_create(const char* model_dir, const char* ort_library, int threads);   // NULL: oc_last_error()
int   oc_set_threads(void* h, int threads, int det_threads);
int   oc_set_mode(void* h, const char* name, const char* value);               // best / accents / sizefix / crop / crop_check / ...
char* oc_run(void* h, const uint8_t* rgb, int width, int height, int stride);   // JSON, free with oc_free
void  oc_free(char* s);
const char* oc_error(void* h);
const char* oc_last_error(void);
void  oc_destroy(void* h);
```

All paths and result strings use UTF-8. Supply RGB pixels in row order. A tightly packed row has `width * 3` bytes.
Create a handle once and use it for successive images. Configure the thread count before the first `oc_run`.
Run one image at a time per handle. For concurrent pages, use separate handles, each with its own models.

- Check `oc_last_error()` if `oc_create` returns `NULL`. If a call on a valid handle fails, check `oc_error(h)`.
- Copy or parse each JSON result before you release it with `oc_free`. Error strings belong to the library.
- Call `oc_destroy` when the last operation finishes.
- A failed line fails the entire page. After a temporary allocation failure, the handle usually remains usable. If a model failed to load on first use, recreate the handle.
- On Linux the kernel can kill a process under memory pressure. See [memory limits](../SUPPORT.md#out-of-memory).

The result contains `angle`, `lines` and `fallback`. Each line includes text, geometry, style, script and words.
In default mode, `fallback` counts cases the original Python reference would have handled separately. It was zero on the benchmark images.
The CLI wraps the result in `image` and `result` fields, or returns `image` and `error`.

The [C example](../sdk/c/example.c) and [C++ example](../sdk/cpp/example.cpp) use a minimal PPM reader.
The [Python binding](../sdk/python/oneocr.py) uses `ctypes`. It accepts RGB bytes directly and needs Pillow only for `run_file`.

## Self-test

Every desktop package has a `selftest/` directory. Run the checks from the package root.

- `python selftest/selftest.py model` OCRs synthetic pages in the default, accents and best modes. It compares the results with the
  Windows x64 build's and checks the Python binding. The pages cover Latin, Vietnamese, Chinese, Japanese, Korean
  and Cyrillic text, plus rotated, inverted and JPEG pages.
- `python selftest/runtime_check.py` needs no model folder. It checks that the library, ONNX Runtime and the system ICU load.
- `selftest/selftest.ps1` (Windows) needs no Python.

The [release workflow](../.github/workflows/release.yml) runs `runtime_check.py` on hosted runners for every desktop
platform before it publishes a release. The runners have no model.
