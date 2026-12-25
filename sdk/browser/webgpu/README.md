# OneOCR for the browser · WebGPU (experimental)

Requires WebGPU, WebAssembly JSPI and a cross-origin isolated page. Try a current Chromium browser with hardware acceleration. Use the CPU package if this build is unavailable or slower on your device. All recognition runs in a browser worker. The model is supplied locally by the user.

## Try it

1. Run `OneOCR-Setup.exe` from the Windows release with your own `oneocr.onemodel`. Use the resulting `model/` folder. Alternatively, run the following commands in this unpacked directory with Python 3.

   ```sh
   python -m pip install pycryptodome
   python oneocr_extract.py "/path/to/oneocr.onemodel" ../model
   ```

2. Run `python serve.py` and open <http://127.0.0.1:8765/>. This optional demo server binds to loopback and serves only the SDK and demo assets.
3. Select the folder containing `manifest.json`, `config.pb` and `resources/`, choose an image, then press **Read image**. Select a different image to reuse the model.

Keep the original model and extracted files outside any public directory, repository or app bundle.

## Embed in an app

Copy these files together to a static directory such as `/oneocr/` in your app. Keep the filenames unchanged.

- `sdk.js`, `oneocr.js`, `worker.js`
- `wordlists/`, used only by the best accuracy mode
- `oneocr_gpu.mjs`, `oneocr_gpu.wasm`
- Optionally `sdk.d.ts` and `oneocr.d.ts` for TypeScript

Serve the directory on the same origin as the page over HTTPS or localhost. Use `application/wasm` for `.wasm` and `text/javascript` for `.js` and `.mjs`. These headers are required on the page and worker responses.

```http
Cross-Origin-Opener-Policy: same-origin
Cross-Origin-Embedder-Policy: require-corp
```

```html
<input id="model" type="file" webkitdirectory multiple>
<input id="image" type="file" accept="image/*">
<pre id="text"></pre>
<script type="module">
  import { createOCR } from "./oneocr/sdk.js";
  const model = document.querySelector("#model");
  const image = document.querySelector("#image");
  const text = document.querySelector("#text");
  let ocr;
  model.onchange = () => {
    ocr?.terminate();
    ocr = undefined;
  };
  image.onchange = async () => {
    if (!image.files.length) return;
    model.disabled = image.disabled = true;
    try {
      ocr ??= await createOCR(model.files);
      const { lines } = await ocr.run(image.files[0]);
      text.textContent = lines.map(line => line.text).join("\n");
    } catch (e) {
      text.textContent = e.message;
    } finally {
      model.disabled = image.disabled = false;
    }
  };
</script>
```

**Best accuracy.** Pass `{ modes: { best: "1" } }` as the second argument of `createOCR`. The SDK then loads the two word lists (16.8 MB) from `wordlists/` and rereads doubtful text, which takes longer. The demo has a checkbox for it. The word lists have [their own licenses](https://github.com/delolimancer/OneOCR-standalone/blob/main/wordlists/README.md).

Call `ocr.terminate()` on app teardown. For app-managed local files, pass an array of `{ rel, data }` instead of the folder's `FileList`. Use paths relative to the model folder (e.g. `manifest.json`, `config.pb`, `resources/<filename>`) and a `Blob` or `ArrayBuffer` per file. The image can also be an encoded image buffer. Each line includes text, corner coordinates and words with confidence scores.

`createOCR(files)` selects the GPU runtime and requests WebGPU for recognition (`webgpu: "rec"`) before the first run. Other stages and unsupported kernels may still run on CPU. To request different roles, pass `{ modes: { webgpu: "det,rec" } }` as the second argument. Supported values are `all` or a comma-separated list of `det`, `cls`, `rec`, `rej`, `conf`, `lay`. This package has no separate CPU runtime.
