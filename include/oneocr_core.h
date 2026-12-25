/* oneocr_core.h: public C API of the OneOCR standalone engine (oneocr_core.dll / liboneocr_core.so / .dylib, and the
 * WebAssembly module). All strings are UTF-8. Implementation: oneocr_core.cpp; release notes and support matrix:
 * README.md and SUPPORT.md.
 *
 * Models are NOT part of this library or of any release package: the caller passes the folder produced from the
 * user's own copy of Microsoft's oneocr.onemodel (default output: "model"). Microsoft's models must not be
 * redistributed.
 *
 * Runtime dependency: the ONNX Runtime shared library (onnxruntime.dll, libonnxruntime.so.1.27.0,
 * libonnxruntime.<ver>.dylib), passed to oc_create or found next to the executable / on the library path. Linux
 * also needs the system ICU (libicuuc), macOS uses libicucore, Windows 10 1903+ icu.dll.
 *
 * Threading: a handle runs one oc_run at a time (it already uses every core: lines in parallel, ONNX Runtime
 * intra-op threads). Use one handle per thread for concurrent pages (each handle loads its own models).
 *
 * Result (oc_run): {"angle": deg, "lines": [{"text", "box": [[x,y] x4], "words": [{"text", "box" | null, "conf"}],
 *   "line_angle", "style", "style_conf" | null, "script", "handwritten_score", "score" | null}], "fallback": n}
 * Boxes are quadrilaterals in image pixels, clockwise from the top-left corner of the text. See SUPPORT.md for measured parity with
 * Microsoft's oneocr.dll and the reference engine on Windows x64, and numerical differences on other platforms. */
#ifndef ONEOCR_CORE_H
#define ONEOCR_CORE_H

#include <stdint.h>

#ifdef _WIN32
#define ONEOCR_API __declspec(dllimport)
#else
#define ONEOCR_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Load the models of `model_dir` and ONNX Runtime (`ort_library`: path, or NULL / "" for the default name).
 * threads: 0 = one per logical CPU. NULL on an error: oc_last_error(). */
ONEOCR_API void* oc_create(const char* model_dir, const char* ort_library, int threads);

/* Lines processed at once and the detector's intra-op threads (0: one per logical CPU). Before the first oc_run. */
ONEOCR_API int oc_set_threads(void* h, int threads, int det_threads);

/* Improved modes, all off by default (default = oneocr.dll behaviour). 0 on success, -1 on an error (oc_error).
 *   "best"           "0" | "1"                       the next four at once: the most accurate reading
 *   "accents"        "0" | "1"                       Latin accent re-read
 *   "lexicon"        "0" | "1"                       doubtful Latin words are decoded with word lists; with "crop":
 *                                                    unsure crops are read again. Needs lexicon.oolx and uses
 *                                                    wordseq.oolx: in the model folder, next to this library, or in
 *                                                    wordlists/ next to it or next to its folder (ONEOCR_LEXICON_FILE /
 *                                                    ONEOCR_SEQUENCE_FILE name them directly)
 *   "smalltext"      "0" | "1"                       a page of small text is detected again at a larger size
 *   "sizefix"        "0" | "1" | "asis" | "scaleN" | "padN"   read images outside the DLL's 50..10000 px limit
 *   "crop"           "0" | "1"                       the image is one word / line crop, read without the detector
 *   "crop_check"     "1" | "0"                       with "crop", and on unless set to "0": no lines when the picture
 *                                                    holds no text. "0": every picture is taken for text, for crops that
 *                                                    are known to hold some (the check drops about 5 right words in 1000,
 *                                                    and 5 in 100 that are a single letter or digit)
 *   "crop_min_conf"  "0" .. "1"                      with "crop": leave out a line whose words are less certain than this
 *                                                    on average; "0.3" suits crops that may hold no text ("0": keep all)
 *   "crop_fallback"  confidence                      EXPERIMENTAL: page pipeline below that line confidence
 *   "webgpu"         "0" | "all" | roles             EXPERIMENTAL, WebAssembly + WebGPU build only
 * The ONEOCR_BEST / ONEOCR_ACCENTS / ONEOCR_LEXICON / ONEOCR_SMALLTEXT / ONEOCR_SIZEFIX / ONEOCR_CROP /
 * ONEOCR_CROP_CHECK / ONEOCR_CROP_MIN_CONF / ONEOCR_CROP_FALLBACK / ONEOCR_WEBGPU environment variables set the same at oc_create. */
ONEOCR_API int oc_set_mode(void* h, const char* name, const char* value);

/* OCR one RGB image (3 bytes per pixel, `stride` bytes per row). Returns the JSON result (free it with oc_free), or
 * NULL on an error (oc_error(h)), e.g. an image outside 50..10000 px in the default mode, as oneocr.dll.
 * Out of memory, or any ONNX Runtime failure while a page runs: NULL, never a page with lines missing; the error
 * says where (e.g. "detector run: ...", "line run: ... bad_alloc", "bad allocation"). The handle stays usable
 * (retry when memory is free).
 * Models are loaded on first use (the detector at the first oc_run, a script's recognizer at its first line): if
 * one cannot be loaded then (out of memory), that handle keeps returning the error; oc_destroy it and oc_create a new
 * one. */
ONEOCR_API char* oc_run(void* h, const uint8_t* rgb, int width, int height, int stride);

ONEOCR_API void oc_free(char* s);
ONEOCR_API const char* oc_error(void* h);
ONEOCR_API const char* oc_last_error(void);
/* Frees the handle with its models and ONNX Runtime sessions (all of its memory; the process keeps only the ONNX
 * Runtime environment, shared by every handle). Not while an oc_run of this handle runs. */
ONEOCR_API void oc_destroy(void* h);

#ifdef __cplusplus
}
#endif

#endif /* ONEOCR_CORE_H */
