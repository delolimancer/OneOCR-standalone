// Browser entry point. Only the model files named by the local manifest reach the worker.
import { OneOCR } from "./oneocr.js";

async function modelFiles(input) {
  const files = new Map();
  for (const item of Array.from(input || [])) {
    const rel = item.rel ?? item.webkitRelativePath?.split("/").slice(1).join("/");
    const data = item.rel === undefined ? item : item.data;
    if (!rel || /[\\\0]/.test(rel) || rel.split("/").some(p => !p || p === "." || p === "..")) {
      throw new Error("Select the extracted model folder or supply files with relative paths.");
    }
    if (files.has(rel)) throw new Error("Duplicate model path: " + rel);
    if (!(data instanceof Blob || data instanceof ArrayBuffer)) {
      throw new TypeError("Model data must be a Blob or ArrayBuffer: " + rel);
    }
    files.set(rel, data);
  }
  function take(rel, size) {
    const data = files.get(rel);
    if (!data) throw new Error("Missing " + rel + ". Choose the folder created by OneOCR Setup or the extractor.");
    if (size !== undefined && (data.size ?? data.byteLength) !== size) {
      throw new Error("Unexpected size for " + rel + ". Extract your model again.");
    }
    return { rel, data };
  }
  const manifest = take("manifest.json");
  const source = manifest.data;
  const parsed = JSON.parse(source instanceof Blob ? await source.text() : new TextDecoder().decode(source));
  if (parsed.schema !== "oneocr.extract.v1" || !Array.isArray(parsed.resources) || !parsed.resources.length) {
    throw new Error("Expected a OneOCR model manifest. Select the extracted model folder.");
  }
  return [manifest, take("config.pb"), ...parsed.resources.map(r => take("resources/" + r.file, r.size))];
}

export async function createOCR(input, { threads = Math.min(navigator.hardwareConcurrency || 4, 4), modes = {} } = {}) {
  if (!Number.isInteger(threads) || threads < 1 || threads > 16) {
    throw new RangeError("Choose a thread count between 1 and 16.");
  }
  const shared = globalThis.crossOriginIsolated && typeof SharedArrayBuffer === "function";
  if (!shared) throw new Error("WebGPU needs cross-origin isolation. Use serve.py or configure COOP and COEP.");
  if (!globalThis.isSecureContext || !navigator.gpu) {
    throw new Error("WebGPU is unavailable. Try Chrome or Edge over HTTPS or localhost, or use the WASM package.");
  }
  if (typeof WebAssembly.Suspending !== "function" || typeof WebAssembly.promising !== "function") {
    throw new Error("This runtime lacks WebAssembly JSPI. Use the WASM package instead.");
  }
  // The GPU binary alone does not activate the WebGPU provider. Select model
  // roles in the load message, before the first run creates the ORT sessions.
  const roles = modes.webgpu ?? "rec";
  if (roles !== "all" && !roles.split(",").every(role => ["det", "cls", "rec", "rej", "conf", "lay"].includes(role))) {
    throw new Error("Use 'all' or a comma-separated list of det,cls,rec,rej,conf,lay.");
  }
  const files = await modelFiles(input);
  return OneOCR.create({ files, engine: "gpu", threads, modes: { ...modes, webgpu: roles } });
}
