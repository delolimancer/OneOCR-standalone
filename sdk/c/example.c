/* Minimal use of the OneOCR C API: OCR a binary PPM (P6, 8-bit RGB) image and print the JSON result.
 *   Linux:   cc example.c -I../../include -L../../lib -l:oneocr_core.so -Wl,-rpath,'$ORIGIN/../../lib' -o example
 *   macOS:   cc example.c -I../../include ../../lib/oneocr_core.dylib -Wl,-rpath,@executable_path/../../lib -o example
 *   Windows: cl example.c /I..\..\include ..\..\lib\oneocr_core.lib   (run it next to bin\oneocr_core.dll)
 *   ./example MODEL_DIR image.ppm [ORT_LIBRARY]
 * Real applications decode PNG / JPEG themselves (or use oneocr_cli, which has a decoder) and pass RGB pixels. */
#include <stdio.h>
#include <stdlib.h>

#include "oneocr_core.h"

static unsigned char* read_ppm(const char* path, int* w, int* h) {
    FILE* f = fopen(path, "rb");
    int maxv = 0;
    unsigned char* px = NULL;
    if (!f) return NULL;
    if (fscanf(f, "P6 %d %d %d", w, h, &maxv) == 3 && maxv == 255 &&
        *w > 0 && *w <= 10000 && *h > 0 && *h <= 10000 && fgetc(f) != EOF) {
        size_t n = (size_t)*w * (size_t)*h * 3;
        px = (unsigned char*)malloc(n);
        if (px && fread(px, 1, n, f) != n) free(px), px = NULL;
    }
    fclose(f);
    return px;
}

int main(int argc, char** argv) {
    int w = 0, h = 0;
    unsigned char* rgb;
    void* ocr;
    char* json;
    int ok;
    if (argc < 3) return fprintf(stderr, "usage: %s MODEL_DIR image.ppm [ORT_LIBRARY]\n", argv[0]), 2;
    rgb = read_ppm(argv[2], &w, &h);
    if (!rgb) return fprintf(stderr, "cannot read %s (binary PPM, maxval 255)\n", argv[2]), 1;
    ocr = oc_create(argv[1], argc > 3 ? argv[3] : NULL, 0);
    if (!ocr) {
        fprintf(stderr, "oc_create: %s\n", oc_last_error());
        free(rgb);
        return 1;
    }
    /* improved modes are opt-in, e.g.: oc_set_mode(ocr, "accents", "1"); */
    json = oc_run(ocr, rgb, w, h, w * 3);
    ok = json != NULL;
    if (!ok) {
        fprintf(stderr, "oc_run: %s\n", oc_error(ocr));
    } else {
        puts(json);
        oc_free(json);
    }
    oc_destroy(ocr);
    free(rgb);
    return ok ? 0 : 1;
}
