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
  for (const l of walk) if (l.ramps && typeof l.ramps === 'string') l.tris = decodeRamps(l.ramps);   // sloped floors: triangles (x y z x3), metres
  return j;
}
function decodeRamps(b64) {
  const bin = typeof atob === 'function' ? atob(b64) : Buffer.from(b64, 'base64').toString('latin1'), u8 = new Uint8Array(bin.length); for (let i = 0; i < bin.length; i++) u8[i] = bin.charCodeAt(i);
  const i16 = new Int16Array(u8.buffer, 0, u8.length >> 1), f = new Float32Array(i16.length); for (let i = 0; i < f.length; i++) f[i] = i16[i] / 10; return f;
}
export { prepare as prepareBlockout };
const inBoxes = (boxes, x, z) => { for (const bx of boxes) if (x >= bx[0] - 1 && x <= bx[2] + 1 && z >= bx[1] - 1 && z <= bx[3] + 1) return true; return false; };
const probeOut = { level: null, h: 0, ghost: false };
/** Walkable floor under (x, z) for a fighter at game height y: the HIGHEST surface at or below the feet (1.2 m of slack: the probe rounds the levels, standing fighters sit up to ~1 m off them) whose boxes (`boxes`: map floors, `ghost`: collision-only floors with no visible surface) / ramp triangles hold the
 *  point (1 m of slack). Flat levels give their height, sloped ones (`tris`) the triangle's height at the point. Result in probeOut: level = the level's y (key of the slab group), h = the surface height; false if none. */
function probe(b, x, y, z) {
  let bh = -1e9, bl = null, gh = false;
  for (let i = b.walk.length - 1; i >= 0; i--) {
    const l = b.walk[i];
    if (l.tris) {   // ramp level: its own heights vary around l.y (a ramp spans several metres)
      const T = l.tris; for (let k = 0; k < T.length; k += 9) {
        const ax = T[k], az = T[k + 2], bx = T[k + 3], bz = T[k + 5], cx = T[k + 6], cz = T[k + 8];
        if (x < Math.min(ax, bx, cx) - 1 || x > Math.max(ax, bx, cx) + 1 || z < Math.min(az, bz, cz) - 1 || z > Math.max(az, bz, cz) + 1) continue;
        const d = (bz - cz) * (ax - cx) + (cx - bx) * (az - cz); if (Math.abs(d) < 1e-9) continue;
        let l1 = ((bz - cz) * (x - cx) + (cx - bx) * (z - cz)) / d, l2 = ((cz - az) * (x - cx) + (ax - cx) * (z - cz)) / d, l3 = 1 - l1 - l2;
        if (l1 < 0 || l2 < 0 || l3 < 0) { l1 = Math.max(0, l1); l2 = Math.max(0, l2); l3 = Math.max(0, l3); const s = l1 + l2 + l3; if (s < 1e-9) continue; l1 /= s; l2 /= s; l3 /= s;   // outside: clamp to the triangle, accepted within 1 m horizontally
          if (Math.hypot(x - (l1 * ax + l2 * bx + l3 * cx), z - (l1 * az + l2 * bz + l3 * cz)) > 1) continue; }
        const h = l1 * T[k + 1] + l2 * T[k + 4] + l3 * T[k + 7]; if (h <= y + 1.2 && h > bh) { bh = h; bl = l.y; gh = false; }
      }
      continue;
    }
    if (l.y > y + 1.2 || l.y <= bh) continue;
    if (inBoxes(l.boxes, x, z)) { bh = l.y; bl = l.y; gh = false; } else if (l.ghost && inBoxes(l.ghost, x, z)) { bh = l.y; bl = l.y; gh = true; }
  }
  probeOut.level = bl; probeOut.h = bh; probeOut.ghost = gh; return bl != null;
}
/** Level (its y, the key of the drawn slab group) of the floor under (x, z) for a fighter at game height y; null = unknown. */
export function floorAt(b, x, y, z) { return probe(b, x, y, z) ? probeOut.level : null; }
/** { level, h, ghost } of the floor under the point (a shared object: read it at once), or null. */
export function floorProbe(b, x, y, z) { return probe(b, x, y, z) ? probeOut : null; }
/** Height of that floor surface (game y; differs from the level's y on a ramp); null = unknown. */
export function floorHeight(b, x, y, z) { return probe(b, x, y, z) ? probeOut.h : null; }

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

/** Nearest grind rail centre line to a point (game coordinates): { d, rail } or null (stages without rails). */
export function nearestRail(b, x, y, z) {
  if (!b.rails || !b.rails.length) return null; let best = null;
  for (const r of b.rails) for (let i = 0; i + 1 < r.pts.length; i++) {
    const A = r.pts[i], B = r.pts[i + 1], ex = B[0] - A[0], ey = B[1] - A[1], ez = B[2] - A[2], l2 = ex * ex + ey * ey + ez * ez;
    const t = l2 > 0 ? Math.max(0, Math.min(1, ((x - A[0]) * ex + (y - A[1]) * ey + (z - A[2]) * ez) / l2)) : 0, d = Math.hypot(x - A[0] - ex * t, y - A[1] - ey * t, z - A[2] - ez * t);
    if (!best || d < best.d) best = { d, rail: r.name };
  }
  return best;
}
