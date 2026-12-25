# OneOCR standalone — browser (WebAssembly)

OCR runs entirely in the browser. For the web demo and the extension, prepare the model locally before
opening the folder picker. On Windows you can run `OneOCR-Setup.exe` in the unpacked Windows desktop download
and select the resulting `model/` directory in the browser. Alternatively use the Python extractor in the
web download or source repository.

```sh
python -m pip install pycryptodome
python oneocr_extract.py "/path/to/oneocr.onemodel" ../model
```

For the demo, run `python serve.py` in the unpacked web package, then open `http://127.0.0.1:8765/`.
Select the `model` directory created above. For the extension, select the same directory on its options page.
Keep the original file and extracted folder outside any hosted assets. The demo server only serves the page,
JavaScript, and WebAssembly files.

## Choose one SDK

The CPU and GPU packages expose the same entry point and TypeScript declarations. Each package README includes
a complete HTML example. Include all files below from your chosen package in a single directory.

| Package | Files |
|---|---|
| Both | `sdk.js`, `oneocr.js`, `worker.js`, `wordlists/` and optional `sdk.d.ts`, `oneocr.d.ts` |
| `oneocr-1.2.0-nomodel-wasm.zip` | `oneocr.mjs`, `oneocr.wasm`, `oneocr_st.mjs`, `oneocr_st.wasm` |
| `oneocr-1.2.0-nomodel-webgpu.zip` | `oneocr_gpu.mjs`, `oneocr_gpu.wasm` |

```js
import { createOCR } from "./sdk.js";
const ocr = await createOCR(folderInput.files);
try {
  const result = await ocr.run(imageInput.files[0]);
  console.log(result.lines.map(line => line.text));
} finally {
  ocr.terminate();
}
```

For the best accuracy pass `{ modes: { best: "1" } }` as the second argument of `createOCR`. The SDK then loads the two
word lists (16.8 MB) from `wordlists/` next to `sdk.js`. The default mode does not need them.

`folderInput` is an `<input type="file" webkitdirectory multiple>` and `imageInput` selects a local image.
To read multiple pages, reuse the instance and terminate it after the last page.
WebGPU explicitly enables the `rec` role. Other pipeline stages can still use the CPU.

## Hosting

Serve the files with these headers on the page and the worker, so the threaded build can use SharedArrayBuffer:

```
Cross-Origin-Opener-Policy: same-origin
Cross-Origin-Embedder-Policy: require-corp
```

Without isolation the CPU SDK automatically switches to its slower single-thread runtime.
The GPU package requires isolation, WebGPU and WebAssembly JSPI, and has no CPU fallback package.
Host the SDK on the page's origin over HTTPS or localhost. Use `application/wasm` for `.wasm`
and `text/javascript` for `.js` and `.mjs`. The experimental GPU runtime was slower in the original benchmarks.

## JavaScript API (`oneocr.js`, types in `oneocr.d.ts`)

The lower-level examples below use the CPU package. The GPU entry point in `sdk.js` selects its engine and modes automatically.

```js
import { OneOCR } from "./oneocr.js";
const ocr = await OneOCR.create({ files: input.files });   // engine "auto": threaded build, or single-thread
const result = await ocr.run(blob);                          // {angle, lines: [{text, box, words}]}
await ocr.setModes({ accents: "1" });                        // improved modes, off by default (*)
ocr.terminate();                                             // frees the worker and all of its memory
```

(*) `best` and `lexicon` also need `lexicon.oolx` and `wordseq.oolx` among the files given to `OneOCR.create`, as
`{ rel: "lexicon.oolx", data: blob }`. `createOCR` in `sdk.js` adds them for you when you ask for the mode.

For a picture that is one word or line, pass `{ modes: { crop: "1", best: "1" } }`. `lines` is empty when the picture holds no
text. Add `crop_check: "0"` when every picture is known to hold some.

- **Cancel:** `run(image, { signal })` with an `AbortController`; aborting rejects with an `AbortError`. A run cannot
  be stopped inside WebAssembly, so the worker is terminated and the next call starts a new one (the model is read
  again from the same files). `cancel()` does the same for whatever is running.
- **Out of memory and crashes:** an engine error that means the WebAssembly instance can no longer be trusted
  (`out of memory`, `bad_alloc`, `Aborted(...)`, `RuntimeError`, `unreachable`, out-of-bounds access) rejects the run
  and starts a new worker. WebAssembly memory can grow but never shrink, so a new worker is the only way to give
  memory back after a very large page. Other errors (an image that cannot be decoded, a size outside 50..10000 px)
  reject only that run.
- **Unload / reload:** `terminate()` and a new `OneOCR.create(...)`. Memory after `terminate()` returns to what the
  page used before (measured in Chrome and Edge: about 57 MB page memory after `terminate()`; Firefox does not
  report page memory).

## Worker messages

```js
const w = new Worker("worker.js", { type: "module" });
w.postMessage({ type: "load", files, threads: 8, modes: {} });   // files: the picked folder's File objects
// -> {type: "loaded", engine: "cpu" | "st", version, ms}
w.postMessage({ type: "run", id: 1, bytes: arrayBuffer });        // PNG / JPEG / BMP / GIF ... bytes
// -> {type: "result", id: 1, result: {angle, lines: [{text, box, words: [{text, box, conf}], ...}]}, ms}
w.postMessage({ type: "modes", id: 2, modes: { accents: "1" } }); // improved modes, off by default
// errors: {type: "error", id, message}
```

To stop a running OCR, terminate the worker (`w.terminate()` frees all of its memory) and start a new one.

## Chrome / Edge extension (Manifest V3)

In the full source tree run `python tools/web/build_extension.py`. This assembles `build/extension/`
using the bundled WebAssembly CPU archive and needs only the Python standard library.
Enable developer mode in Chrome or Edge, click **Load unpacked**, then select that output folder.
Import the model folder once in the options page. It stays in the extension's origin-private file system.
Use the popup or the context menu of an image to run recognition. Tick **Best accuracy** in the popup for the slower, more accurate mode.
