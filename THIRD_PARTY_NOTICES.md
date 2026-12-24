# Third-party notices

OneOCR standalone includes or links the following third-party software. The licence texts are in `licenses/`, and the
vendored sources keep their own licence files.

| Component | Version | Licence | Vendored source | In the prebuilt archives under `packages/` and Releases |
|---|---|---|---|---|
| libjpeg-turbo | 3.1.2 | IJG + BSD-3-Clause + zlib | `third_party/libjpeg-turbo/` (sources, `LICENSE.md`, `README.ijg`) | JPEG decoder of `oneocr_cli` and the WebAssembly builds |
| stb_image | 2.34 | MIT or public domain | `third_party/stb_image.h` (licence at the end of the file) | PNG / BMP / GIF / TGA / PNM decoder |
| ONNX Runtime | 1.27.0 (macOS Intel: 1.23.2) | MIT, with its own third-party notices | not included (downloaded or built, see `BUILD.md`) | shipped next to the desktop libraries; statically linked into the WebAssembly builds |
| ICU | 72.1 | Unicode License V3 | not included | statically linked into the WebAssembly builds; Linux packages also ship an ICU fallback |
| Emscripten runtime | 4.0.23 | MIT / University of Illinois NCSA | not included | `oneocr*.mjs` |
| Dawn (emdawnwebgpu) | ONNX Runtime 1.27 dependency | BSD-3-Clause | not included | `oneocr_gpu.*` only (EXPERIMENTAL) |
| Word list `lexicon.oolx` | adapted from wordfreq 3.1.1 | CC BY-SA 4.0 | `wordlists/` | every archive. Sources and changes: `wordlists/README.md` |
| Word sequences `wordseq.oolx` | counted from FineWeb and FineWeb-2 | ODC-BY 1.0 | `wordlists/` | every archive. Contains information from FineWeb and FineWeb-2, which are made available under the ODC Attribution License |
| Visual C++ runtime | 14.52 (x64), 14.44 (ARM64) | Visual Studio redistributable files | not included | Windows builds |

Windows Setup uses Windows CNG. The optional Python extractor uses `pycryptodome`. Microsoft’s `oneocr.onemodel`,
the extracted model files and `oneocr.dll` are outside this project’s MIT licence and are excluded from the downloads.
