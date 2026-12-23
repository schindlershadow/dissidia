// Which stage points are gone at a moment of a match: from the game's own list (newer clients) or, for older recordings, from the breaks and layout switches the StageTracker saw. Shared by the 3D stage and
// the 2D map. Pure, no three.js.
import { visibleIndex } from './stagemodel.js';

/** highest surface at or below y under (x, z) in game coordinates, with the points in `gone` taken out; null = none */
export function floorBelow(data, x, z, y, gone) {
  let best = -Infinity;
  for (const g of data.groups) {
    if (g.layer === 'sky') continue; const P = g.pos, I = visibleIndex(g, gone);
    for (let i = 0; i < I.length; i += 3) {
      const a = I[i] * 3, b = I[i + 1] * 3, c = I[i + 2] * 3, ax = P[a], az = P[a + 2], bx = P[b], bz = P[b + 2], cx = P[c], cz = P[c + 2];
      const d0 = (bz - cz) * (ax - cx) + (cx - bx) * (az - cz); if (Math.abs(d0) < 1e-9) continue;
      const l1 = ((bz - cz) * (x - cx) + (cx - bx) * (z - cz)) / d0, l2 = ((cz - az) * (x - cx) + (ax - cx) * (z - cz)) / d0, l3 = 1 - l1 - l2; if (l1 < 0 || l2 < 0 || l3 < 0) continue;
      const hy = l1 * P[a + 1] + l2 * P[b + 1] + l3 * P[c + 1]; if (hy <= y + 0.3 && hy > best) best = hy;
    }
  }
  return best === -Infinity ? null : best;
}

export class StageTime {
  constructor(data, layout) { this.data = data; this.layout = layout; this.phases = new Map(); this.key = null; this.gone = layout ? layout.hidden() : new Set(); this.acts = new Map(); }
  /** which layout World of Darkness shows after n switches: 0 normal; the outer one is told by the floors the fighters stood on afterwards, before that by the game's rule (near when they were close) */
  phaseAt(log, n) {
    if (n % 2 === 0) return 0; const w = log.warps[n - 1], c = this.phases.get(w); if (c && c.n === w.stands.length) return c.phase;
    const score = [1, 2].map((ph) => { const g = this.layout.hidden(new Set(), ph); return w.stands.filter(([x, y, z]) => { const f = floorBelow(this.data, x, z, y, g); return f != null && Math.abs(f - y) < .4; }).length; });
    const phase = score[0] === score[1] ? (w.apart < 10 ? 1 : 2) : score[0] > score[1] ? 1 : 2; this.phases.set(w, { n: w.stands.length, phase }); return phase;
  }
  /** Omega fight or normal one? The game's own list matches one start exactly; else a switch, a break of a part only one of them has, or the floors the fighters stood on. Unclear = normal */
  isOmega(log) {
    const L = this.layout, key = [log.states.length > 0, log.warps.length > 0, log.breaks.length, log.spots.length >> 3].join(); if (log === this._olog && key === this._ok) return this._om; this._olog = log; this._ok = key;   // (the 2D map keeps this object for the next match on the stage)
    if (log.warps.length) return (this._om = true); if (!L.normal) return (this._om = false);
    const st = log.states[0], two = [L.hidden(), L.hidden(new Set(), 0, true)];
    if (st && st.n === L.points.length) { const g = L.hiddenBy(log.stateAt(st.t)), miss = two.map((h) => { let n = 0; for (const i of L.rows.keys()) n += g.has(i) !== h.has(i); return n; }); return (this._om = miss[1] < miss[0] || (miss[0] > 0 && [...L.rows.keys()].every((i) => !L.growing(i) || g.has(i)) && [...L.rows.keys()].some((i) => L.growing(i)))); }
    let v = 0; for (const b of log.breaks) if (b.point >= 0) v += L.tells(b.point) * 3;
    const on = (h) => log.spots.filter(([x, y, z]) => { const f = floorBelow(this.data, x, z, y, h); return f != null && Math.abs(f - y) < .4; }).length;
    if ([...two[0]].join() !== [...two[1]].join()) v += on(two[1]) - on(two[0]); return (this._om = v > 2);
  }
  /** the state at time t -> true when `gone` changed. `acts`: point -> the break being played */
  set(log, t) {
    if (!this.layout) return false; const L = this.layout, broken = new Set(); this.acts = new Map();
    for (const b of log.breaks) if (b.point === undefined) b.point = L.at(b.x, b.y, b.z);
    const omega = this.isOmega(log);
    for (const b of log.breaksAt(t)) {
      if (b.point < 0) continue;
      const back = L.regrow(b.point, omega); if (back && t > b.t1 + back) continue; broken.add(b.point); if (!this.acts.has(b.point)) this.acts.set(b.point, b);
    }
    const st = log.stateAt(t), own = !!st && st.n === L.points.length, phase = own || !L.phases.length ? 0 : this.phaseAt(log, log.warpsAt(t));
    const key = own ? st.bits : phase + (omega ? 'o:' : ':') + [...broken].sort((a, b) => a - b).join(); if (key === this.key) return false;
    this.key = key; this.gone = own ? L.hiddenBy(st) : L.hidden(broken, phase, omega); return true;
  }
}
