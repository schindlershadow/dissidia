// Original sounds made with WebAudio (no samples, no game data): the viewer's sounds when no ISO is loaded, and UI ticks. Nothing here is copied from the game.
import { live, note, stats, audioPrefs } from './engine.js';
import { playSample } from './samples.js';

const noiseBuf = new Map();
function noise(c, secs) {
  const k = secs; if (noiseBuf.has(c)) { const m = noiseBuf.get(c); if (m.has(k)) return m.get(k); }
  const b = c.createBuffer(1, Math.ceil(c.sampleRate * secs), c.sampleRate), d = b.getChannelData(0); let s = 12345;
  for (let i = 0; i < d.length; i++) { s = (s * 1664525 + 1013904223) >>> 0; d[i] = (s / 2147483648) - 1; }
  if (!noiseBuf.has(c)) noiseBuf.set(c, new Map()); noiseBuf.get(c).set(k, b); return b;
}
function env(g, t, a, peak, d) { g.gain.setValueAtTime(0.0001, t); g.gain.exponentialRampToValueAtTime(Math.max(0.0002, peak), t + a); g.gain.exponentialRampToValueAtTime(0.0001, t + a + d); }
function osc(c, out, type, f0, f1, t, dur, peak, a = 0.004) {
  const o = c.createOscillator(), g = c.createGain(); o.type = type; o.frequency.setValueAtTime(f0, t); if (f1 !== f0) o.frequency.exponentialRampToValueAtTime(f1, t + dur);
  env(g, t, a, peak, dur); o.connect(g); g.connect(out); o.start(t); o.stop(t + dur + a + 0.05);
}
function hiss(c, out, t, dur, peak, f0, f1, q = 1, type = 'bandpass') {
  const s = c.createBufferSource(); s.buffer = noise(c, 1); const fl = c.createBiquadFilter(); fl.type = type; fl.Q.value = q; fl.frequency.setValueAtTime(f0, t); if (f1 !== f0) fl.frequency.exponentialRampToValueAtTime(f1, t + dur);
  const g = c.createGain(); env(g, t, 0.003, peak, dur); s.connect(fl); fl.connect(g); g.connect(out); s.start(t, Math.random() * 0.5); s.stop(t + dur + 0.05);
}
const R = {   // name -> (ctx, out, t, power 0..1)
  hit: (c, o, t, p) => { osc(c, o, 'sine', 180 + 60 * p, 55, t, 0.16, 0.5 + 0.4 * p); hiss(c, o, t, 0.08, 0.3 + 0.3 * p, 1800, 600, 0.8); },
  hitBrv: (c, o, t, p) => { osc(c, o, 'triangle', 320 + 120 * p, 90, t, 0.1, 0.35 + 0.3 * p); hiss(c, o, t, 0.05, 0.22, 2600, 900, 1); },
  break: (c, o, t) => { hiss(c, o, t, 0.5, 0.5, 6000, 1500, 0.6, 'highpass'); [1318, 1760, 2349, 3136].forEach((f, i) => osc(c, o, 'sine', f, f * 0.98, t + i * 0.03, 0.5, 0.18)); osc(c, o, 'sine', 140, 50, t, 0.3, 0.5); },
  ko: (c, o, t) => { osc(c, o, 'sine', 120, 38, t, 0.9, 0.9); hiss(c, o, t, 0.7, 0.45, 900, 120, 0.7, 'lowpass'); osc(c, o, 'triangle', 440, 110, t + 0.02, 0.5, 0.2); },
  ex: (c, o, t) => { [330, 495, 660, 990].forEach((f, i) => osc(c, o, 'sawtooth', f * 0.5, f * 2, t + i * 0.05, 0.8, 0.07, 0.25)); osc(c, o, 'sine', 80, 320, t, 0.7, 0.4, 0.2); },
  exBurst: (c, o, t) => { osc(c, o, 'sine', 70, 700, t, 0.9, 0.5, 0.3); hiss(c, o, t, 1, 0.35, 400, 5000, 0.8); [880, 1320, 1760].forEach((f, i) => osc(c, o, 'sine', f, f, t + 0.4 + i * 0.08, 0.7, 0.14)); },
  summon: (c, o, t) => { [523, 659, 784, 1047, 1319].forEach((f, i) => osc(c, o, 'sine', f, f * 1.01, t + i * 0.1, 1.1, 0.14, 0.05)); hiss(c, o, t, 0.9, 0.22, 3000, 6000, 1.5); osc(c, o, 'sine', 65, 65, t, 1.2, 0.35, 0.4); },
  // multi-kill sting (power < .75 double, >= .75 triple and up): a boom, then a hard two-note hit (double) / a three-step rising hit with a shimmering chord and a long sweep (triple)
  multiko: (c, o, t, p) => {
    osc(c, o, 'sine', 110, 30, t, 1.0, 0.95); hiss(c, o, t, 0.8, 0.5, 1400, 120, 0.7, 'lowpass');
    if (p < 0.75) { [[392, 0], [494, 0.13]].forEach(([f, d]) => { osc(c, o, 'sawtooth', f, f * 0.99, t + d, 0.7, 0.16); osc(c, o, 'square', f / 2, f / 2, t + d, 0.5, 0.1); }); hiss(c, o, t + 0.1, 0.5, 0.3, 5000, 900, 0.8, 'highpass'); }
    else {
      [[392, 0], [494, 0.12], [587, 0.24], [784, 0.36]].forEach(([f, d]) => { osc(c, o, 'sawtooth', f, f * 0.99, t + d, 0.9, 0.18); osc(c, o, 'square', f / 2, f / 2, t + d, 0.7, 0.1); });
      [1568, 1976, 2349, 3136].forEach((f, i) => osc(c, o, 'sine', f, f * 1.003, t + 0.5 + i * 0.05, 1.4, 0.12, 0.02));
      hiss(c, o, t, 1.6, 0.45, 300, 7000, 0.6); hiss(c, o, t + 0.36, 0.9, 0.35, 6500, 1500, 0.6, 'highpass'); osc(c, o, 'sine', 55, 55, t + 0.36, 1.4, 0.7, 0.05);
    }
  },
  assist: (c, o, t) => { osc(c, o, 'triangle', 600, 1200, t, 0.25, 0.3); osc(c, o, 'sine', 1800, 1800, t + 0.12, 0.3, 0.15); },
  tag: (c, o, t) => { hiss(c, o, t, 0.28, 0.35, 700, 5000, 1.1); osc(c, o, 'sine', 240, 520, t, 0.2, 0.22); },
  chase: (c, o, t) => { hiss(c, o, t, 0.35, 0.4, 5000, 400, 0.8); osc(c, o, 'square', 200, 70, t, 0.25, 0.13); },
  wall: (c, o, t) => { osc(c, o, 'sine', 100, 40, t, 0.4, 0.8); hiss(c, o, t, 0.2, 0.5, 1200, 300, 0.7); },
  end: (c, o, t) => { [523, 659, 784, 1047].forEach((f, i) => osc(c, o, 'triangle', f, f, t + i * 0.16, 1.4, 0.2, 0.02)); },
  start: (c, o, t) => { osc(c, o, 'sine', 440, 880, t, 0.3, 0.22); osc(c, o, 'sine', 880, 880, t + 0.2, 0.5, 0.18); },
  tick: (c, o, t) => { osc(c, o, 'sine', 1500, 1100, t, 0.045, 0.16, 0.002); },
  confirm: (c, o, t) => { osc(c, o, 'sine', 900, 900, t, 0.06, 0.15, 0.002); osc(c, o, 'sine', 1350, 1350, t + 0.05, 0.1, 0.15, 0.002); },
};
export const synthNames = Object.keys(R);
/** play an original sound on a bus (kind 'sfx' | 'ui'); pan -1..1, power 0..1 (loudness / weight) */
export function synth(name, { kind = 'sfx', pan = 0, power = 0.5, gain = 1 } = {}) {
  const L = live(); const fn = R[name]; if (!L || !fn || !(audioPrefs().sfx > 0)) { stats.skipped++; return false; }
  const { ctx: c, buses: b } = L; if (c.state !== 'running') return false;
  if (kind !== 'ui' && playSample(name, { pan, power, gain })) return true;   // bundled CC0 sample (samples.js); the synthesis below is the fallback
  const out = c.createGain(); out.gain.value = gain; let tail = out;
  if (c.createStereoPanner && pan) { const p = c.createStereoPanner(); p.pan.value = Math.max(-1, Math.min(1, pan)); out.connect(p); tail = p; }
  tail.connect(b.sfx); fn(c, out, c.currentTime + 0.005, Math.max(0, Math.min(1, power)));
  setTimeout(() => { try { tail.disconnect(); out.disconnect(); } catch (e) { /* gone */ } }, 3000);
  note(kind === 'ui' ? 'ui' : 'se', 'synth', name); return true;
}

/* ------------------------------------------------------------ ambient music (original, generated live; used when no disc is loaded) */
const CHORDS = [[220, 261.6, 329.6], [174.6, 220, 261.6], [261.6, 329.6, 392], [196, 246.9, 293.7]];   // Am F C G
export class Ambient {
  constructor() { this.timer = 0; this.step = 0; this.next = 0; this.out = null; this.on = false; }
  start() {
    const L = live(); if (!L || this.on) return false; this.on = true; const c = L.ctx;
    this.out = c.createGain(); this.out.gain.value = 0.5; const lp = c.createBiquadFilter(); lp.type = 'lowpass'; lp.frequency.value = 1100; this.out.connect(lp); lp.connect(L.buses.music); this.lp = lp;
    const d = c.createDelay(1.5); d.delayTime.value = 0.43; const fb = c.createGain(); fb.gain.value = 0.38; lp.connect(d); d.connect(fb); fb.connect(d); d.connect(L.buses.music); this.d = d; this.fb = fb;
    this.next = c.currentTime + 0.05; this.tick(); this.timer = setInterval(() => this.tick(), 1500); note('music', 'synth', 'ambient'); return true;
  }
  tick() {
    const L = live(); if (!L || !this.on) return; const c = L.ctx;
    while (this.next < c.currentTime + 4) {
      const ch = CHORDS[this.step++ % 4], t = this.next, dur = 8;
      ch.forEach((f, i) => { for (const det of [-3, 3]) { const o = c.createOscillator(), g = c.createGain(); o.type = 'triangle'; o.frequency.value = f * (i ? 1 : 0.5) * Math.pow(2, det / 1200); g.gain.setValueAtTime(0.0001, t); g.gain.linearRampToValueAtTime(0.09, t + 2.5); g.gain.linearRampToValueAtTime(0.0001, t + dur + 1.5); o.connect(g); g.connect(this.out); o.start(t); o.stop(t + dur + 1.6); } });
      const o = c.createOscillator(), g = c.createGain(); o.type = 'sine'; o.frequency.value = ch[0] / 4; g.gain.setValueAtTime(0.0001, t); g.gain.linearRampToValueAtTime(0.16, t + 1.2); g.gain.linearRampToValueAtTime(0.0001, t + dur + 0.8); o.connect(g); g.connect(this.out); o.start(t); o.stop(t + dur + 1);
      this.next += dur;
    }
  }
  stop() { if (!this.on) return; this.on = false; clearInterval(this.timer); const o = this.out, c = o.context; o.gain.setTargetAtTime(0, c.currentTime, 0.4); const lp = this.lp, d = this.d, fb = this.fb; setTimeout(() => { try { o.disconnect(); lp.disconnect(); d.disconnect(); fb.disconnect(); } catch (e) { /* gone */ } }, 2500); }
}
