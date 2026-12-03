// Global state of the viewer's own ISO (never uploaded; read with Blob.slice).
import { isoOpen, ISO } from './isofs.js';
import { saveHandle, loadHandle, opfsFile, opfsStore, opfsAvailable, forgetSaved } from './persist.js';
const subs = new Set();
export const isoState = {
  ready: false, busy: false, name: '', error: '', saved: null, progress: -1, via: '',   // saved = { name, kind: 'handle' | 'opfs' } when a remembered disc exists but is not loaded
  on(f) { subs.add(f); return () => subs.delete(f); },
  emit() { subs.forEach((f) => f(this)); },
};
export const isoSupported = () => 'showOpenFilePicker' in window;
export async function useIsoFile(file) {
  isoState.busy = true; isoState.error = ''; isoState.emit();
  try { await isoOpen(file); isoState.ready = true; isoState.name = file.name; }
  catch (e) { isoState.ready = false; isoState.error = e.message; throw e; }
  finally { isoState.busy = false; isoState.emit(); }
}
/** Picker: File System Access API where present (Chromium; the handle is remembered), otherwise an <input type=file> and Blob.slice (Firefox / Safari / phones). */
export async function pickIso() {
  let file, handle = null;
  if (isoSupported()) { const [hd] = await showOpenFilePicker({ types: [{ description: 'PSP disc image', accept: { 'application/x-iso9660-image': ['.iso'] } }] }); handle = hd; file = await hd.getFile(); }
  else file = await new Promise((res, rej) => { const i = document.createElement('input'); i.type = 'file'; i.accept = '.iso'; i.onchange = () => (i.files[0] ? res(i.files[0]) : rej(new DOMException('cancelled', 'AbortError'))); i.click(); });
  await useIsoFile(file);
  if (handle) { await saveHandle(handle); isoState.via = 'handle'; isoState.emit(); }
  return { file, remembered: !!handle };
}
/** no handle available: keep a copy in the Origin Private File System (whole ISO, quota-checked) */
export async function keepCopy(file) {
  isoState.progress = 0; isoState.emit();
  try { await opfsStore(file, (p) => { isoState.progress = p; isoState.emit(); }); isoState.via = 'opfs'; }
  finally { isoState.progress = -1; isoState.emit(); }
}
export const canKeepCopy = () => !isoSupported() && opfsAvailable();
/** next visit: load a remembered disc silently when possible, else expose it as isoState.saved for the one-click button */
export async function restoreIso() {
  try {
    const f = await opfsFile();
    if (f) { await useIsoFile(f); isoState.via = 'opfs'; isoState.emit(); return; }
    const hd = await loadHandle(); if (!hd) return;
    const perm = hd.queryPermission ? await hd.queryPermission({ mode: 'read' }) : 'prompt';
    if (perm === 'granted') { await useIsoFile(await hd.getFile()); isoState.via = 'handle'; isoState.emit(); }
    else { isoState.saved = { name: hd.name, kind: 'handle', hd }; isoState.emit(); }
  } catch (e) { console.warn('saved disc not usable', e); }
}
/** the one-click button: needs a user gesture for requestPermission */
export async function useSavedDisc() {
  const sv = isoState.saved; if (!sv || !sv.hd) return;
  if ((await sv.hd.requestPermission({ mode: 'read' })) !== 'granted') return;
  await useIsoFile(await sv.hd.getFile()); isoState.saved = null; isoState.via = 'handle'; isoState.emit();
}
export async function forgetDisc() { await forgetSaved(); isoState.saved = null; isoState.via = ''; isoState.emit(); }
export { ISO };
