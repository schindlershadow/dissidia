// Character face icons (refs #179), from the viewer's own disc: the battle HUD portrait
// (menu/jp/battle/chara_image/p_<code>_<1p|2p|3p>.gim), kept in memory only (never stored or uploaded). Fallbacks: the
// story square face (chara2), then the face-in-name strip cropped. Without a disc the badges keep initials.
import { CHARS } from './protocol.js';
import { charInitial } from './protocol.js';
import { ISO, isoHas, isoGet } from './iso/isofs.js';
import { isoState } from './iso/state.js';
import { faceURL, addedFaceURL, artImg } from './art.js';

const PATHS = (code, costume) => {
  const cs = ['1p', '1p', '2p', '3p'][costume] || '1p', out = [];
  for (const L of ['jp', 'en']) out.push(`menu/${L}/battle/chara_image/p_${code}_${cs}.gim`);
  if (cs !== '1p') for (const L of ['jp', 'en']) out.push(`menu/${L}/battle/chara_image/p_${code}_1p.gim`);
  for (const L of ['jp', 'en']) out.push(`menu/${L}/story_mode/chara2/p_${code}_1p.gim`);
  return out;
};
export const iconPaths = (code) => [...new Set([1, 2, 3].flatMap((c) => PATHS(code, c)).concat(['jp', 'en'].map((L) => `menu/${L}/common/chara_face_in_name/p_${code}_face_in_name.gim`)))];
const STRIP = (code) => ['jp', 'en'].map((L) => `menu/${L}/common/chara_face_in_name/p_${code}_face_in_name.gim`);

const disc = new Map(), bound = new Set(); let discGen = 0;
const mk = (w, h) => { const c = document.createElement('canvas'); c.width = w; c.height = h; return c; };

/** a decoded picture cropped to its visible pixels (the HUD pictures are 128x128 with a lot of empty border); the bounds come from the pixel array itself: reading a canvas back for each of the ~100 pictures held the page for a second */
function trim(im) {
  const d = im.rgba, W = im.w, H = im.h; let x0 = W, y0 = H, x1 = -1, y1 = -1;
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) if (d[(y * W + x) * 4 + 3] > 24) { if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
  if (x1 < x0) { x0 = y0 = 0; x1 = W - 1; y1 = H - 1; }
  const o = mk(x1 - x0 + 1, y1 - y0 + 1); o.getContext('2d').putImageData(new ImageData(new Uint8ClampedArray(d), W, H), -x0, -y0); return o;
}
async function loadDisc(charId, costume) {
  const code = CHARS[charId] && CHARS[charId][1]; if (!code) return null;
  const { decodeGIM } = await import('./iso/gmo.js');   // lazy: gmo.js pulls in three.js, which the front page must not wait for
  for (const p of PATHS(code, costume)) if (isoHas(p)) return trim(decodeGIM(await isoGet(p)));
  for (const p of STRIP(code)) if (isoHas(p)) {   // the face strip: crop the face (left part) to a square
    const im = decodeGIM(await isoGet(p)), src = mk(im.w, im.h); src.getContext('2d').putImageData(new ImageData(new Uint8ClampedArray(im.rgba), im.w, im.h), 0, 0);
    const c = mk(64, 64); c.getContext('2d').drawImage(src, 6, 0, 36, 28, 0, 6, 64, 50); return c;
  }
  return null;
}
const own = new Map();   // an added fighter's face: url -> its <img>, null until it is loaded
function addedIcon(charId, name) {
  const url = addedFaceURL(charId, name); if (!url) return null;
  if (!own.has(url)) { own.set(url, null); const im = new Image(); im.onload = () => { own.set(url, im); refreshIcons(); }; im.src = url; }
  return own.get(url);
}
/** the icon picture for a character + costume: from the disc, or an added fighter's own (`name`: his name where the match is not the open one); null = none (yet): callers fall back to initials */
export const iconFor = (charId, costume = 1, name) => disc.get(charId + ':' + (costume || 1)) || addedIcon(charId, name);
export const iconSource = (charId, costume = 1) => (disc.has(charId + ':' + (costume || 1)) ? 'disc' : 'initials');
export const discIconsLoaded = () => disc.size;

/** decode the disc's icons for every character / costume (once per disc); refreshes every bound element */
export async function loadDiscIcons() {
  const gen = ++discGen; if (!isoState.ready) { disc.clear(); refreshIcons(); return 0; }
  const todo = []; for (const id of Object.keys(CHARS)) for (const cs of [1, 2, 3]) todo.push([+id, cs]);
  const got = new Map(); let t = performance.now();
  for (const [id, cs] of todo) {   // one after the other, giving way every 8 ms: all at once they held the page for half a second, in the middle of the front page's entrance
    try { const c = await loadDisc(id, cs); if (c) got.set(id + ':' + cs, c); } catch (e) { /* not on this disc */ }
    if (gen !== discGen) return 0; if (performance.now() - t > 8) { await new Promise((r) => setTimeout(r)); t = performance.now(); }
  }
  if (gen !== discGen) return 0; disc.clear(); got.forEach((v, k) => disc.set(k, v)); refreshIcons(); return disc.size;
}
let wired = false;
export function wireIsoIcons() { if (wired) return; wired = true; isoState.on(() => { const k = isoState.ready ? isoState.name : ''; if (k !== wireIsoIcons.k) { wireIsoIcons.k = k; loadDiscIcons(); } }); if (isoState.ready) loadDiscIcons(); }

/** a badge element showing the icon (a canvas) or, without one, `initials ? the character's initials : nothing`; `get()` -> [charId, costume, name?] is re-read on refreshIcons() (tag-in, disc loaded) */
export function iconEl(get, cls = 'ci', initials = true, hold = false) {   // hold (the duel plate's corners): the initials show until a picture can be drawn, and that first picture then stays (releaseIcon ends it)
  wireIsoIcons(); const e = document.createElement('span'); e.className = cls; e._get = get; e._ini = initials; e._hold = hold; bound.add(e); paint(e); return e;
}
/** a held badge may take a better picture after all: no figure is coming to replace it */
export function releaseIcon(e) { e._hold = false; paint(e); }
function paint(e) {
  if (e._hold && e._pic) return;   // one picture, then the figure: not picture after picture in the same corner
  const [id, cs, name] = e._get(), key = id + ':' + (cs || 1), src = iconFor(id, cs || 1, name), url = src || e._noArt === id ? null : faceURL(id), kind = src ? 'disc' : url ? 'hd' : 'initials';
  if (e._key === key + kind) return; const was = e.dataset.icon; e._key = key + kind; e.dataset.icon = kind; e.dataset.char = id;
  if (url) {   // without a disc: the HD pack's face; the initials come back if it cannot be loaded
    const img = artImg(url, 'ci-hd'); img.onerror = () => { if (e._key !== key + kind) return; e._noArt = id; paint(e); };
    if (!e.firstChild && !e._hold) { e.replaceChildren(img); return; }
    // what the badge shows now (initials) stays, styled as it was, until the picture can be drawn: no empty moment when the art turns on
    if (e.firstChild) e.dataset.icon = was; else { e.dataset.icon = 'initials'; e.textContent = charInitial(id, name); }
    img.loading = 'eager'; img.decode().then(() => { if (e._key === key + kind) { e.dataset.icon = kind; e.replaceChildren(img); e._pic = true; } }, () => {}); return;
  }
  if (!src) { e.replaceChildren(); if (e._ini) e.textContent = charInitial(id, name); return; }
  const c = mk(64, 64), g = c.getContext('2d'), r = Math.min(64 / src.width, 64 / src.height); g.drawImage(src, (64 - src.width * r) / 2, (64 - src.height * r) / 2, src.width * r, src.height * r); e.replaceChildren(c); e._pic = true;
}
export function refreshIcons() { for (const c of [...bound]) { if (!c.isConnected && c._seen) { bound.delete(c); continue; } c._seen = c.isConnected || c._seen; paint(c); } }
