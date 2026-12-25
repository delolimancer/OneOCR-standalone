"""oneocr: Python binding of the OneOCR standalone engine (the oneocr_core library through its C API, ctypes; no
numpy, OpenCV or onnxruntime package needed).

    from oneocr import OneOCR
    ocr = OneOCR("model")                        # local folder created by oneocr_extract.py
    result = ocr.run_file("page.png")             # needs Pillow to decode; or ocr.run(rgb_bytes, width, height)
    for line in result["lines"]:
        print(line["text"])

Library lookup: lib= / ort= arguments, else ONEOCR_CORE_LIB / ONEOCR_ORT_LIB, else the package layout
(lib/ or bin/ of the release package this file is in, sdk/python/: oneocr_core.<ext> and the ONNX
Runtime library shipped with it; or ../lib, lib/ or the folder of this file). Linux: when no system ICU loads, the
libicuuc.so.72 shipped in lib/ is used (ONEOCR_ICU_LIB, if set, comes first).
Modes (all off by default = oneocr.dll's behaviour): OneOCR(dir, best=True) for the most accurate reading (accents +
lexicon + smalltext + sizefix), or one by one: OneOCR(dir, accents=True, lexicon=True, smalltext=True, sizefix="1"),
crop=True for word / line crops, or ocr.set_mode("accents", "1"). best and lexicon use the word lists of the package
(wordlists/) or of the model folder. One run at a time per OneOCR object (it already uses every core)."""
import ctypes
import glob
import json
import os
import sys
import threading

__all__ = ["OneOCR", "OneOCRError"]
_HERE = os.path.dirname(os.path.abspath(__file__))


class OneOCRError(RuntimeError):
    pass


def _find(names, env):
    if os.environ.get(env):
        return os.environ[env]
    # a release package (sdk/python/ -> ../../lib, ../../bin), a copy next to the library, ...
    for d in (os.path.join(_HERE, "..", "..", "lib"), os.path.join(_HERE, "..", "..", "bin"),
              os.path.join(_HERE, "..", "lib"), os.path.join(_HERE, "lib"), _HERE):
        for n in names:
            hits = sorted(glob.glob(os.path.join(d, n)))
            if hits:
                return os.path.abspath(hits[-1])
    return None


def _icu_fallback():
    """Linux: a machine without ICU uses the ICU 72.1 shipped in the package's lib/. The engine tries ONEOCR_ICU_LIB
    first, then the system's libicuuc; set it only when no system libicuuc loads (the names the engine tries)."""
    if not sys.platform.startswith("linux") or os.environ.get("ONEOCR_ICU_LIB"):
        return
    for n in ["libicuuc.so"] + ["libicuuc.so.%d" % v for v in range(90, 49, -1)]:
        try:
            ctypes.CDLL(n)
            return
        except OSError:
            pass
    for d in (os.path.join(_HERE, "..", "..", "lib"), os.path.join(_HERE, "..", "lib"), os.path.join(_HERE, "lib"),
              _HERE):
        p = os.path.join(d, "libicuuc.so.72")
        if os.path.exists(p):
            os.environ["ONEOCR_ICU_LIB"] = os.path.abspath(p)
            return


def _core_names():
    if sys.platform == "win32":
        return ["oneocr_core.dll"]
    if sys.platform == "darwin":
        return ["oneocr_core.dylib", "liboneocr_core.dylib"]
    return ["oneocr_core.so", "liboneocr_core.so"]


def _ort_names():
    if sys.platform == "win32":
        return ["onnxruntime.dll"]
    if sys.platform == "darwin":
        return ["libonnxruntime.*.dylib", "libonnxruntime.dylib"]
    return ["libonnxruntime.so.*", "libonnxruntime.so"]


class OneOCR:
    def __init__(self, model_dir, lib=None, ort=None, threads=0, accents=False, sizefix=None, crop=False,
                 crop_fallback=None, best=False, lexicon=False, smalltext=False, crop_min_conf=None, crop_check=True):
        path = lib or _find(_core_names(), "ONEOCR_CORE_LIB")
        if not path:
            raise OneOCRError("oneocr_core library not found (lib=, ONEOCR_CORE_LIB)")
        ort = ort or _find(_ort_names(), "ONEOCR_ORT_LIB") or ""
        _icu_fallback()
        L = self._lib = ctypes.CDLL(path)
        L.oc_create.restype, L.oc_create.argtypes = ctypes.c_void_p, [ctypes.c_char_p, ctypes.c_char_p, ctypes.c_int]
        L.oc_run.restype = ctypes.c_void_p
        L.oc_run.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_int, ctypes.c_int, ctypes.c_int]
        L.oc_free.argtypes = [ctypes.c_void_p]
        L.oc_error.restype, L.oc_error.argtypes = ctypes.c_char_p, [ctypes.c_void_p]
        L.oc_last_error.restype = ctypes.c_char_p
        L.oc_set_mode.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_char_p]
        L.oc_destroy.argtypes = [ctypes.c_void_p]
        self._h = L.oc_create(os.fsencode(os.path.abspath(model_dir)) if os.name != "nt"
                              else os.path.abspath(model_dir).encode("utf-8"), ort.encode("utf-8"), int(threads))
        if not self._h:
            raise OneOCRError((L.oc_last_error() or b"").decode("utf-8", "replace"))
        self._lock = threading.Lock()
        for name, v in (("best", "1" if best else None), ("accents", "1" if accents else None),
                        ("lexicon", "1" if lexicon else None), ("smalltext", "1" if smalltext else None),
                        ("sizefix", sizefix), ("crop", "1" if crop else None), ("crop_fallback", crop_fallback),
                        ("crop_min_conf", crop_min_conf), ("crop_check", None if crop_check else "0")):
            if v is not None:
                self.set_mode(name, v)

    def set_mode(self, name, value):
        if self._lib.oc_set_mode(self._h, str(name).encode(), str(value).encode()) != 0:
            raise OneOCRError(self._err())

    def _err(self):
        return (self._lib.oc_error(self._h) or b"").decode("utf-8", "replace")

    def run(self, rgb, width, height, stride=None):
        """OCR raw RGB pixels (bytes-like, 3 bytes per pixel). Returns the result dict (see oneocr_core.h)."""
        buf = bytes(rgb) if not isinstance(rgb, bytes) else rgb
        stride = stride or width * 3
        if len(buf) < stride * (height - 1) + width * 3:
            raise ValueError("buffer smaller than width x height x 3")
        with self._lock:
            p = self._lib.oc_run(self._h, buf, int(width), int(height), int(stride))
            if not p:
                raise OneOCRError(self._err())
            try:
                return json.loads(ctypes.string_at(p).decode("utf-8"))
            finally:
                self._lib.oc_free(p)

    def run_array(self, a):
        """OCR a numpy array (H x W x 3 uint8, RGB)."""
        import numpy as np
        a = np.ascontiguousarray(a, np.uint8)
        if a.ndim != 3 or a.shape[2] != 3:
            raise ValueError("expected an H x W x 3 RGB array")
        return self.run(a.tobytes(), a.shape[1], a.shape[0])

    def run_file(self, path):
        """Decode an image file with Pillow (RGB) and OCR it."""
        from PIL import Image
        with Image.open(path) as im:
            im = im.convert("RGB")
            return self.run(im.tobytes(), im.width, im.height)

    def close(self):
        if getattr(self, "_h", None):
            self._lib.oc_destroy(self._h)
            self._h = None

    def __enter__(self):
        return self

    def __exit__(self, *a):
        self.close()

    def __del__(self):
        try:
            self.close()
        except Exception:
            pass


if __name__ == "__main__":
    if len(sys.argv) < 3:
        sys.exit("usage: python oneocr.py MODEL_DIR IMAGE [IMAGE ...]")
    with OneOCR(sys.argv[1]) as o:
        for f in sys.argv[2:]:
            r = o.run_file(f)
            print(f)
            for l in r["lines"]:
                print("  " + l["text"])
