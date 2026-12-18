// OneOCR C++ example: OCR a binary PPM (P6, 8-bit RGB) and print the JSON result.
//   Windows (MSVC):  cl /EHsc /std:c++17 /I..\..\include example.cpp ..\..\lib\oneocr_core.lib
//   Linux:           c++ -std=c++17 -I../../include example.cpp -L../../lib -l:oneocr_core.so -Wl,-rpath,'$ORIGIN/../../lib'
//   macOS:           c++ -std=c++17 -I../../include example.cpp ../../lib/oneocr_core.dylib -Wl,-rpath,@executable_path/../../lib
//   ./example MODEL_DIR image.ppm [ORT_LIBRARY]
#include <cstdio>
#include <fstream>
#include <iostream>
#include <vector>

#include "oneocr.hpp"

static bool read_ppm(const char* path, std::vector<std::uint8_t>& px, int& w, int& h) {
    std::ifstream f(path, std::ios::binary);
    std::string magic;
    int maxv = 0;
    if (!(f >> magic >> w >> h >> maxv) || magic != "P6" || maxv != 255 ||
        w <= 0 || w > 10000 || h <= 0 || h > 10000) return false;
    f.get();
    px.resize(static_cast<size_t>(w) * h * 3);
    return static_cast<bool>(f.read(reinterpret_cast<char*>(px.data()), static_cast<std::streamsize>(px.size())));
}

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "usage: " << argv[0] << " MODEL_DIR image.ppm [ORT_LIBRARY]\n";
        return 2;
    }
    std::vector<std::uint8_t> rgb;
    int w = 0, h = 0;
    if (!read_ppm(argv[2], rgb, w, h)) {
        std::cerr << "cannot read " << argv[2] << " (binary PPM, maxval 255)\n";
        return 1;
    }
    try {
        oneocr::Engine ocr(argv[1], argc > 3 ? argv[3] : "");
        std::cout << ocr.run(rgb.data(), w, h) << "\n";
    } catch (const oneocr::Error& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
    return 0;
}
