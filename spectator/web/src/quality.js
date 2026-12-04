// Performance quality: Auto / High / Low (setting `quality`). Levels: 0 = High (the full look, what desktop always had), 1 = Medium, 2 = Low.
// Auto starts at High on desktop and Medium on phones, and a governor watches the real frame times: slow for ~1.5 s -> one level down, smooth for ~8 s -> one level up (never right after a drop).
import { settings } from './settings.js';
const coarse = () => typeof matchMedia === 'function' && matchMedia('(pointer: coarse)').matches;
let auto = coarse() ? 1 : 0;   // the governor's current level
export const level = () => { const q = settings().quality; return q === 'high' ? 0 : q === 'low' ? 2 : auto; };
/** per-level knobs: dpr cap of the 3D canvas, particle scale, the occlusion ghost (extra draw per mesh), layout of popups every N frames, DOM tag updates every N frames */
export const knobs = () => { const l = level(), m = coarse(); return { level: l, dpr: [m ? 1.5 : 2, m ? 1.25 : 1.5, 1][l], particles: [1, .6, .3][l], xray: l < 2, popEvery: [1, 2, 3][l], bar: l }; };
/** Feed it the raw animation-frame delta (ms) each frame; calls onChange(level) when it moves. Pass hz: the display's frame time so 120 Hz screens are not judged by 60 Hz. */
export class Governor {
  constructor(onChange) { this.onChange = onChange; this.ema = 16.7; this.slow = 0; this.fine = 0; this.quiet = 0; this.lock = 0; this.best = 1000; this.t = 0; }
  frame(dtMs, dt) {
    if (settings().quality !== 'auto' || dtMs > 250 || document.hidden) return;   // a stall (tab switch, load) is not a verdict
    this.t += dt; this.ema += (dtMs - this.ema) * 0.08; this.best = Math.min(this.best * 1.0005, Math.max(4, dtMs));
    const slowLim = Math.max(24, this.best * 2.2), okLim = Math.max(18.5, this.best * 1.35);
    if (this.ema > slowLim) { this.slow += dt; this.fine = 0; } else if (this.ema < okLim) { this.fine += dt; this.slow = 0; } else { this.slow = 0; this.fine = 0; }
    if (this.slow > 1.5 && auto < 2) { auto++; this.slow = 0; this.lock = this.t + 60; this.onChange(auto); }
    else if (this.fine > 8 && auto > (coarse() ? 1 : 0) && this.t > this.lock) { auto--; this.fine = 0; this.onChange(auto); }
  }
}
export const autoLevel = () => auto;
export const _setAuto = (l) => { auto = l; };
