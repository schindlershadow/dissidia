// Per-stage blockouts: coarse original layouts (floor levels as boxes, bounds, centre) measured at development time (psprecomp/games/dissidia/tools/stage_blockout.py).
// public/stages/<stage id>.json; a stage without a file keeps the lower-envelope ground heuristic and the round arena.
import * as THREE from 'three';

import { loadBlockout, floorAt, segmentSlabs, SLAB_T } from '../blockout_data.js';
export { loadBlockout, floorAt, segmentSlabs };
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
    const mTop = top.clone(), mSide = side.clone(), mRim = rim.clone(); [mTop, mSide].forEach((m) => { m.transparent = true; }); mSide.side = THREE.DoubleSide; lg.userData.mats = [mTop, mSide, mRim]; lg.userData.base = [1, 1, .8]; lg.userData.fade = 1; lg.userData.show = true;
    // all boxes of a level merged into three draws (top faces, side faces, rim lines): a stage has hundreds of boxes, one mesh each was ~7 draw calls apiece
    const tp = [], tn = [], ti = [], sp = [], sn = [], si = [], ep = [], t = SLAB_T;
    const quad = (P, N, I, a, b, c, d, n) => { const k = P.length / 3; P.push(...a, ...b, ...c, ...d); for (let q = 0; q < 4; q++) N.push(...n); I.push(k, k + 1, k + 2, k, k + 2, k + 3); };
    for (const bx of l.boxes) {
      const key = l.y + ':' + bx.join(','); if (seen.has(key)) continue; seen.add(key);
      const x0 = bx[0], x1 = bx[2], z0 = bx[1], z1 = bx[3], y1 = l.y - b.baseY, y0 = y1 - t;
      quad(tp, tn, ti, [x0, y1, z1], [x1, y1, z1], [x1, y1, z0], [x0, y1, z0], [0, 1, 0]);
      quad(sp, sn, si, [x0, y0, z0], [x1, y0, z0], [x1, y0, z1], [x0, y0, z1], [0, -1, 0]);
      quad(sp, sn, si, [x1, y0, z1], [x1, y0, z0], [x1, y1, z0], [x1, y1, z1], [1, 0, 0]); quad(sp, sn, si, [x0, y0, z0], [x0, y0, z1], [x0, y1, z1], [x0, y1, z0], [-1, 0, 0]);
      quad(sp, sn, si, [x0, y0, z1], [x1, y0, z1], [x1, y1, z1], [x0, y1, z1], [0, 0, 1]); quad(sp, sn, si, [x1, y0, z0], [x0, y0, z0], [x0, y1, z0], [x1, y1, z0], [0, 0, -1]);
      const E = [[x0, y1, z0], [x1, y1, z0], [x1, y1, z0], [x1, y1, z1], [x1, y1, z1], [x0, y1, z1], [x0, y1, z1], [x0, y1, z0], [x0, y0, z0], [x1, y0, z0], [x1, y0, z0], [x1, y0, z1], [x1, y0, z1], [x0, y0, z1], [x0, y0, z1], [x0, y0, z0],
        [x0, y0, z0], [x0, y1, z0], [x1, y0, z0], [x1, y1, z0], [x1, y0, z1], [x1, y1, z1], [x0, y0, z1], [x0, y1, z1]]; for (const v of E) ep.push(...v);
    }
    const geo = (P, N, I) => { const gg = new THREE.BufferGeometry(); gg.setAttribute('position', new THREE.Float32BufferAttribute(P, 3)); if (N) gg.setAttribute('normal', new THREE.Float32BufferAttribute(N, 3)); if (I) gg.setIndex(I); return gg; };
    if (tp.length) { lg.add(new THREE.Mesh(geo(tp, tn, ti), mTop), new THREE.Mesh(geo(sp, sn, si), mSide), new THREE.LineSegments(geo(ep), mRim)); }
  }
  return g;
}

/** Per frame: levels above the action fade out (with hysteresis: they hide 2.5 m above the highest fighter and come back at 1 m, so a jump never makes them flicker),
 *  and each level follows the real floor under the standing fighters (`off`, game metres) so feet stand ON the slab. */
export function updatePlatforms(g, b, top, dt, occl) {
  for (const lg of g.userData.levels) {
    const y = lg.userData.y;
    if (lg.userData.show && y > top + 2.5) lg.userData.show = false; else if (!lg.userData.show && y <= top + 1.0) lg.userData.show = true;
    const target = lg.userData.show ? (occl && occl.has(lg.userData.ly) ? .12 : 1) : 0.07,   // a slab between the camera and a fighter turns translucent (like retail)
       k = 1 - Math.exp(-dt * 4); lg.userData.fade += (target - lg.userData.fade) * k;
    const f = lg.userData.fade, [t, s, r] = lg.userData.mats;
    t.opacity = f; s.opacity = f; r.opacity = f * .8; lg.visible = f > 0.02;
    const off = (b.off && b.off.get(lg.userData.ly)) || 0; lg.position.y += (off - lg.position.y) * (1 - Math.exp(-dt * 3));
  }
}
