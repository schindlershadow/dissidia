// What happened to the stage: which destructible parts were broken when, and when World of Darkness switched its layout. A pure history of the frames (seeking works); which part of the stage a break belongs
// to is only known with the viewer's disc (iso/stagelayout.js), so it is kept as a position here.
// Newer clients send the game's own flag per stage point (STAGE_STATE); the breaks and switches below then only time the animations, for older recordings they are all there is.
// Breaks: the game draws the breaking part as a stage object actor (entity kind 6, type 1000) that stands exactly at the part's point while its motion plays (a stump stays for good). A pause or an EX
// Burst takes the actors out of the stream and gives them new ids, so runs at one spot are one break, unless the part had stopped breaking before the burst began (a crystal that grew back).
// Layout switches: the game puts the two lead fighters on fixed spots, (0, 4, 0) and (-2, 4, 6), in one frame.
const SPOT = .3, AGAIN = 5, SPOTS = [[0, 0], [-2, 6]], STANDS = 24, SPOTS_MAX = 80, BREAKS_MAX = 1000, STATES_MAX = 5000;   // (a stage has some dozen parts)
export const STAGE_OBJECT = 1000;
export const isStageObject = (e) => e.kind === 6 && e.type === STAGE_OBJECT;

export class StageTracker {
  constructor() { this.reset(); }
  reset() { this.breaks = []; this.warps = []; this.states = []; this.spots = []; this._prev = null; this._last = null; this._burst = this._burst0 = -1; }
  push(frame, match) {
    if (frame.fighters.some((f) => f.exBurst)) { if (!this._last || !this._last.fighters.some((f) => f.exBurst)) this._burst0 = frame.t; this._burst = frame.t; }
    for (const e of frame.ents || []) {
      if (!isStageObject(e)) continue;
      let b = null; for (let i = this.breaks.length - 1; i >= 0; i--) { const q = this.breaks[i]; if (Math.abs(q.x - e.x) < SPOT && Math.abs(q.y - e.y) < SPOT && Math.abs(q.z - e.z) < SPOT) { b = q; break; } }
      if (b && (frame.t - b.t1 < AGAIN || (this._burst > b.t1 && this._burst0 - b.t1 < AGAIN && frame.t - this._burst < AGAIN))) b.t1 = frame.t; else if (this.breaks.length < BREAKS_MAX) this.breaks.push({ x: e.x, y: e.y, z: e.z, t0: frame.t, t1: frame.t });
    }
    for (const e of frame.ev || []) if (e.k === 'stageState') { const l = this.states[this.states.length - 1]; if ((!l || l.bits !== e.bits) && this.states.length < STATES_MAX) this.states.push({ t: frame.t, n: e.n, bits: e.bits }); }
    // where fighters stood on the ground, well apart: tells a normal fight's floors from an Omega fight's in recordings without the game's own list
    const l = this._last; this._last = frame;
    if (l && this.spots.length < SPOTS_MAX) frame.fighters.forEach((f, i) => { const q = l.fighters[i]; if (!f.out && !f.ko && !f.air && !f.hidden && q && !q.air && f.y === q.y && this.spots.length < SPOTS_MAX && !this.spots.some((s) => Math.hypot(s[0] - f.x, s[1] - f.y, s[2] - f.z) < 1.5)) this.spots.push([f.x, f.y, f.z]); });
    if (match && match.stage === 3) this.watchWarp(frame);
  }
  watchWarp(frame) {
    const p = this._prev, on = frame.fighters.filter((f) => !f.out && !f.hidden); this._prev = frame; if (!p) return;
    const jumped = on.length === 2 && SPOTS.every(([x, z], k) => Math.hypot(on[k].x - x, on[k].z - z) < 1 && on[k].y > 1 && on[k].y < 5.5) && on.some((f) => { const q = p.fighters[frame.fighters.indexOf(f)]; return q && !q.out && Math.hypot(f.x - q.x, f.y - q.y, f.z - q.z) > 2; });
    const w = this.warps[this.warps.length - 1];
    if (jumped && !(w && frame.t - w.t < 3)) { const a = on.map((f) => p.fighters[frame.fighters.indexOf(f)]); this.warps.push({ t: frame.t, apart: Math.hypot(a[0].x - a[1].x, a[0].y - a[1].y, a[0].z - a[1].z), stands: [] }); return; }
    if (w && w.stands.length < STANDS && frame.t > w.t + 1) frame.fighters.forEach((f, i) => { const q = p.fighters[i]; if (!f.out && !f.ko && !f.air && q && f.y === q.y && w.stands.length < STANDS && !w.stands.some((s) => Math.hypot(s[0] - f.x, s[2] - f.z) < .5)) w.stands.push([f.x, f.y, f.z]); });   // where they stand afterwards tells the two outer layouts apart
  }
  /** the switches until time t (0 = none yet): an odd count is one of the outer layouts, an even one the normal layout */
  warpsAt(t) { let n = 0; while (n < this.warps.length && this.warps[n].t <= t) n++; return n; }
  /** the game's own list of what is there at time t (newer clients), or null: { n, bits, has(point) } */
  stateAt(t) { let q = null; for (const s of this.states) { if (s.t > t) break; q = s; } return q && { ...q, has: (i) => !!((q.bits.charCodeAt(Math.floor(i / 6)) - 48) >> (i % 6) & 1) }; }
  /** breaks that began until t, oldest first */
  breaksAt(t) { return this.breaks.filter((b) => b.t0 <= t); }
}
