// The game's own sounds, decoded in the browser from the viewer's ISO (never uploaded, never stored: decoded PCM lives in memory for the session).
//  * sound effects and voice lines: cue = 100 x bank id + slot -> SSCF bank (PS-ADPCM, sharedsnd.js knows where every bank lives) -> mono PCM
//  * battle music: bgm_entry.bin (member of general_archive/main/main.bin) maps a track id to DATA/BGM/<file>, a loose ATRAC3plus .AT3 on the disc (carta5, ISC)
// Voice lines streamed as .at3 (RIFF ATRAC3) are not requested through banks and are not covered.
import { ISO, isoGet } from '../iso/isofs.js';
export { AUDIO_DISC_FILES } from './disc_files.js';
import SharedSnd from './vendor/sharedsnd.js';

// The ONLY places audio reads the disc: a PACKAGE.BIN file by path and a loose ISO file by path. spectator-6 replaces these two with the ISO-or-extracted-data API
// (setAudioSource) so browsers without file handles never need a whole-ISO copy; the default reads the loaded ISO.
let source = { pkg: (path) => isoGet(path), loose: (path) => readLooseIso(path), available: () => !!(ISO.index && ISO.file) };
export function setAudioSource(s) { source = { ...source, ...s }; cueCache.clear(); bgmCache.clear(); }
const cueCache = new Map();      // cue -> Promise<{rate, pcm: Float32Array, loop, volume} | null>
const MAX_CUES = 400;
const missing = new Set();

export const isoAudioAvailable = () => source.available();
export function resetIsoAudio() { cueCache.clear(); missing.clear(); bgmTable = null; looseDirs.clear(); }

/** Decoded clip of one cue, or null when the cue is in no bank / an empty slot / the disc cannot give it. */
export function loadCue(cue) {
  if (!isoAudioAvailable() || missing.has(cue)) return Promise.resolve(null);
  const hit = cueCache.get(cue); if (hit) return hit;
  const p = SharedSnd.decodeCue(cue, (p) => source.pkg(p), { pick: 'random' }).then((d) => {
    const pcm = d.pcm[0]; if (!pcm || !pcm.length || !d.rate) { missing.add(cue); return null; }
    return { rate: d.rate, pcm, loop: d.loop || null, volume: d.volume == null ? 100 : d.volume, bank: d.location.name, group: d.location.group, slot: d.location.slot };
  }).catch(() => { missing.add(cue); return null; });
  cueCache.set(cue, p);
  if (cueCache.size > MAX_CUES) cueCache.delete(cueCache.keys().next().value);
  return p;
}
export function cueGroup(cue) { const l = SharedSnd.cueLocation(cue); return l ? l.group : null; }

/* ------------------------------------------------------------ loose files (ISO 9660), for DATA/BGM */
const looseDirs = new Map();
async function rd(off, len) { return new Uint8Array(await ISO.file.slice(off, off + len).arrayBuffer()); }
async function dirOf(rec) {
  const dv = new DataView(rec.buffer, rec.byteOffset), lba = dv.getUint32(2, true), size = dv.getUint32(10, true);
  const d = await rd(lba * 2048, size), out = []; let i = 0;
  while (i < d.length) {
    const l = d[i]; if (!l) { i = (Math.floor(i / 2048) + 1) * 2048; continue; }
    const r = d.slice(i, i + l); out.push({ name: String.fromCharCode(...r.slice(33, 33 + r[32])).split(';')[0].toUpperCase(), rec: r }); i += l;
  }
  return out;
}
export async function readLooseIso(path) {
  const parts = path.split('/').filter(Boolean), file = parts.pop();
  let dir = looseDirs.get('/');
  if (!dir) { const pvd = await rd(16 * 2048, 2048); dir = await dirOf(pvd.slice(156, 190)); looseDirs.set('/', dir); }
  let key = '';
  for (const part of parts) {
    key += '/' + part.toUpperCase(); let next = looseDirs.get(key);
    if (!next) { const e = dir.find((x) => x.name === part.toUpperCase()); if (!e) throw new Error(path + ' not found'); next = await dirOf(e.rec); looseDirs.set(key, next); }
    dir = next;
  }
  const e = dir.find((x) => x.name === file.toUpperCase()); if (!e) throw new Error(path + ' not found');
  const dv = new DataView(e.rec.buffer, e.rec.byteOffset);
  return rd(dv.getUint32(2, true) * 2048, dv.getUint32(10, true));
}

/* ------------------------------------------------------------ music */
let bgmTable = null;
/** bgm_entry.bin ("BENT", count u32 at +8, 44-byte entries: +0 s16 id, +0x1C char[16] file) -> Map(id -> file name) */
export async function bgmFiles() {
  if (bgmTable) return bgmTable;
  const main = await source.pkg('general_archive/main/main.bin');
  const m = SharedSnd.members(main).find((x) => x.name === 'bgm_entry.bin'); if (!m) throw new Error('bgm_entry.bin not found');
  const d = main.subarray(m.offset, m.offset + m.size), dv = new DataView(d.buffer, d.byteOffset, d.byteLength);
  if (String.fromCharCode(...d.slice(0, 4)) !== 'BENT') throw new Error('bgm_entry.bin: unexpected format');
  const n = dv.getUint32(8, true), t = new Map();
  for (let i = 0; i < n; i++) {
    const o = 0x10 + 44 * i; if (o + 44 > d.length) break;
    let f = ''; for (let k = 0; k < 16 && d[o + 0x1C + k]; k++) f += String.fromCharCode(d[o + 0x1C + k]);
    if (f) t.set(dv.getInt16(o, true), f);
  }
  bgmTable = t; return t;
}
let atracMod = null, worker = null, wid = 0; const pending = new Map();
/** ATRAC3plus bytes -> planar Float32 channels: in a Worker in the browser (2 s of decoding per 2 min of music must not stall the viewer), in place under node */
async function decodeAt3(bytes) {
  if (typeof Worker === 'undefined') { const { decodeWavePcm } = await atrac(); return decodeWavePcm(bytes); }
  if (!worker) {
    worker = new Worker(new URL('./bgmworker.js', import.meta.url), { type: 'module' });
    worker.onmessage = (e) => { const p = pending.get(e.data.id); if (!p) return; pending.delete(e.data.id); if (e.data.error) p.rej(new Error(e.data.error)); else p.res(e.data.channels); };
  }
  return new Promise((res, rej) => { const id = ++wid; pending.set(id, { res, rej }); const copy = bytes.slice().buffer; worker.postMessage({ id, bytes: copy }, [copy]); });
}
async function atrac() { return atracMod || (atracMod = import('./vendor/carta5/codec/index.js')); }
const bgmCache = new Map();
/** Decoded music track {rate, channels: Float32Array[], seconds} for a bgm_entry id (lazy-loads the ATRAC3plus decoder), or null. */
export function loadBgm(id) {
  if (!isoAudioAvailable()) return Promise.resolve(null);
  if (bgmCache.has(id)) return bgmCache.get(id);
  const p = (async () => {
    const f = (await bgmFiles()).get(id); if (!f) return null;
    const bytes = await source.loose('PSP_GAME/USRDIR/DATA/BGM/' + f);
    const ch = await decodeAt3(bytes);
    return { rate: 44100, channels: ch, seconds: ch[0].length / 44100, file: f, loop: loopOf(bytes) };
  })().catch((e) => { console.warn('bgm', id, e.message); return null; }).then((r) => { if (!r) bgmCache.delete(id); return r; });   // (a failure is not remembered: the disc may be loaded later)
  bgmCache.set(id, p); if (bgmCache.size > 3) bgmCache.delete(bgmCache.keys().next().value);
  return p;
}
/** RIFF `smpl` chunk loop points (samples) when the file has them, else null (the game loops the whole track). */
function loopOf(u8) {
  const dv = new DataView(u8.buffer, u8.byteOffset, u8.byteLength); let o = 12;
  while (o + 8 <= u8.length) {
    const tag = String.fromCharCode(u8[o], u8[o + 1], u8[o + 2], u8[o + 3]), sz = dv.getUint32(o + 4, true);
    if (tag === 'smpl' && dv.getUint32(o + 8 + 28, true) > 0) return { start: dv.getUint32(o + 8 + 36 + 8, true), end: dv.getUint32(o + 8 + 36 + 12, true) };
    o += 8 + sz + (sz & 1);
  }
  return null;
}
