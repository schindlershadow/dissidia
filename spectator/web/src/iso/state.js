// Global state of the viewer's own ISO (never uploaded; read with Blob.slice).
import { isoOpen, ISO } from './isofs.js';
const subs = new Set();
export const isoState = {
  ready: false, busy: false, name: '', error: '',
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
/** Picker: File System Access API where present (Chromium), otherwise an <input type=file> and Blob.slice (Firefox / Safari). */
export async function pickIso() {
  let file;
  if (isoSupported()) { const [hd] = await showOpenFilePicker({ types: [{ description: 'PSP disc image', accept: { 'application/x-iso9660-image': ['.iso'] } }] }); file = await hd.getFile(); }
  else file = await new Promise((res, rej) => { const i = document.createElement('input'); i.type = 'file'; i.accept = '.iso'; i.onchange = () => (i.files[0] ? res(i.files[0]) : rej(new DOMException('cancelled', 'AbortError'))); i.click(); });
  await useIsoFile(file);
}
export { ISO };
