// MV3 service worker: no Web Workers and no long-lived state here, so OCR runs in an offscreen document (offscreen.js),
// which hosts the engine's module worker (worker.js: WebAssembly with pthreads needs a cross-origin isolated page).
// Messages from extension pages, {target: "sw", type, ...}:
//   "ocr" {b64, modes?}  forwarded to the offscreen document (created when needed); the reply is the engine's JSON
//                        ({result, ms, heap_mb}) or {error}
//   "status"             load the engine if needed; its load info
//   "cancel"             stop the running OCR and drop queued ones (they reply {error: "cancelled"})
//   "unload"             close the offscreen document: the engine and all its memory go; the next request reloads it
//   "ping"               this service worker's start time (a restarted service worker has a new one)
const OFFSCREEN = "offscreen.html";
const STARTED = Date.now();
let creating = null;

async function hasOffscreen() {
  return (await chrome.runtime.getContexts({ contextTypes: ["OFFSCREEN_DOCUMENT"] })).length > 0;
}

async function ensureOffscreen() {
  if (await hasOffscreen()) return;
  if (!creating) {
    creating = chrome.offscreen.createDocument({
      url: OFFSCREEN, reasons: ["WORKERS"], justification: "OCR engine: WebAssembly with worker threads" });
  }
  try { await creating; } finally { creating = null; }
}

chrome.runtime.onMessage.addListener((msg, sender, reply) => {
  if (!msg || msg.target !== "sw") return false;
  if (msg.type === "ping") { reply({ sw_started: STARTED }); return false; }
  (async () => {
    try {
      if (msg.type === "unload" || msg.type === "cancel") {
        if (!(await hasOffscreen())) return reply(msg.type === "unload" ? { unloaded: false } : { cancelled: 0 });
        if (msg.type === "cancel") return reply(await chrome.runtime.sendMessage({ ...msg, target: "offscreen" }));
        await chrome.offscreen.closeDocument();
        return reply({ unloaded: true });
      }
      await ensureOffscreen();
      reply(await chrome.runtime.sendMessage({ ...msg, target: "offscreen" }));
    } catch (e) {
      reply({ error: String(e && e.message || e) });
    }
  })();
  return true;  // reply is async
});

// right-click an image on a page: OCR it, show the text in a new tab (the image is fetched with the page's URL)
chrome.runtime.onInstalled.addListener(() => {
  chrome.contextMenus.create({ id: "oneocr-image", title: "OCR this image (OneOCR)", contexts: ["image"] });
});
chrome.contextMenus.onClicked.addListener(async (info) => {
  if (info.menuItemId !== "oneocr-image" || !info.srcUrl) return;
  chrome.tabs.create({ url: "popup.html?src=" + encodeURIComponent(info.srcUrl) });
});
