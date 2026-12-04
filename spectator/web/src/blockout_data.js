// Blockout data (no three.js): loading and floor lookup. See view3d/blockout.js for the 3D slabs.
const base = import.meta.env.BASE_URL || './';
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
