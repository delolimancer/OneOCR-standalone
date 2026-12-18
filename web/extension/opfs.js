// The model folder in the origin private file system: model/<relative path>. files: [{rel, file | data}].
export async function writeModel(files, progress) {
  const root = await navigator.storage.getDirectory();
  try { await root.removeEntry("model", { recursive: true }); } catch { /* none yet */ }
  const top = await root.getDirectoryHandle("model", { create: true });
  let bytes = 0;
  for (let i = 0; i < files.length; i++) {
    const parts = files[i].rel.split("/");
    let d = top;
    for (const p of parts.slice(0, -1)) d = await d.getDirectoryHandle(p, { create: true });
    const h = await d.getFileHandle(parts[parts.length - 1], { create: true });
    const w = await h.createWritable();
    const data = files[i].data || files[i].file;
    await w.write(data);
    await w.close();
    bytes += data.size !== undefined ? data.size : data.byteLength;
    if (progress) progress(i + 1);
  }
  return bytes;
}
