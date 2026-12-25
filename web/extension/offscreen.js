// Offscreen document: owns the engine worker (worker.js + oneocr.mjs / .wasm, packaged in the extension). The model
// folder comes from the origin private file system (OPFS) "model/", written by the options page (or test.js).
// Requests (from the service worker, target "offscreen"):
//   {type: "status", threads?}         load the engine if needed; its load info, modes, pending requests
//   {type: "ocr", b64, modes?, threads?} OCR one encoded image; modes = the improved modes for this request
//                                      ({best, accents, lexicon, smalltext, sizefix, crop, crop_check,
//                                      crop_min_conf, crop_fallback}; omitted
//                                      ones are off = the DLL's
//                                      behaviour), applied before the run and kept until a request asks otherwise
//   {type: "cancel"}                   stop the running request and drop the queued ones (they reply {error:
//                                      "cancelled"}): the worker is terminated, its memory freed; the next request
//                                      starts a new one (model read again from OPFS)
// OCR requests run one at a time, in order (the engine already uses every thread it has).
let worker = null, loading = null, nextId = 1, modes = null;
let gen = 0;          // worker generation: a terminated worker's late messages are ignored
let epoch = 0;        // cancel epoch: queued requests from before a cancel are dropped
let queue = Promise.resolve();
const DOC_STARTED = Date.now();  // (in status: a recreated offscreen document has a new value)
const DEFAULT_MODES = { best: "0", accents: "0", lexicon: "0", smalltext: "0", sizefix: "0", crop: "0", crop_check: "1", crop_min_conf: "0", crop_fallback: "0" };
const LISTS = ["lexicon.oolx", "wordseq.oolx"];  // word lists of the modes best and lexicon, packaged in wordlists/
let lists = false;    // the engine was started with them
const waiting = new Map();

function dropWorker(reason) {
  gen++;
  if (worker) worker.terminate();
  worker = null, loading = null, modes = null;
  const pending = [...waiting.values()];
  waiting.clear();
  for (const r of pending) r({ type: "error", message: reason });
  return pending.length;
}

function call(msg, transfer) {
  return new Promise((resolve) => {
    if (!worker) return resolve({ type: "error", message: "cancelled" });
    const id = nextId++;
    waiting.set(id, resolve);
    worker.postMessage({ ...msg, id }, transfer || []);
  });
}

async function readModel(withLists) {
  const root = await navigator.storage.getDirectory();
  let dir;
  try { dir = await root.getDirectoryHandle("model"); } catch { throw new Error("no model: import the model folder in the options page"); }
  const files = [];
  async function walk(d, prefix) {
    for await (const [name, h] of d.entries()) {
      if (h.kind === "directory") await walk(h, prefix + name + "/");
      else files.push({ rel: prefix + name, data: await h.getFile() });  // a File: worker.js mounts it, no copy
    }
  }
  await walk(dir, "");
  if (!files.some((f) => f.rel === "config.pb")) throw new Error("no model: import the model folder in the options page");
  if (withLists)
    for (const rel of LISTS)
      if (!files.some((f) => f.rel === rel))
        files.push({ rel, data: await (await fetch(chrome.runtime.getURL("wordlists/" + rel))).blob() });
  return files;
}

function ensureEngine(threads, withLists) {
  if (loading && withLists && !lists) dropWorker("restarted with the word lists");  // (requests run one at a time)
  if (loading) return loading;
  lists = !!withLists;
  const g = gen, w = worker = new Worker("worker.js", { type: "module" });
  w.onmessage = (ev) => {
    if (g !== gen) return;
    const r = waiting.get(ev.data.id);
    if (r) { waiting.delete(ev.data.id); r(ev.data); }
    else if (ev.data.type === "loaded" || ev.data.type === "error") { const f = waiting.get(0); if (f) { waiting.delete(0); f(ev.data); } }
  };
  w.onerror = (ev) => { if (g === gen) dropWorker("engine worker failed: " + (ev.message || "error")); };
  const p = (async () => {
    const t0 = performance.now();
    const files = await readModel(withLists);
    const tRead = performance.now();
    if (g !== gen) throw new Error("cancelled");
    const loaded = await new Promise((resolve) => {
      waiting.set(0, resolve);
      w.postMessage({ type: "load", files, threads: threads || Math.min(8, navigator.hardwareConcurrency || 4) });
    });
    if (loaded.type !== "loaded") throw new Error(loaded.message);
    if (g !== gen) throw new Error("cancelled");
    modes = { ...DEFAULT_MODES };
    return { ...loaded, read_ms: tRead - t0, coi: self.crossOriginIsolated };
  })();
  // a failed load leaves nothing behind: the next request starts over (e.g. after the model is imported)
  p.catch(() => { if (g === gen) dropWorker("engine load failed"); });
  loading = p;
  return p;
}

async function ocr(msg) {
  const want = { ...DEFAULT_MODES };
  for (const [k, v] of Object.entries(msg.modes || {})) want[k] = String(v);
  await ensureEngine(msg.threads, want.best !== "0" || want.lexicon !== "0");
  if (!worker || !modes) return { error: "cancelled" };
  const diff = Object.fromEntries(Object.entries(want).filter(([k, v]) => modes[k] !== v));
  if (Object.keys(diff).length) {
    const r = await call({ type: "modes", modes: diff });
    if (r.type !== "modes") return { error: r.message };
    Object.assign(modes, diff);
  }
  const bin = atob(msg.b64), bytes = new Uint8Array(bin.length);
  for (let i = 0; i < bin.length; i++) bytes[i] = bin.charCodeAt(i);
  const r = await call({ type: "run", bytes: bytes.buffer }, [bytes.buffer]);
  return r.type === "result" ? { result: r.result, ms: r.ms, heap_mb: r.heap_mb } : { error: r.message };
}

chrome.runtime.onMessage.addListener((msg, sender, reply) => {
  if (!msg || msg.target !== "offscreen") return false;
  if (msg.type === "cancel") {
    epoch++;
    reply({ cancelled: dropWorker("cancelled"), doc_started: DOC_STARTED });
    return false;
  }
  (async () => {
    try {
      if (msg.type === "status") {
        const info = await ensureEngine(msg.threads);
        return reply({ ...info, doc_started: DOC_STARTED, modes, pending: waiting.size });
      }
      if (msg.type === "ocr") {
        const e = epoch;
        const job = queue.then(() => (e !== epoch ? { error: "cancelled" } : ocr(msg)));
        queue = job.catch(() => {});
        return reply(await job);
      }
      reply({ error: "unknown request " + msg.type });
    } catch (e) {
      reply({ error: String(e && e.message || e) });
    }
  })();
  return true;
});
