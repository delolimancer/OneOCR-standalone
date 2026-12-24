// OCR one image (picked here, or ?src=URL from the context menu) through the service worker / offscreen engine.
const st = (s) => { document.getElementById("st").textContent = s; };
function b64(buf) {
  const u = new Uint8Array(buf);
  let s = "";
  for (let i = 0; i < u.length; i += 0x8000) s += String.fromCharCode.apply(null, u.subarray(i, i + 0x8000));
  return btoa(s);
}
const best = document.getElementById("best");  // the checkbox keeps its state for the next images
best.checked = localStorage.getItem("best") === "1";
best.addEventListener("change", () => localStorage.setItem("best", best.checked ? "1" : "0"));
async function ocr(buf) {
  st("reading…");
  const r = await chrome.runtime.sendMessage({ target: "sw", type: "ocr", b64: b64(buf), modes: best.checked ? { best: "1" } : {} });
  if (r.error) return st("error: " + r.error);
  st(`${r.result.lines.length} lines, ${r.ms.toFixed(0)} ms`);
  document.getElementById("out").textContent = r.result.lines.map((l) => l.text).join("\n");
}
document.getElementById("img").addEventListener("change", async (ev) => {
  if (ev.target.files[0]) ocr(await ev.target.files[0].arrayBuffer());
});
// context menu: the image's site must be allowed first (optional host permission, asked on a click here)
const src = new URLSearchParams(location.search).get("src");
async function fromSrc() {
  try {
    ocr(await (await fetch(src)).arrayBuffer());
  } catch (e) {
    const origin = new URL(src).origin + "/*";
    st("cannot fetch the image (" + e + ").");
    const b = document.createElement("button");
    b.textContent = "Allow reading images from " + new URL(src).host;
    b.onclick = async () => { if (await chrome.permissions.request({ origins: [origin] })) { b.remove(); fromSrc(); } };
    document.body.insertBefore(b, document.getElementById("out"));
  }
}
if (src) fromSrc();
