// oneocr.hpp: header-only C++17 wrapper of the OneOCR C API (include/oneocr_core.h). RAII handle, exceptions instead
// of NULL returns; the result is the engine's JSON text (parse it with the JSON library of your choice).
//
//   oneocr::Engine ocr("MODEL_DIR");                 // the folder made from your own oneocr.onemodel (not shipped)
//   ocr.set_mode("accents", "1");                    // improved modes are opt-in (default = oneocr.dll's results)
//   std::string json = ocr.run(rgb, width, height);  // 3 bytes per pixel, RGB
//
// One run at a time per Engine (it already uses every core); use one Engine per thread for concurrent pages.
// Out of memory: run() throws oneocr::Error ("... bad allocation") and the engine stays usable. If a model could not be
// loaded on its first use (out of memory then), that Engine keeps failing: destroy it and make a new one.
#ifndef ONEOCR_HPP
#define ONEOCR_HPP

#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>

#include "oneocr_core.h"

namespace oneocr {

class Error : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class Engine {
public:
    // ort_library: the ONNX Runtime library ("" = the default name / ONEOCR_ORT_LIB); threads: 0 = every logical CPU
    explicit Engine(const std::string& model_dir, const std::string& ort_library = "", int threads = 0)
        : h_(oc_create(model_dir.c_str(), ort_library.empty() ? nullptr : ort_library.c_str(), threads)) {
        if (!h_) throw Error(std::string("oc_create: ") + safe(oc_last_error()));
    }
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;
    Engine(Engine&& o) noexcept : h_(std::exchange(o.h_, nullptr)) {}
    Engine& operator=(Engine&& o) noexcept {
        if (this != &o) {
            reset();
            h_ = std::exchange(o.h_, nullptr);
        }
        return *this;
    }
    ~Engine() { reset(); }

    // "best" "0"|"1" (= accents, lexicon, smalltext and sizefix); "accents", "lexicon", "smalltext" "0"|"1";
    // "sizefix" "0"|"1"|"asis"|"scaleN"|"padN"; "crop" "0"|"1"; "crop_check" "1"|"0" (on in crop mode by default); "crop_min_conf" "0".."1";
    // "crop_fallback" (EXPERIMENTAL)
    void set_mode(const std::string& name, const std::string& value) {
        if (oc_set_mode(handle(), name.c_str(), value.c_str()) != 0) throw Error("oc_set_mode: " + last());
    }
    // lines processed at once and the detector's threads (0: every logical CPU); before the first run
    void set_threads(int threads, int det_threads = 0) {
        if (oc_set_threads(handle(), threads, det_threads) != 0) throw Error("oc_set_threads: " + last());
    }
    // OCR RGB pixels (stride 0: width * 3). Returns the JSON result (see oneocr_core.h).
    std::string run(const std::uint8_t* rgb, int width, int height, int stride = 0) {
        char* r = oc_run(handle(), rgb, width, height, stride > 0 ? stride : width * 3);
        if (!r) throw Error("oc_run: " + last());
        std::string s(r);
        oc_free(r);
        return s;
    }
    void* native_handle() const noexcept { return h_; }

private:
    void* h_ = nullptr;
    static const char* safe(const char* s) { return s ? s : ""; }
    void* handle() const {
        if (!h_) throw Error("oneocr::Engine: moved from");
        return h_;
    }
    std::string last() const { return safe(oc_error(h_)); }
    void reset() noexcept {
        if (h_) oc_destroy(h_);
        h_ = nullptr;
    }
};

}  // namespace oneocr

#endif  // ONEOCR_HPP
