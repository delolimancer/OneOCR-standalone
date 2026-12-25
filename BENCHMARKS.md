# Microsoft OneOCR and OneOCR Standalone

[Project overview](README.md) · [Platform coverage](SUPPORT.md) · [Download the SDKs](https://github.com/delolimancer/OneOCR-standalone/releases/tag/v1.2.0)

This report compares the original Windows Snipping Tool implementation (`oneocr.dll`) with the C++ port in v1.0.0. The default mode of v1.2.0 returns the same results. It also covers the [best accuracy mode](#best-accuracy-mode) of v1.2.0. Both implementations used the same [OneOCR model](README.md#quick-start). The DLL comparison ran the `oneocr_core.dll` and ONNX Runtime binaries of the v1.0.0 Windows x64 SDK.

| Question | Evidence |
| --- | --- |
| [How fast is the port?](#windows-x64-performance) | 250 images, 25 datasets, four warm runs per implementation |
| [How closely does it reproduce the DLL?](#output-agreement) | 20,160 images with results from both implementations |
| [How well does it read the labeled text?](#recognition-quality) | Scores against ground truth on the same 23 datasets |
| [How accurate is `--best`?](#best-accuracy-mode) | 25 datasets against the best other engine on the same images |
| [When do the other optional modes help?](#other-optional-modes) | Matched samples for diacritics and 11,299 word and line crops |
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

## Best accuracy mode

`--best` reads doubtful text again. The scores below are those of v1.2.0. It turns on `--accents`, `--lexicon`, `--smalltext` and `--sizefix`. For images that are a single word or line, use `--crop --best`.

**It uses no new model and no training.** Microsoft's model file holds nine recognizers. Where the default one is unsure, `--best` asks the others that know the same letters, tries a few different crops of the line, and lets word lists settle what is left.

### Against the best other engine

Every row compares the same images. "Other engine" is the one with the highest score among all engines that read the whole sample. **Δ is `--best` minus that engine.** Bold marks a 95% interval that excludes zero (400 paired bootstrap samples, no correction for multiple comparisons).

**Pages** · token F1

| Dataset | Images | Default | `--best` | Other engine | Score | Δ [95% interval] |
| --- | ---: | ---: | ---: | --- | ---: | ---: |
| CORD | 40 | 95.41 | **95.86** | docTR (CPU) | 92.36 | +3.50 [+1.76, +5.34] |
| ROBUST | 180 | 92.54 | **94.64** | SumoOCR tiny (CPU) | 92.04 | +2.60 [+1.91, +3.36] |
| FUNSD | 40 | 92.97 | **95.02** | PaddleOCR (GPU) | 92.47 | +2.55 [+1.81, +3.19] |
| XFUND-pt | 25 | 96.44 | **98.32** | SumoOCR tiny (CPU) | 96.55 | +1.78 [+1.00, +2.81] |
| XFUND-it | 25 | 97.07 | **97.63** | SumoOCR tiny (CPU) | 95.97 | +1.65 [+0.24, +3.22] |
| SROIE | 40 | 95.47 | **96.03** | PaddleOCR (GPU) | 94.55 | +1.48 [+0.94, +2.07] |
| XFUND-de | 25 | 97.26 | 97.84 | SumoOCR tiny (CPU) | 96.96 | +0.88 [−1.49, +3.38] |
| XFUND-ja | 25 | 98.32 | **98.77** | PaddleOCR (GPU) | 98.01 | +0.76 [+0.42, +1.11] |
| XFUND-fr | 25 | 91.50 | **95.26** | PaddleOCR (GPU) | 94.60 | +0.65 [+0.07, +1.26] |
| XFUND-es | 25 | 97.91 | **98.90** | PaddleOCR v5 server (GPU) | 98.33 | +0.57 [+0.26, +0.88] |
| XFUND-zh | 25 | 98.60 | 98.66 | PaddleOCR (GPU) | 98.64 | +0.02 [−0.22, +0.34] |
| OmniDocBench | 60 | 96.27 | 97.07 | PaddleOCR (GPU) | 97.29 | −0.22 [−0.68, +0.07] |
| ScreenParse | 39 | 65.64 | 66.03 | SumoOCR tiny (CPU) | 66.55 | −0.52 [−3.55, +2.41] |

**Cropped words and lines** · word accuracy, and 100 − character error rate for IAM and XFUND-ja-lines

| Dataset | Images | Default | `--crop --best` | Other engine | Score | Δ [95% interval] |
| --- | ---: | ---: | ---: | --- | ---: | ---: |
| IC15w | 150 | 64.67 | 88.00 | PP-OCRv6 medium, recognizer only | 86.00 | +2.00 [−2.00, +6.00] |
| IAM | 150 | 71.27 | **92.22** | PaddleOCR v6 small (CPU) | 88.36 | +3.87 [+2.25, +5.75] |
| SVTP | 150 | 73.33 | 93.33 | PP-OCRv6 medium, recognizer only | 90.67 | +2.67 [−2.00, +6.67] |
| XFUND-ja-lines | 300 | 85.89 | **97.88** | Hayai, Japanese only (GPU) | 96.41 | +1.47 [+0.06, +2.83] |
| IC13 | 150 | 86.67 | 97.33 | PP-OCRv6 medium, recognizer only | 97.33 | 0.00 [−2.67, +2.67] |
| SVT | 150 | 85.33 | 95.33 | PP-OCRv6 medium, recognizer only | 92.67 | +2.67 [−1.33, +6.67] |
| IIIT5K | 150 | 89.33 | 94.67 | PP-OCRv6 medium, recognizer only | 95.33 | −0.67 [−4.00, +2.00] |

- `--best` was clearly ahead on 11 of these 20 samples. No engine was clearly ahead of it.
- Three scores are lower than the other engine's: OmniDocBench (0.22 points), ScreenParse (0.52) and IIIT5K (0.67, one word in 150).
- Every crop here holds text, but `--crop` still checks for it. The check left out one right word on each of IC15w, SVTP and IC13. With `--no-crop-check` these score 88.67, 94.00 and 98.00, and the other rows stay the same.
- On OmniDocBench the gap comes from pages of handwritten Chinese notes. The model has one recognizer for Chinese, and it was made for printed text.
- "Recognizer only" means PP-OCRv6 medium without its page detector, the strongest setup we found for cropped words. It read the original crops, as `--crop --best` did. The default mode and the engines with a page detector read resized and padded copies.
- Reading the IAM lines as pages, without `--crop`, gives 91.85.

**Five more page datasets.** The original images of the comparison were no longer available, so these rows use other images of the same datasets and compare `--best` with the default mode only.

| Dataset | Images | Default | `--best` | Change |
| --- | ---: | ---: | ---: | ---: |
| ICDAR2015 | 49 | 74.30 | 81.12 | +6.82 |
| VinText | 50 | 78.73 | 85.97 | +7.24 |
| HierText | 50 | 84.34 | 88.14 | +3.80 |
| TextOCR | 50 | 75.77 | 79.22 | +3.45 |
| CC-OCR | 49 | 84.60 | 86.59 | +1.99 |

The Vietnamese part of `--best` was designed on 44 of these 50 VinText images and on the 7 Vietnamese pages of CC-OCR, so these two scores flatter it.

### How far to trust these numbers

The settings were chosen on other images of the same datasets. The images above were scored after each development round, and twice a fault seen there led to a fix. So this is not a blind test. The table below uses a third set of images, held back from choosing the settings and checked after each round.

| Held-back images | Default | `--crop --best` | With `--no-crop-check` | PP-OCRv6 small | PP-OCRv6 medium |
| --- | ---: | ---: | ---: | ---: | ---: |
| IC15w · 500 words | 70.80 | 87.20 | **88.20** | 79.80 | 83.00 |
| IIIT5K · 500 words | 92.80 | 97.60 | **98.80** | 98.20 | 98.60 |
| IC13 · 266 words | 91.73 | 98.87 | **99.25** | 97.37 | 98.50 |
| IAM · 300 handwritten lines | 65.76 | **91.80** | **91.80** | 85.56 | 82.65 |
| XFUND-ja-lines · 300 lines | 83.59 | **98.85** | **98.85** | 95.99 | 96.13 |

Bold marks the highest score. Both PP-OCRv6 columns ran the recognizer only, which takes every crop for text, as `--no-crop-check` does. With the check on, IIIT5K falls below both of them: the check dropped 6 of its 494 right words, five of them one or two characters long.

### What it costs

Windows 11 x64, Intel Core i5-12400F, warm runs in alternating order. The table was measured with 1.1.0. In 1.2.0 a page with `--best` takes about 1% longer, or about 9% when it is in Vietnamese.

| Input | Default | `--best` |
| --- | ---: | ---: |
| Page, mean of 22 images | 301 ms | 385 ms |
| Page, CPU cycles | 5.19 billion | 6.32 billion |
| Cropped word, with `--crop` | 5.9 ms | 13.6 ms |
| Cropped line, with `--crop` | 28.7 ms | 70.4 ms |
| First image in a new process | 352 ms | 564 ms |
| Working set, pages | 568 MB | 642 MB |

### Pictures without text

Up to 1.1.0 crop mode took every picture for text. Since 1.2.0 it first asks the model's own classifier, rejection model and detector whether there is any, and returns no lines if they say no. The test below used 2,332 pictures without text, cut from photos, wallpapers and document pages. Other parts of the same images helped to choose the settings. These parts did not, and the test was run once.

| Mode | Pictures that still gave text, without the check | With the check |
| --- | ---: | ---: |
| `--crop --best` | 815 | **14** |
| `--crop` | 683 | **11** |

About half of the 14 hold real pen strokes, digits or rows of dots. The rest are patterns that look like letters.

**What the check costs.** It also leaves out some right words. This is every crop of the five word datasets with `--crop --best`, compared with the same run and `--no-crop-check`. A word is left out or kept. Its text never changes.

| Dataset | Images | Accuracy without the check | With the check | Right words left out |
| --- | ---: | ---: | ---: | ---: |
| IC15w | 2,077 | 87.53 | 86.81 | 15 of 1,818 |
| IIIT5K | 3,000 | 98.17 | 97.83 | 10 of 2,945 |
| IC13 | 1,015 | 97.93 | 97.44 | 5 of 994 |
| SVT | 647 | 96.29 | 96.14 | 1 of 623 |
| SVTP | 645 | 92.25 | 92.09 | 1 of 595 |

That is 32 of 6,975 right words, or 0.46%. **Length matters most:** 7 of 137 single letters and digits (5.1%), 6 of 410 words of two characters (1.5%), 9 of 964 of three (0.9%) and 10 of 5,464 longer ones (0.2%). Some of the short ones were perfectly clear, such as the house number `65`. If your crops are single letters or digits, use `--no-crop-check`.

On 336 handwritten IAM lines it left out none, and on 1,284 short form fields 4. The form fields have no hand-made labels: "right" means that the crop gave the same text as the whole page. Part of all these crops also helped to choose the settings.

The time per crop rose by about 0.2 ms with `--crop --best` and 0.5 ms with `--crop`.

Without `--crop`, `--best` reported text on 8 of 1,582 crops that hold none.

## Other optional modes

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
