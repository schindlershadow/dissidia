// Sample playback for the no-ISO viewer: CC0 sound effects (public/audio/sfx) mapped onto the synth names by samplemap.js, falling back to synth.js when a sample is missing or cannot be decoded.
// Fetched lazily: nothing is requested until the first sound is about to play (so never while muted / before the first gesture).
import { live, note, stats } from './engine.js';
import { SFX } from './samplemap.js';

export const audioUrl = (p) => ((typeof import.meta !== 'undefined' && import.meta.env && import.meta.env.BASE_URL) || '/') + 'audio/' + p;
/** can this browser decode Ogg Opus? (old Safari cannot: everything then stays synthesised) */
export function opusOk() {
  if (typeof document === 'undefined') return false;
  try { const a = document.createElement('audio'); return !!(a.canPlayType('audio/ogg; codecs=opus') || a.canPlayType('audio/ogg; codecs="opus"')); } catch (e) { return false; }
}
const buffers = new Map();            // stem -> AudioBuffer | null (failed)
let loading = null, MAX = 16, active = 0; const lastPick = new Map();
export const sampleStats = { loaded: 0, failed: 0, requested: 0 };
async function fetchDecode(c, url) { sampleStats.requested++; const r = await fetch(url); if (!r.ok) throw new Error(url + ' ' + r.status); return c.decodeAudioData(await r.arrayBuffer()); }
/** start fetching + decoding every effect (once; ~0.35 MB) */
export function preloadSfx() {
  if (loading) return loading; const L = live(); if (!L || !opusOk()) return null;
  const stems = [...new Set(Object.values(SFX).flatMap((s) => s.files))];
  loading = Promise.all(stems.map(async (st) => {
    try { buffers.set(st, await fetchDecode(L.ctx, audioUrl('sfx/' + st + '.ogg'))); sampleStats.loaded++; } catch (e) { buffers.set(st, null); sampleStats.failed++; }
  })); stats.samples = sampleStats; return loading;
}
export const sampleReady = (name) => !!SFX[name] && SFX[name].files.some((f) => buffers.get(f));
/** play a variant of `name`; false when there is none loaded (the caller then synthesises it) */
export function playSample(name, { pan = 0, power = 0.5, gain = 1 } = {}) {
  const def = SFX[name]; if (!def) return false; const L = live(); if (!L) return false;
  if (!loading) preloadSfx();
  const ok = def.files.filter((f) => buffers.get(f)); if (!ok.length || L.ctx.state !== 'running' || active >= MAX) return false;
  let pick = ok[Math.floor(Math.random() * ok.length)]; if (ok.length > 1 && pick === lastPick.get(name)) pick = ok[(ok.indexOf(pick) + 1) % ok.length]; lastPick.set(name, pick);
  const { ctx: c, buses: b } = L, p = Math.max(0, Math.min(1, power));
  const src = c.createBufferSource(); src.buffer = buffers.get(pick);
  src.playbackRate.value = (1 + (Math.random() * 2 - 1) * def.pitch) * (1 - 0.12 * def.power * (p - 0.5));
  const lv = c.createGain(); lv.gain.value = def.vol * (1 - def.power * 0.45 + def.power * 0.7 * p);   // the sound's own level (variant trim, event power)
  const g = c.createGain(); g.gain.value = gain; let tail = g;                                         // the caller's gain (Distance volume)
  src.connect(lv); lv.connect(g);
  if (c.createStereoPanner && pan) { const sp = c.createStereoPanner(); sp.pan.value = Math.max(-1, Math.min(1, pan)); g.connect(sp); tail = sp; }
  tail.connect(b.sfx); active++;
  src.onended = () => { active--; try { tail.disconnect(); g.disconnect(); lv.disconnect(); } catch (e) { /* gone */ } };
  src.start(); note('se', 'sample', pick); return true;
}
