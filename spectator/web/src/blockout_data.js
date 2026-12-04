// Blockout data (no three.js): loading and floor lookup. See view3d/blockout.js for the 3D slabs.
const base = (import.meta.env && import.meta.env.BASE_URL) || './';
const cache = new Map();
export function loadBlockout(stageId) {
  if (!cache.has(stageId)) cache.set(stageId, fetch(`${base}stages/${stageId}.json`).then((r) => (r.ok ? r.json() : null)).then((j) => (j && Array.isArray(j.levels) ? prepare(j) : null)).catch(() => null));
  return cache.get(stageId);
}
function prepare(j) {
  const walk = j.levels.filter((l) => l.walk).sort((a, b) => a.y - b.y);
  j.walk = walk; j.baseY = j.base ?? (walk.length ? walk[0].y : 0);
  return j;
}
/** Game y of the floor under (x, z) for a fighter at game height y: the highest walkable level at or below the feet (1.2 m of slack: the probe rounds the levels, standing fighters sit up to ~1 m off them) whose boxes hold the point (1 m of slack); null = unknown. */
export function floorAt(b, x, y, z) {
  for (let i = b.walk.length - 1; i >= 0; i--) {
    const l = b.walk[i]; if (l.y > y + 1.2) continue;
    for (const bx of l.boxes) if (x >= bx[0] - 1 && x <= bx[2] + 1 && z >= bx[1] - 1 && z <= bx[3] + 1) return l.y;
  }
  return null;
}

/** Slab thickness drawn under each level top (view3d/blockout.js) and used for the camera's collision test. */
export const SLAB_T = 1.4;
/** Segment (a -> b, scene coordinates = game y - baseY) against the level slabs (boxes of the walkable levels, SLAB_T thick under the level top, 0.15 m shrunk).
 *  Slabs holding the start point are skipped (the floor / ceiling the target is in). Returns { t: first hit 0..1 (1 = none), levels: Set of the level heights (game y) hit }. */
export function segmentSlabs(b, ax, ay, az, bx, by, bz) {
  const out = { t: 1, levels: new Set() }, dx = bx - ax, dy = by - ay, dz = bz - az, e = 0.15;
  for (const l of b.walk) {
    const y1 = l.y - b.baseY - e, y0 = l.y - b.baseY - SLAB_T + e; if (ay >= y0 && ay <= y1 + e) continue;
    for (const bo of l.boxes) {
      let t0 = 0, t1 = 1; const lo = [bo[0] + e, y0, bo[1] + e], hi = [bo[2] - e, y1, bo[3] - e], o = [ax, ay, az], d = [dx, dy, dz]; let hit = true;
      for (let k = 0; k < 3 && hit; k++) {
        if (Math.abs(d[k]) < 1e-9) { if (o[k] < lo[k] || o[k] > hi[k]) hit = false; continue; }
        let u = (lo[k] - o[k]) / d[k], v = (hi[k] - o[k]) / d[k]; if (u > v) { const w = u; u = v; v = w; }
        t0 = Math.max(t0, u); t1 = Math.min(t1, v); if (t0 > t1) hit = false;
      }
      if (hit) { out.levels.add(l.y); if (t0 < out.t) out.t = t0; }
    }
  }
  return out;
}
