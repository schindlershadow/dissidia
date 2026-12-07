// Battle music for the no-ISO viewer: one of the bundled CC0 tracks per match (samplemap.js), fetched only when it is about to play, looped gaplessly
// (the file holds intro + loop; the AudioBufferSourceNode loops loopStart..end). Falls back to the generated ambient loop when the track cannot be loaded or decoded.
import { live, note } from './engine.js';
import { MUSIC, trackFor } from './samplemap.js';
import { audioUrl, opusOk } from './samples.js';
import { Ambient } from './synth.js';

const cache = new Map();   // track id -> Promise<AudioBuffer>
function load(c, id) {
  if (!cache.has(id)) cache.set(id, fetch(audioUrl('music/' + MUSIC[id].file + '.ogg')).then((r) => { if (!r.ok) throw new Error('music ' + r.status); return r.arrayBuffer(); }).then((ab) => c.decodeAudioData(ab)).catch((e) => { cache.delete(id); throw e; }));
  return cache.get(id);
}
export class BattleMusic {
  constructor(match, id) { this.id = MUSIC[id] ? id : trackFor(match && match.id, match && match.stage); this.on = false; this.src = null; this.g = null; this.fb = null; }
  start() {
    const L = live(); if (!L || this.on) return false; this.on = true;
    if (!opusOk()) { this.fallback(); return true; }
    load(L.ctx, this.id).then((buf) => {
      const L2 = live(); if (!this.on || !L2) return; const c = L2.ctx, t = c.currentTime, def = MUSIC[this.id];
      const src = c.createBufferSource(); src.buffer = buf; src.loop = true;
      if (def.intro > 0 && def.intro < buf.duration) { src.loopStart = def.intro; src.loopEnd = buf.duration; }
      const g = c.createGain(); g.gain.setValueAtTime(0.0001, t); g.gain.linearRampToValueAtTime(0.9, t + 1.5);
      src.connect(g); g.connect(L2.buses.music); src.start(0); this.src = src; this.g = g; note('music', 'sample', this.id);
    }).catch(() => { if (this.on && !this.src) this.fallback(); });
    return true;
  }
  fallback() { if (!this.on || this.fb) return; this.fb = new Ambient(); if (!this.fb.start()) this.fb = null; }
  /** fade out (the match ended / music switched off) */
  stop() {
    if (!this.on) return; this.on = false; if (this.fb) { this.fb.stop(); this.fb = null; }
    const { src, g } = this; this.src = this.g = null; if (!src) return;
    const c = g.context, t = c.currentTime; g.gain.cancelScheduledValues(t); g.gain.setValueAtTime(Math.max(0.0001, g.gain.value), t); g.gain.linearRampToValueAtTime(0, t + 2.5);
    setTimeout(() => { try { src.stop(); src.disconnect(); g.disconnect(); } catch (e) { /* gone */ } }, 2800);
  }
}
