# Microsoft OneOCR and OneOCR Standalone

[Project overview](README.md) · [Platform coverage](SUPPORT.md) · [Download the SDKs](https://github.com/delolimancer/OneOCR-standalone/releases/tag/v1.0.0)

This report compares the original Windows Snipping Tool implementation (`oneocr.dll`) with the C++ port in v1.0.0. Both used the same [OneOCR model](README.md#quick-start). The Windows x64 SDK ships the same `oneocr_core.dll` and ONNX Runtime binaries used in the release benchmark.

| Question | Evidence |
| --- | --- |
| [How fast is the port?](#windows-x64-performance) | 250 images, 25 datasets, four warm runs per implementation |
| [How closely does it reproduce the DLL?](#output-agreement) | 20,160 images with results from both implementations |
| [How well does it read the labeled text?](#recognition-quality) | Scores against ground truth on the same 23 datasets |
| [When do the optional modes help?](#optional-modes) | Matched samples for diacritics and 11,299 word and line crops |
| [Which browser build should I use?](#browser-performance) | Two rounds on 55 images in Chrome |

## Windows x64 performance

**The port handled 19.9% more images per second.** It finished the same batch in 16.6% less time. The timing includes recognition and reading the results. It excludes file loading and image decoding.

| Metric | Microsoft DLL | Port | Change |
| --- | ---: | ---: | ---: |
| Images per second | 3.98 | 4.77 | 19.9% higher |
| Seconds per 250 images | 62.83 | 52.39 | 16.6% lower |
| Median latency (ms) | 163.2 | 138.1 | 15.4% lower |
| 95th percentile latency (ms) | 631.7 | 522.9 | 17.2% lower |
| CPU cycles per batch (billions) | 1,339.1 | 1,151.6 | 14.0% lower |
| Peak private memory (MiB) | 1,550 | 1,337 | 13.7% lower |
| Peak working set (MiB) | 1,020 | 876 | 14.1% lower |

### Test setup

- Windows 11 x64, Intel Core i5-12400F (6 cores, 12 threads), 32 GB RAM. CPU inference, default settings. Measured December 14, 2026.
- The test selected 10 images per dataset in the supported size range, sorted by the SHA-1 of each image ID. Both implementations received the same decoded pixels. The timer excluded image decoding and input conversion. It included reading results through the DLL getters or parsing the C API’s JSON.
- Each implementation started in a fresh process per round. The execution order reversed each round. Pass one warmed the models. Pass two supplied the timings. The table reports mean batch time, throughput calculated from that mean, the average of the four per-run latency percentiles, and the maximum memory recorded across the runs. CPU cycles include all threads.

| Warm pass | DLL time (s) | Port time (s) | DLL cycles (billions) | Port cycles (billions) |
| --- | ---: | ---: | ---: | ---: |
| 1 | 62.764 | 52.069 | 1,340.6 | 1,139.7 |
| 2 | 62.891 | 52.189 | 1,339.5 | 1,147.7 |
| 3 | 62.683 | 52.826 | 1,336.8 | 1,164.1 |
| 4 | 63.001 | 52.465 | 1,339.3 | 1,154.8 |

<details>
<summary>Mean latency on each of the 25 dataset samples</summary>

Each row covers 10 distinct images measured four times. The port had lower mean latency on all 25 samples. A sample of ten images cannot establish the speed of an entire dataset.

| Dataset | DLL (ms/image) | Port (ms/image) | Time saved |
| --- | ---: | ---: | ---: |
| CC-OCR | 136.5 | 119.3 | 12.6% |
| CORD | 122.5 | 115.1 | 6.0% |
| FUNSD | 219.2 | 188.6 | 14.0% |
| HierText | 182.5 | 157.7 | 13.6% |
| IAM | 68.8 | 41.1 | 40.2% |
| IC13 | 20.6 | 15.2 | 26.3% |
| IC15w | 14.0 | 10.7 | 23.5% |
| ICDAR2015 | 101.7 | 96.8 | 4.8% |
| IIIT5K | 13.5 | 10.3 | 23.8% |
| OmniDocBench | 1,558.4 | 1,335.4 | 14.3% |
| ROBUST | 281.6 | 225.1 | 20.1% |
| SROIE | 198.3 | 154.7 | 22.0% |
| SVT | 18.0 | 12.3 | 31.6% |
| SVTP | 13.8 | 10.7 | 22.5% |
| ScreenParse | 225.6 | 190.8 | 15.5% |
| TextOCR | 129.8 | 115.8 | 10.8% |
| VinText | 134.3 | 107.4 | 20.0% |
| XFUND-de | 322.1 | 247.5 | 23.1% |
| XFUND-es | 380.1 | 291.6 | 23.3% |
| XFUND-fr | 372.6 | 292.5 | 21.5% |
| XFUND-it | 457.7 | 360.3 | 21.3% |
| XFUND-ja | 451.7 | 428.8 | 5.1% |
| XFUND-ja-lines | 47.3 | 36.7 | 22.4% |
| XFUND-pt | 438.5 | 338.9 | 22.7% |
| XFUND-zh | 374.5 | 335.3 | 10.5% |

</details>

### Time to the first result

A separate test launched a fresh process to read one FUNSD page, including image decoding and process exit. After one untimed launch to warm the file cache, the median of six timed launches was **0.353 s** for `oneocr_cli.exe` and **0.947 s** for the Microsoft DLL called from Python. The latter includes Python startup. These figures compare the two launch paths. They do not isolate library initialization.

## Output agreement

The full comparison uses the saved Windows x64 default-mode results for all **20,160 images across 23 datasets**. A full match requires the same page angle, ordered lines and words, text, boxes, style labels and confidence values. Numeric fields are compared at float32 precision.

| Outcome | Images |
| --- | ---: |
| All compared fields matched | 19,568 |
| Line text matched but another field differed | 40 |
| Line text or ordering differed | 523 |
| Both rejected the input because of its dimensions | 29 |
| **Total** | **20,160** |

The regression suite counts a shared rejection as agreement, giving **19,597 / 20,160 (97.21%)**. Among the 20,131 images both processed, 19,608 had the same ordered line text. Agreement measures how closely the port reproduces OneOCR. Recognition accuracy requires labeled text.

OmniDocBench accounted for 283 of the 563 differences, and HierText for 143. The two implementations returned identical line text on every accepted word crop in this test.

## Recognition quality

The table compares results against the datasets’ labels. The **Matches** column counts identical outputs among processed images. Shared rejections appear separately. The last two columns are percentages, rounded to three decimals.

- **Token F1** measures the balance between precision and recall on pages. Scoring ignores case, punctuation and reading order, keeps diacritics and excludes marked ignore regions.
- **Word accuracy** compares lowercase letters and digits on isolated word crops. Both implementations received the same crops resized to 64 pixels high with a 16-pixel border.
- **CER** is the character error rate on line images, ignoring whitespace. Lower is better.

| Dataset | Inputs | Matches | Both rejected | Metric | DLL | Port |
| --- | ---: | ---: | ---: | --- | ---: | ---: |
| ICDAR2015 | 500 | 500 | 0 | Token F1 | 72.450 | 72.450 |
| HierText | 2,000 | 1,857 | 0 | Token F1 | 78.933 | 78.933 |
| TextOCR | 2,000 | 1,952 | 0 | Token F1 | 74.967 | 74.964 |
| CC-OCR | 1,500 | 1,480 | 0 | Token F1 | 86.701 | 86.701 |
| VinText | 500 | 499 | 0 | Token F1 | 77.838 | 77.838 |
| ScreenParse | 1,000 | 979 | 0 | Token F1 | 71.512 | 71.513 |
| OmniDocBench | 1,500 | 1,214 | 3 | Token F1 | 93.960 | 94.162 |
| FUNSD | 50 | 47 | 0 | Token F1 | 92.658 | 92.658 |
| SROIE | 361 | 359 | 0 | Token F1 | 94.663 | 94.664 |
| CORD | 100 | 98 | 0 | Token F1 | 95.001 | 95.001 |
| XFUND-zh | 50 | 41 | 0 | Token F1 | 98.903 | 98.903 |
| XFUND-ja | 50 | 42 | 0 | Token F1 | 97.699 | 97.699 |
| XFUND-de | 50 | 48 | 0 | Token F1 | 97.854 | 97.854 |
| XFUND-fr | 50 | 47 | 0 | Token F1 | 92.831 | 92.831 |
| XFUND-es | 50 | 47 | 0 | Token F1 | 97.734 | 97.734 |
| XFUND-it | 50 | 44 | 0 | Token F1 | 96.514 | 96.514 |
| XFUND-pt | 50 | 43 | 0 | Token F1 | 96.871 | 96.871 |
| IAM | 2,915 | 2,914 | 0 | CER | 32.326 | 32.326 |
| IIIT5K | 3,000 | 2,999 | 0 | Word accuracy | 91.667 | 91.667 |
| IC13 | 1,015 | 1,015 | 0 | Word accuracy | 89.557 | 89.557 |
| IC15w | 2,077 | 2,059 | 18 | Word accuracy | 68.464 | 68.464 |
| SVT | 647 | 647 | 0 | Word accuracy | 85.162 | 85.162 |
| SVTP | 645 | 637 | 8 | Word accuracy | 71.008 | 71.008 |

On OmniDocBench, the port found more reference text. Recall rose from 92.622 to 93.160 and precision fell from 95.337 to 95.186. The resulting F1 gain was 0.202 points. On TextOCR, F1 fell by 0.003 points.

The ground-truth scores above use the original DLL benchmark’s scoring rules. The release tests reproduced the scored native outputs across RC2, RC6 and RC7. The final RC7 signatures were also checked directly against the saved DLL results. The separate 21,520-image regression set adds ROBUST and XFUND-ja-lines and uses the project's Python implementation as the reference. See [the support matrix](SUPPORT.md#accuracy) for cross-platform comparisons.

## Optional modes

These comparisons use the extended benchmark's scorer. Its tokenization and crop scoring can yield slightly different baselines from the original DLL benchmark. Compare columns within each table. All modes use the original model weights.

### Diacritics

`--accents` rechecks Latin text for missing marks. The same page IDs were scored in both modes, up to 120 images per dataset. On the 120 Vietnamese VinText samples, token F1 rose from 77.602 to 78.362. On TextOCR it fell slightly.

<details>
<summary>Token F1 on all 18 page datasets</summary>

| Dataset | Images | Default | Accents | Change (points) |
| --- | ---: | ---: | ---: | ---: |
| CC-OCR | 120 | 89.212 | 89.291 | +0.079 |
| CORD | 100 | 95.001 | 95.001 | +0.000 |
| FUNSD | 50 | 92.658 | 92.658 | +0.000 |
| HierText | 120 | 82.959 | 83.031 | +0.072 |
| ICDAR2015 | 120 | 74.345 | 74.345 | +0.000 |
| OmniDocBench | 120 | 95.740 | 95.739 | -0.001 |
| ROBUST | 120 | 91.956 | 92.333 | +0.377 |
| SROIE | 120 | 94.895 | 94.895 | +0.000 |
| ScreenParse | 120 | 73.176 | 73.411 | +0.235 |
| TextOCR | 120 | 74.506 | 74.480 | -0.026 |
| VinText | 120 | 77.602 | 78.362 | +0.760 |
| XFUND-de | 50 | 97.854 | 98.182 | +0.328 |
| XFUND-es | 50 | 97.750 | 98.299 | +0.548 |
| XFUND-fr | 50 | 92.831 | 93.807 | +0.976 |
| XFUND-it | 50 | 96.524 | 96.573 | +0.049 |
| XFUND-ja | 50 | 98.096 | 98.096 | +0.000 |
| XFUND-pt | 50 | 96.941 | 97.386 | +0.445 |
| XFUND-zh | 50 | 98.903 | 98.903 | +0.000 |

</details>

### Words and lines

When the input is already a single word or line, `--crop` skips page detection. The experimental retry used `--crop --crop-fallback 0.5`. All three columns use the same image IDs. Default mode used normalized, padded word crops. Both crop modes received the original word and line images.

| Dataset | Images | Metric | Default | Crop | Crop with fallback |
| --- | ---: | --- | ---: | ---: | ---: |
| IAM | 2,915 | CER | 32.307 | 27.562 | 25.762 |
| IC13 | 1,015 | Word accuracy | 89.557 | 94.089 | 94.286 |
| IC15w | 2,077 | Word accuracy | 68.416 | 71.497 | 75.638 |
| IIIT5K | 3,000 | Word accuracy | 91.733 | 92.767 | 94.033 |
| SVT | 647 | Word accuracy | 85.162 | 89.490 | 90.108 |
| SVTP | 645 | Word accuracy | 71.008 | 73.798 | 77.364 |
| XFUND-ja-lines | 1,000 | CER | 15.298 | 4.300 | 4.300 |

The extended tests used RC6 for default and crop scores and RC7 for the accents sample. RC7 reproduced the RC6 outputs on all 21,520 default inputs and all 11,299 crops in each crop mode.

## Browser performance

For browsers, **start with WebAssembly on CPU**. In a separate 55-image test in headless Chrome with eight threads on the same PC and a GeForce RTX 3070, GPU recognition took roughly 1.9 times as long as CPU recognition. These measurements come from the earlier M4 browser builds on December 13, 2026. The images and timing method differ from the Windows DLL comparison.

| Browser backend | Warm images/s, round 1 | Warm images/s, round 2 |
| --- | ---: | ---: |
| WASM CPU | 2.01 | 2.14 |
| WebGPU recognition only | 1.09 | 1.10 |
| WebGPU all stages | 0.40 | 0.39 |

The first pass was excluded. The GPU package sends only the recognition stage to WebGPU by default. The CPU package also supports a single-thread fallback.

There are no comparable native performance measurements for Linux, macOS or Windows ARM64. Linux testing used QEMU for functional checks. See [platform coverage](SUPPORT.md#platforms) for details.
