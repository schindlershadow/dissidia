// Pictures of the game's own menus (refs #179): fighter faces and select-screen portraits from the community HD pack (Niosa/D012FFRT), stage pictures and friend-card player icons from the
// project's upscales (schindlershadow/dissidia-hd-textures). Nothing is copied into this repository or onto the server: the viewer's browser loads them from GitHub, from pinned commits.
// A picture that cannot be loaded removes itself (or leaves the caller's fallback). localStorage 'dissidia-art' = 'off' turns them all off (the tests do).
import { FACE, PORTRAIT, STAGE_TEX, ICON_TEX, ICON_NONE, ICON_UPPER } from './art_data.js';

const OURS = 'https://raw.githubusercontent.com/schindlershadow/dissidia-hd-textures/4bcab7ce568ef34f9657b8c143597f2c8d549a25/textures/';
const FFRT = 'https://raw.githubusercontent.com/Niosa/D012FFRT/cc3a1b103c664affca1a0e25067601919cad5689/';
export const artOn = () => { try { return localStorage.getItem('dissidia-art') !== 'off'; } catch (e) { return true; } };

export const faceURL = (char) => (artOn() && FACE[char] ? FFRT + 'characters/' + FACE[char] : null);
export const portraitURL = (char) => (artOn() && PORTRAIT[char] ? FFRT + 'characters/' + PORTRAIT[char] : null);
export const stageURL = (stage) => (artOn() && STAGE_TEX[stage] ? OURS + STAGE_TEX[stage] + '.png' : null);
export function playerIconURL(n) {
  if (!artOn() || !(n >= 1 && n <= ICON_TEX.length) || ICON_NONE.has(n)) return null;
  const t = ICON_TEX[n - 1], nn = String(n).padStart(3, '0');
  return t !== '-' ? OURS + t + '.png' : FFRT + 'icons/' + (ICON_UPPER.has(n) ? 'ICON' : 'icon') + nn + '.png';
}

export function artImg(url, cls, alt = '') {
  if (!url) return null;
  const img = document.createElement('img'); img.className = cls; img.alt = alt; img.loading = 'lazy'; img.decoding = 'async'; img.referrerPolicy = 'no-referrer';
  img.onerror = () => img.remove(); img.src = url; return img;
}
export const stageArt = (stage, cls = 'stage-art') => artImg(stageURL(stage), cls);
export const playerIcon = (n, cls = 'picon') => artImg(playerIconURL(n), cls);

/** the fighters' select-screen portraits behind a page; set() may be called again (nothing changes when the fighters are the same) */
export function backdrop(root) {
  const el = document.createElement('div'); el.className = 'bg-art'; el.setAttribute('aria-hidden', 'true'); root.prepend(el); let key = '';
  return {
    set(chars) {
      const list = [...new Set(chars)].filter((c) => portraitURL(c)).slice(0, 3), k = list.join(); if (k === key) return; key = k;
      el.dataset.count = list.length; el.replaceChildren(...list.map((c, i) => { const img = artImg(portraitURL(c), 'bg-p bg-p' + i); img.dataset.char = c; return img; }));
    },
  };
}
