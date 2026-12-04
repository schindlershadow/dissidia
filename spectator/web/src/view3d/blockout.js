// Per-stage blockouts: coarse original layouts (floor levels as boxes, bounds, centre) measured at development time (psprecomp/games/dissidia/tools/stage_blockout.py).
// public/stages/<stage id>.json; a stage without a file keeps the lower-envelope ground heuristic and the round arena.
import * as THREE from 'three';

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
/** Platform meshes (original look: dark crystal slabs with a lit rim) in scene coordinates (y - baseY). */
export function buildPlatforms(b, pal) {
  const g = new THREE.Group(); g.userData.levels = [];
  const top = new THREE.MeshStandardMaterial({ color: new THREE.Color().setHSL(pal.hue / 360, .3, .1), roughness: .7, metalness: .1, emissive: new THREE.Color().setHSL(pal.hue / 360, .45, .05), emissiveIntensity: .6 });
  const side = new THREE.MeshStandardMaterial({ color: new THREE.Color().setHSL(pal.hue / 360, .4, .08), roughness: .8 });
  const rim = new THREE.LineBasicMaterial({ color: new THREE.Color().setHSL(pal.hue / 360, .85, .62), transparent: true, opacity: .8 });
  const lo = b.baseY - 14, seen = new Set();
  for (const l of b.walk) {
    if (l.y < lo) continue; const lg = new THREE.Group(); lg.userData.y = l.y - b.baseY; lg.userData.ly = l.y; g.add(lg); g.userData.levels.push(lg);
    // own materials per level: its opacity fades when the level is above the action (never an instant pop)
    const mTop = top.clone(), mSide = side.clone(), mRim = rim.clone(); [mTop, mSide].forEach((m) => { m.transparent = true; }); lg.userData.mats = [mTop, mSide, mRim]; lg.userData.base = [1, 1, .8]; lg.userData.fade = 1; lg.userData.show = true;
    for (const bx of l.boxes) {
      const key = l.y + ':' + bx.join(','); if (seen.has(key)) continue; seen.add(key);
      const w = bx[2] - bx[0], d = bx[3] - bx[1], t = 1.4, m = new THREE.Mesh(new THREE.BoxGeometry(w, t, d), [mSide, mSide, mTop, mSide, mSide, mSide]);
      m.position.set((bx[0] + bx[2]) / 2, l.y - b.baseY - t / 2, (bx[1] + bx[3]) / 2); lg.add(m);
      const e = new THREE.LineSegments(new THREE.EdgesGeometry(new THREE.BoxGeometry(w, t, d)), mRim); e.position.copy(m.position); lg.add(e);
    }
  }
  return g;
}

/** Per frame: levels above the action fade out (with hysteresis: they hide 2.5 m above the highest fighter and come back at 1 m, so a jump never makes them flicker),
 *  and each level follows the real floor under the standing fighters (`off`, game metres) so feet stand ON the slab. */
export function updatePlatforms(g, b, top, dt) {
  for (const lg of g.userData.levels) {
    const y = lg.userData.y;
    if (lg.userData.show && y > top + 2.5) lg.userData.show = false; else if (!lg.userData.show && y <= top + 1.0) lg.userData.show = true;
    const target = lg.userData.show ? 1 : 0.07, k = 1 - Math.exp(-dt * 4); lg.userData.fade += (target - lg.userData.fade) * k;
    const f = lg.userData.fade, [t, s, r] = lg.userData.mats;
    t.opacity = f; s.opacity = f; r.opacity = f * .8; lg.visible = f > 0.02;
    const off = (b.off && b.off.get(lg.userData.ly)) || 0; lg.position.y += (off - lg.position.y) * (1 - Math.exp(-dt * 3));
  }
}
