// Remembering the viewer's own disc image between visits. Everything stays in this browser (IndexedDB / Origin Private File System); nothing is uploaded.
//  - Chromium: the FileSystemFileHandle goes into IndexedDB; next visit queryPermission(): still granted -> load silently, else one click ("Use your saved disc").
//  - Firefox / Safari / phones (a plain file input gives no handle): optionally copy the whole ISO into the OPFS; later visits read it from there with no picking.
const DB = 'dissidia-spectator', STORE = 'kv', OPFS_NAME = 'disc.iso';
const idb = () => new Promise((res, rej) => { const r = indexedDB.open(DB, 1); r.onupgradeneeded = () => r.result.createObjectStore(STORE); r.onsuccess = () => res(r.result); r.onerror = () => rej(r.error); });
async function kv(mode, fn) { const db = await idb(); try { return await new Promise((res, rej) => { const tx = db.transaction(STORE, mode), st = tx.objectStore(STORE), rq = fn(st); tx.oncomplete = () => res(rq && rq.result); tx.onerror = () => rej(tx.error); tx.onabort = () => rej(tx.error); }); } finally { db.close(); } }
export const saveHandle = (hd) => kv('readwrite', (s) => s.put(hd, 'isoHandle')).catch(() => {});
export const loadHandle = () => kv('readonly', (s) => s.get('isoHandle')).catch(() => null);
export const opfsAvailable = () => !!(navigator.storage && navigator.storage.getDirectory);
async function opfsDir() { return navigator.storage.getDirectory(); }
export async function opfsFile() { if (!opfsAvailable()) return null; try { return await (await (await opfsDir()).getFileHandle(OPFS_NAME)).getFile(); } catch (e) { return null; } }
/** quota check, then a streamed copy (progress callback gets 0..1); throws a readable error when it does not fit */
export async function opfsStore(file, onProgress) {
  if (!opfsAvailable()) throw new Error('This browser cannot keep files for this site.');
  const est = navigator.storage.estimate ? await navigator.storage.estimate() : null;
  if (est && est.quota && est.quota - (est.usage || 0) < file.size * 1.05) throw new Error(`Not enough browser storage: the disc needs ${(file.size / 1048576).toFixed(0)} MB, about ${((est.quota - (est.usage || 0)) / 1048576).toFixed(0)} MB are free.`);
  const dir = await opfsDir(), fh = await dir.getFileHandle(OPFS_NAME, { create: true });
  try {
    const w = await fh.createWritable(); const rd = file.stream().getReader(); let done = 0;
    for (;;) { const { value, done: end } = await rd.read(); if (end) break; await w.write(value); done += value.length; if (onProgress) onProgress(done / file.size); }
    await w.close();
  } catch (e) { await dir.removeEntry(OPFS_NAME).catch(() => {}); throw e; }
}
export async function forgetSaved() {
  await kv('readwrite', (s) => s.delete('isoHandle')).catch(() => {});
  if (opfsAvailable()) await (await opfsDir()).removeEntry(OPFS_NAME).catch(() => {});
}
export async function hasSaved() { return !!(await loadHandle()) || !!(await opfsFile()); }
