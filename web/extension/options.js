// Copies the picked model folder into the extension's OPFS "model/" (read by offscreen.js).
import { writeModel } from "./opfs.js";
const log = (s) => { document.getElementById("log").textContent = s; };
document.getElementById("pick").addEventListener("change", async (ev) => {
  const files = [...ev.target.files].map((f) => ({ rel: f.webkitRelativePath.split("/").slice(1).join("/"), file: f }))
    .filter((f) => f.rel);
  if (!files.some((f) => f.rel === "config.pb")) return log("config.pb not found in the picked folder");
  try {
    // an engine already running has the old model: close it, the next OCR loads the new one
    await chrome.runtime.sendMessage({ target: "sw", type: "unload" }).catch(() => {});
    const n = await writeModel(files, (i) => log(`copying ${i}/${files.length}`));
    log(`model imported: ${files.length} files, ${(n / 1048576).toFixed(1)} MB`);
  } catch (e) {
    log("error: " + (e && e.message || e));
  }
});
