# OneOCR standalone 1.2.0 — support matrix

For the direct comparison with the original Microsoft OneOCR DLL, see [benchmarks by dataset](BENCHMARKS.md). This page covers the port's platform support and regression tests. See [build notes](BUILD.md#release-packages) for packaging details.

**What 1.2.0 changes.** `crop` returns no lines when the picture holds no text, and `best` and `lexicon` choose diacritics in
context. The default mode still returns the results of 1.0.0, so the default-mode figures on this page, measured with 1.0.0,
hold for this release. The `crop` figures were measured without the new check (`crop_check` set to `0`). The checks run
again for 1.2.0 are in [Checked for 1.2.0](#checked-for-120).

The 1.0.0 runtime came from release candidate 7 (RC7):

- RC7 is RC6 plus one fix: `oc_destroy` now frees the handle's models and ONNX Runtime sessions. RC6 kept about
  25 MB per destroyed handle.
- RC7's OCR output was compared with RC6's image by image, and was the same on every image compared (see below).

The public packages require a local model prepared by the user. See `QUICKSTART.md`.
Windows packages include the Visual C++ runtime DLLs. Linux packages include ICU 72.1 as a fallback.
The Windows setup utility is a separate addition. Its x64 build was
tested with a local model, including extraction, OCR and comparison with the Python output.
The ARM64 utility was cross-built and has not been run on hardware.

**Accepted deviations.** Both releases accept the deviations listed on this page, with their measured sizes:
- the Windows x64 parity gap with `oneocr.dll` (563 images, inherited from the reference engine);
- the numerical drift of WebAssembly and Linux ARM64;
- the small-sample VinText and CC-OCR Arabic deltas of the WebAssembly modes;
- the `crop_fallback` differences.

Platforms keep the status they reached in testing. Nothing that has not run is labelled as verified.

## Status labels

| Label | Meaning |
|---|---|
| PRODUCTION READY | Regression verified on real hardware, performance within tolerance, out-of-memory and lifecycle checked, clean package test passed |
| REGRESSION VERIFIED | Accuracy compared with the reference on the benchmark datasets (scope given below). Windows x64: no loss on any dataset or language. Other platforms: numerical drift only (every dataset that moves is listed; over whole datasets none by 0.1 or more) |
| RUNTIME VERIFIED | The release binaries ran (real machine or emulator): load, create, run, destroy, every mode, errors |
| BUILD VERIFIED | Built and statically checked (format, CPU, exports, dependencies, minimum OS, signature); never run here |
| UNVERIFIED | Not run here (no machine). Only BUILD VERIFIED, the package self-test and a CI template |
| EXPERIMENTAL | Works, with a measured drawback or not enough checks; off by default |
| BLOCKED | Cannot go further for a reason outside the project |

## Platforms

The status labels were reached with 1.0.0.

| Platform | Package | Status | What ran |
|---|---|---|---|
| Windows x64 | `win-x64.zip` | REGRESSION VERIFIED | 21,520 images of 25 datasets in every mode, real hardware; clean package test |
| Windows ARM64 | `win-arm64.zip` | BUILD VERIFIED, runtime UNVERIFIED | static checks only (no ARM64 Windows machine); the package's `selftest/` kit is ready to run |
| Linux x64 | `linux-x64.tar.gz` | RUNTIME VERIFIED (QEMU) | Debian 13 in QEMU (TCG emulation): package self-test, C / C++ examples, Python binding, lifecycle, out of memory, 200-image sample in every mode |
| Linux ARM64 | `linux-arm64.tar.gz` | RUNTIME VERIFIED (QEMU) | Debian 13 aarch64 in QEMU (TCG emulation): package self-test, C / C++ examples, Python binding, lifecycle, out of memory, 353-image sample in every mode |
| macOS x64 (Intel) | `macos-x64.tar.gz` | BUILD VERIFIED, runtime UNVERIFIED | static checks only (no Mac) |
| macOS arm64 (Apple Silicon) | `macos-arm64.tar.gz` | BUILD VERIFIED, runtime UNVERIFIED | static checks only (no Mac) |
| Browser, WebAssembly CPU | `wasm.zip`, extension from source | REGRESSION VERIFIED (Node: default mode on every image, other modes on samples), RUNTIME VERIFIED (Chrome, Edge, Firefox) | every benchmark image in Node; 55-image set and API checks in three browsers; MV3 extension lifecycle |
| Browser, WebGPU | `webgpu.zip` (`oneocr_gpu.*`) | EXPERIMENTAL | Chrome / Edge with JSPI + WebGPU; slower than the CPU build on every machine measured. The WebGPU SDK requests GPU recognition explicitly |
| Safari | — | UNVERIFIED | no Apple machine |

## Checked for 1.2.0

| Platform | Default mode | `--best` | `--crop --best`, 24 pictures (12 without text) | Package |
|---|---|---|---|---|
| Windows x64 | Same as 1.0.0 on 1,350 images from 25 datasets | Accuracy benchmark, self-test | Accuracy benchmark | Self-test, Setup with a real model, C and C++ examples, Python binding |
| Linux x64 (QEMU) | 3 images equal to Windows x64 | 3 images equal to Windows x64 | 14 of the 24 (6 without text) and 8 other crops, all equal | Checksums, C and C++ examples, Python binding. The full self-test takes hours in this emulator and was not run again |
| Linux ARM64 (QEMU) | Self-test equal to Windows x64 | Self-test equal to Windows x64 | 24 of 24 equal | Self-test, C and C++ examples, Python binding |
| WebAssembly, threaded | 537 of 539 equal lines on 16 pages | 539 of 540 equal lines on 16 pages | 24 of 24 equal | Demo page in Chrome and Edge, extension in Edge |
| WebAssembly, single thread | 537 of 539 equal lines | 539 of 540 equal lines | 24 of 24 equal | Demo page in Edge without isolation headers |
| WebGPU | 535 of 539 equal lines | 535 of 540 equal lines | 24 of 24 equal | Demo page in Chrome |
| Windows ARM64, macOS | Not run | Not run | Not run | Static checks, and a start without a model on GitHub's runners |

- "Same" means the same text, boxes and confidences as 1.0.0. "Equal lines" compares the text of each line with Windows x64.
- Accuracy and cost of `--best` were measured on Windows x64 only. See [benchmarks](BENCHMARKS.md#best-accuracy-mode).
- The Windows ARM64 and macOS binaries passed the static checks (format, CPU, exported functions, dependencies, minimum
  OS). On GitHub's Windows ARM64, Intel Mac and Apple silicon Mac runners, the library, ONNX Runtime and ICU load and the
  program starts. The runners have no model, so **no image has been read on these systems**.
- The [release workflow](https://github.com/delolimancer/OneOCR-standalone/blob/main/.github/workflows/release.yml) repeats these start checks on all six desktop systems before it publishes a release.

## Accuracy

- **Windows x64, default mode.** On 20,160 inputs compared with `oneocr.dll`, the port produced 19,568 identical results and 563 different results. Both implementations rejected the remaining 29 inputs. Counting shared rejections gives 19,597 agreements. These differences from the DLL were already present in the Python reference.
  - In a separate comparison with that reference, the port matched all 21,520 outcomes, including 146 shared rejections. All 175 accuracy metrics by dataset and language were equal.
  - Against `oneocr.dll`, at the level of metrics, 19 values are lower and 22 higher; all 41 are exactly the
    reference engine's.
  - The largest are on OmniDocBench: precision −0.151 (Chinese −0.235), recall +0.538, F1 +0.202. The engine reads
    more text than the DLL on some large pages.
  - Every other value lower than the DLL's is lower by less than 0.03.
- **Windows x64, improved modes:** `accents` 21,520 / 21,520, `sizefix` 21,520 / 21,520 and `crop` 11,299 / 11,299
  images identical to the reference engine.
- **`crop_fallback` (EXPERIMENTAL):** 10,719 / 11,299 crops identical to the reference engine. The fallback shrinks
  the crop with a cubic filter; the reference uses OpenCV with Intel IPP (closed source), this engine a float model
  of it that differs by one grey level on 0.1 % of the pixel values (exact ties). On handwriting (IAM) that changes
  the text of 17.5 % of the lines, and the reference is slightly more accurate: IAM CER 25.76 vs 25.67, SVTP word
  accuracy 77.36 vs 77.67, IC15w 75.64 vs 75.69; IIIT5K, IC13, SVT and XFUND-ja-lines are equal. The reference
  engine itself changes 16 / 600 texts when IPP is off, so this mode depends on the platform and stays off by
  default.
- **Other platforms:** the same code built by another compiler with another libm and ONNX Runtime build. Small
  numerical differences (box coordinates and confidences in the last digits, rarely a word) are expected and accepted
  as long as accuracy does not drop; they are measured per platform below.
  - WebAssembly (Node, every benchmark image): see "WebAssembly accuracy" below.
  - Linux x64 / ARM64 (QEMU): the package self-test (10 pages × 2 modes, 7 scripts) matches the Windows x64 results.
    Linux ARM64 also ran a sample of every dataset (353 images: default, `accents`, `sizefix`, `crop`,
    `crop_fallback`). The text differs on 7 images, all word spacing or one or two characters, in both directions.
    On the 3-page samples, XFUND-fr moves −0.034 and XFUND-it −0.040 (token F1), OmniDocBench +0.004. A 3-page
    sample says nothing about the whole dataset, so Linux stays RUNTIME VERIFIED.
  - Linux x64 ran a smaller sample: 200 images, one page per dataset except OmniDocBench, `default`, `accents`,
    `sizefix`, `crop` and `crop_fallback`. No text, line or box differs from Windows x64; 19 images differ only in
    the last digits of a confidence. Every metric is equal.
- **RC7 vs RC6 (Windows x64):** identical bit for bit on every image compared: default 21,520 / 21,520, `crop`
  11,299 / 11,299, `crop_fallback` 11,299 / 11,299, `accents` and `sizefix` 2,420 / 2,420 each (120 images per
  dataset). So every accuracy figure above holds for this release (1.0.0 = RC7).

### WebAssembly accuracy

The WebAssembly build (4 threads, Node) against the native Windows x64 engine on all 21,520 images of the default
mode: 2,001 identical bit for bit; the others differ mostly in the last digits of confidences (ONNX Runtime's
WebAssembly kernels round differently from its x64 kernels). The text differs on 855 images (4.0 %) and the line
count on 249. Main metric per dataset (token F1, word accuracy for word crops, CER for lines; lower CER is better):

| Dataset | Native | WebAssembly | Change |
|---|---|---|---|
| CC-OCR | 86.9863 | 86.9761 | −0.0102 |
| CORD | 95.0008 | 95.0008 | 0 |
| FUNSD | 92.6583 | 92.6355 | −0.0227 |
| HierText | 78.9523 | 78.9545 | +0.0022 |
| IAM (CER) | 32.3073 | 32.3795 | +0.0721 (worse) |
| IC13 | 89.5567 | 89.5567 | 0 |
| IC15w | 68.4160 | 68.3678 | −0.0481 |
| ICDAR2015 | 72.4497 | 72.4497 | 0 |
| IIIT5K | 91.7333 | 91.7000 | −0.0333 |
| OmniDocBench | 94.1677 | 94.1694 | +0.0017 |
| ROBUST | 91.9303 | 91.9329 | +0.0026 |
| SROIE | 94.6638 | 94.6597 | −0.0041 |
| SVT | 85.1623 | 85.1623 | 0 |
| SVTP | 71.0078 | 71.0078 | 0 |
| ScreenParse | 71.5156 | 71.5188 | +0.0032 |
| TextOCR | 75.0097 | 75.0195 | +0.0099 |
| VinText | 77.8285 | 77.7945 | −0.0340 |
| XFUND-de | 97.8541 | 97.8588 | +0.0047 |
| XFUND-es | 97.7502 | 97.7436 | −0.0066 |
| XFUND-fr | 92.8306 | 92.8087 | −0.0219 |
| XFUND-it | 96.5238 | 96.5212 | −0.0026 |
| XFUND-ja | 98.0956 | 98.0990 | +0.0034 |
| XFUND-ja-lines (CER) | 15.2976 | 15.2976 | 0 |
| XFUND-pt | 96.9409 | 96.9501 | +0.0092 |
| XFUND-zh | 98.9029 | 98.9116 | +0.0087 |

- 10 datasets lower, 9 higher, 6 equal; over whole datasets no change reaches 0.1. Per language (token F1), lower: CC-OCR Arabic
  −0.028, Spanish −0.015, Japanese −0.024, Portuguese −0.063, Russian −0.024, Vietnamese −0.017; OmniDocBench
  traditional Chinese −0.030; ROBUST German −0.006. Higher: CC-OCR Italian +0.005, Korean +0.039; OmniDocBench
  Chinese +0.003; ROBUST French +0.012.
- `crop`: equal on 6 of 7 datasets (IAM CER +0.001). `crop_fallback`: IAM better (CER −0.003), IC15w word accuracy
  −0.048, IIIT5K −0.033, the other four equal.
- The single-thread build, `accents` and `sizefix` were run on 120 images per dataset (2,420 each). The pattern
  is the same, 5 to 7 datasets lower and 9 to 10 higher. On these samples two groups move by more than 0.1:
  VinText −0.11 to −0.13 and CC-OCR Arabic −0.22. The threaded default build on the same images moves exactly as
  much, but over the whole dataset only by −0.034 and −0.028. The cause is four VinText images (one line rejected
  just past the threshold, three one-character changes) and two Arabic images (diacritics).
- These figures were measured with the RC6 WebAssembly build. The RC7 build of this release gives bit for bit the same
  results: 1,000 / 1,000 default images (40 per dataset) and 2,420 / 2,420 `accents` images.
- The browsers give bit for bit the results of Node with the same build and thread count (Chrome, Edge, Firefox, 55
  images); the thread count changes which datasets move.

## Performance (Windows x64, real hardware)

This section covers the default mode. The cost of `--best` is in the [benchmarks](BENCHMARKS.md#what-it-costs).

Measured with RC7 on an Intel Core i5-12400F running Windows 11 (2026-12-14). See the [timings by dataset](BENCHMARKS.md#windows-x64-performance). The sample covers 250 images, 10 per dataset. Each implementation started in a fresh process for each of four rounds. Execution order reversed each round. The first pass warmed the models and the second supplied the timing results.

| Engine | Throughput | Median / p95 per image | CPU cycles | Peak private / working set (MiB) |
|---|---|---|---|---|
| this engine, RC7 (C API) | 4.77 img/s | 138 / 523 ms | 1152 G | 1337 / 876 |
| this engine, RC2 (C API) | 4.75 img/s | 139 / 528 ms | 1154 G | 1327 / 880 |
| reference Python engine | 4.72 img/s | 140 / 525 ms | 1158 G | 1341 / 967 |
| `oneocr.dll` | 3.98 img/s | 163 / 632 ms | 1339 G | 1550 / 1020 |

- The port took 16.6% less time and used 14.0% fewer CPU cycles than the DLL on this sample.
- On this timing sample, all 250 results matched the Python reference and 237 matched the DLL.
- RC7 is not slower than RC2: 0.996 times the time and 0.998 times the cycles. Peak private memory overlaps across
  rounds: median 1318 against 1310 MB, with a round-to-round range of 45 MB.

Median time from process launch to exit for one FUNSD page, over six launches per command, was 0.353 s for `oneocr_cli.exe`, 0.691 s for the Python reference and 0.947 s for the DLL called from Python. These timings include image decoding and, for the Python commands, interpreter startup.

Footprint of 1.2.0 (win-x64, uncompressed): `oneocr_core.dll` 1.2 MB and `oneocr_cli.exe` 1.6 MB, plus ONNX Runtime 1.27.0
(15.4 MB). The word lists add 16.8 MB and are needed only by `best` and `lexicon`.

Timings in QEMU come from emulation, so they are not performance figures. There are no performance figures for Linux,
macOS or ARM64.

## Out of memory

- **Windows (x64, ARM64) and WebAssembly:** an allocation that fails inside a run makes `oc_run` return NULL with an
  error that says where (`detector run: ... bad allocation`, `line run: ... bad_alloc`). A line that fails fails the
  whole page: never a result with lines missing. The same handle then gives the normal result again. Checked on
  Windows x64 with a process memory limit (Job Object), on Linux x64 / ARM64 (QEMU) with an address-space limit
  (`RLIMIT_AS`) and on WebAssembly with a capped heap: no crash and no partial page in any case.
- **Linux:** the same code path (checked as above). With the default kernel settings (overcommit) allocations rarely
  fail: under memory pressure the kernel's OOM killer ends a process instead, which no library can turn into an
  error. To get errors instead, limit the process's address space (`ulimit -v`, `RLIMIT_AS`) or disable overcommit
  (`vm.overcommit_memory=2`); a cgroup memory limit (`memory.max`, containers) also uses the OOM killer. A service
  that must survive memory pressure should run the engine in a worker process it can restart.
- **macOS:** UNVERIFIED (no Mac). macOS compresses and swaps memory rather than failing allocations.
- **Models load on first use.** If one cannot be loaded then, the handle keeps failing (`a model could not be loaded
  (out of memory?): create a new handle`): destroy it and create a new one. Checked on Windows x64, Linux x64 and Linux
  ARM64: the new handle gives the normal result.
- **Browser:** WebAssembly memory grows up to 4 GB and never shrinks. `oneocr.js` starts a new worker after an
  out-of-memory error; `terminate()` frees everything.

## Known limitations

- Images outside 50..10000 px are refused in the default mode, as `oneocr.dll` does (`sizefix` reads them).
- One `oc_run` at a time per handle; a handle already uses every core. Handles can be created and destroyed any
  number of times: memory after `oc_destroy` stays flat (Windows x64: 33-38 MB private after each of 8 cycles; Linux
  x64: 45 MB and Linux ARM64: 43-44 MB RSS after `malloc_trim`), also with 4 threads creating, running and destroying handles at once.
- Windows ARM64 and macOS have started without a model but never read an image: run the package's `selftest/` on such a
  machine before relying on them.
- macOS packages are not notarized (arm64: ad-hoc signed). The shipped ONNX Runtime needs macOS 14.0 (arm64) /
  13.4 (Intel).
- WebGPU is EXPERIMENTAL and slower than the CPU build; Safari is untested.
- `--crop` leaves out a few right words along with the pictures that hold no text, mostly single letters or digits and blurred
  words. It still reports something on about 1 in 170 pictures without text. See
  [what the check does](BENCHMARKS.md#pictures-without-text).
