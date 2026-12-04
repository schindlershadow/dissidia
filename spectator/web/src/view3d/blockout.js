// Per-stage blockouts: coarse original layouts (floor levels as boxes, bounds, centre) measured at development time (psprecomp/games/dissidia/tools/stage_blockout.py).
// public/stages/<stage id>.json; a stage without a file keeps the lower-envelope ground heuristic and the round arena.
import * as THREE from 'three';

import { loadBlockout, floorAt, floorProbe, segmentSlabs, SLAB_T } from '../blockout_data.js';
export { loadBlockout, floorAt, floorProbe, segmentSlabs };
/** Slab groups: consecutive levels (low to high) within GROUP_SPAN metres of the group's lowest one share their draw calls and their fade (a stage can have 70 levels / ramps; one group = 2 draws: the slab mesh with vertex colours, the rim + wall lines). */
const GROUP_SPAN = 4.0;
export function groupLevels(b) {
  const groups = []; let cur = null;
  for (const l of b.walk) { if (!cur || l.y - cur.y > GROUP_SPAN) { cur = { y: l.y, levels: [] }; groups.push(cur); } cur.levels.push(l); }
  return groups;
}
/** Platform meshes (original look: dark crystal slabs with a lit rim) in scene coordinates (y - baseY): boxes of the flat levels, triangles of the sloped ones, faint outlines of the big walls; the grind rails are separate (never fade, never block the camera). */
export function buildPlatforms(b, pal) {
  const g = new THREE.Group(); g.userData.levels = [];
  const hsl = (l, sat) => new THREE.Color().setHSL(pal.hue / 360, sat, l), cTop = hsl(.16, .35), cSide = hsl(.08, .4), cRim = hsl(.62, .85), cWall = hsl(.2, .5), cGhost = hsl(.05, .3);   // vertex colours: top faces lighter than sides, wall outlines faint
  const slab = new THREE.MeshStandardMaterial({ color: 0xffffff, vertexColors: true, roughness: .75, metalness: .1, emissive: hsl(.05, .45), emissiveIntensity: .6 });
  const lines = new THREE.LineBasicMaterial({ vertexColors: true, transparent: true, opacity: .8 });
  const seen = new Set(), groups = groupLevels(b), by = b.baseY, t = SLAB_T;
  const quad = (P, N, I, C, col, a, b, c, d, n) => { const k = P.length / 3; P.push(...a, ...b, ...c, ...d); for (let q = 0; q < 4; q++) { N.push(...n); C.push(col.r, col.g, col.b); } I.push(k, k + 1, k + 2, k, k + 2, k + 3); };
  const geo = (P, N, I, C) => { const gg = new THREE.BufferGeometry(); gg.setAttribute('position', new THREE.Float32BufferAttribute(P, 3)); if (N) gg.setAttribute('normal', new THREE.Float32BufferAttribute(N, 3)); if (C) gg.setAttribute('color', new THREE.Float32BufferAttribute(C, 3)); if (I) gg.setIndex(I); return gg; };
  const walls = (b.walls || []).slice(), wallOf = new Map();   // wall -> the group it belongs to: the highest group whose lowest level is at or below the wall's foot (+1.5 m), else the lowest
  for (const w of walls) { let k = 0; for (let i = 0; i < groups.length; i++) if (groups[i].y <= w[4] + 1.5) k = i; (wallOf.get(k) || wallOf.set(k, []).get(k)).push(w); }
  groups.forEach((G, gi) => {
    const lg = new THREE.Group(); lg.userData.y = G.y - by; lg.userData.ly = G.y; lg.userData.lys = G.levels.map((l) => l.y); g.add(lg); g.userData.levels.push(lg);
    // own materials per group: its opacity fades when the group is above the action (never an instant pop)
    const mSlab = slab.clone(), mLines = lines.clone(); mSlab.transparent = true; mSlab.side = THREE.DoubleSide;
    lg.userData.mats = [mSlab, mLines]; lg.userData.fade = 1; lg.userData.show = true;
    // all boxes of a group merged into two draws (slab mesh with vertex colours, rim + wall lines): a stage has hundreds of boxes, one mesh each was ~7 draw calls apiece
    const P = [], N = [], I = [], C = [], LP = [], LC = [];
    const edge = (A, B, col) => { LP.push(A[0], A[1], A[2], B[0], B[1], B[2]); LC.push(col.r, col.g, col.b, col.r, col.g, col.b); };
    for (const l of G.levels) {
      if (!l.ramp) for (const bx of l.boxes) {   // (a ramp level's boxes are only its footprint for the 2D map / camera; its triangles are drawn instead)
        const key = l.y + ':' + bx.join(','); if (seen.has(key)) continue; seen.add(key);
        const x0 = bx[0], x1 = bx[2], z0 = bx[1], z1 = bx[3], y1 = l.y - by, y0 = y1 - t;
        quad(P, N, I, C, cTop, [x0, y1, z1], [x1, y1, z1], [x1, y1, z0], [x0, y1, z0], [0, 1, 0]);
        quad(P, N, I, C, cSide, [x0, y0, z0], [x1, y0, z0], [x1, y0, z1], [x0, y0, z1], [0, -1, 0]);
        quad(P, N, I, C, cSide, [x1, y0, z1], [x1, y0, z0], [x1, y1, z0], [x1, y1, z1], [1, 0, 0]); quad(P, N, I, C, cSide, [x0, y0, z0], [x0, y0, z1], [x0, y1, z1], [x0, y1, z0], [-1, 0, 0]);
        quad(P, N, I, C, cSide, [x0, y0, z1], [x1, y0, z1], [x1, y1, z1], [x0, y1, z1], [0, 0, 1]); quad(P, N, I, C, cSide, [x1, y0, z0], [x0, y0, z0], [x0, y1, z0], [x1, y1, z0], [0, 0, -1]);
        const c = [[x0, y1, z0], [x1, y1, z0], [x1, y1, z1], [x0, y1, z1], [x0, y0, z0], [x1, y0, z0], [x1, y0, z1], [x0, y0, z1]];
        for (let k = 0; k < 4; k++) { edge(c[k], c[(k + 1) % 4], cRim); edge(c[4 + k], c[4 + (k + 1) % 4], cRim); edge(c[k], c[4 + k], cRim); }
      }
      if (l.ghost) for (const bx of l.ghost) { const y1 = l.y - by - 0.02; quad(P, N, I, C, cGhost, [bx[0], y1, bx[3]], [bx[2], y1, bx[3]], [bx[2], y1, bx[1]], [bx[0], y1, bx[1]], [0, 1, 0]); }   // collision-only floor: a dim plate, no sides / rim
      if (l.tris) {   // sloped floor: top triangles (drawn double sided) + their boundary edges as the rim
        const T = l.tris, eds = new Map(), vk = (x, y, z) => Math.round(x * 10) + ',' + Math.round(y * 10) + ',' + Math.round(z * 10);
        for (let k = 0; k < T.length; k += 9) {
          const v = [[T[k], T[k + 1] - by, T[k + 2]], [T[k + 3], T[k + 4] - by, T[k + 5]], [T[k + 6], T[k + 7] - by, T[k + 8]]], i0 = P.length / 3;
          const ux = v[1][0] - v[0][0], uy = v[1][1] - v[0][1], uz = v[1][2] - v[0][2], wx = v[2][0] - v[0][0], wy = v[2][1] - v[0][1], wz = v[2][2] - v[0][2];
          let nx = uy * wz - uz * wy, ny = uz * wx - ux * wz, nz = ux * wy - uy * wx; const nl = Math.hypot(nx, ny, nz) || 1; nx /= nl; ny /= nl; nz /= nl;
          for (const p of v) { P.push(p[0], p[1], p[2]); N.push(nx, ny, nz); C.push(cTop.r, cTop.g, cTop.b); } I.push(i0, i0 + 1, i0 + 2);
          for (let e = 0; e < 3; e++) { const A = v[e], B = v[(e + 1) % 3], ka = vk(A[0], A[1], A[2]), kb = vk(B[0], B[1], B[2]), key = ka < kb ? ka + '|' + kb : kb + '|' + ka, en = eds.get(key); if (en) en.n++; else eds.set(key, { n: 1, A, B }); }
        }
        for (const e of eds.values()) if (e.n === 1) edge(e.A, e.B, cRim);
      }
    }
    for (const w of wallOf.get(gi) || []) {   // faint outline of a wall segment: foot line, top line and the two ends
      const A0 = [w[0], w[4] - by, w[1]], B0 = [w[2], w[4] - by, w[3]], A1 = [w[0], w[5] - by, w[1]], B1 = [w[2], w[5] - by, w[3]];
      edge(A0, B0, cWall); edge(A1, B1, cWall); edge(A0, A1, cWall); edge(B0, B1, cWall);
    }
    if (P.length) lg.add(new THREE.Mesh(geo(P, N, I, C), mSlab)); if (LP.length) lg.add(new THREE.LineSegments(geo(LP, null, null, LC), mLines));
  });
  if (b.rails && b.rails.length) g.add(buildRails(b, pal));
  return g;
}
/** The game's grind rails (map meshes grind*, stage 7 Planet's Core): one merged tube mesh along every centre line, bright and opaque so they read at any distance. */
export function buildRails(b, pal) {
  const P = [], N = [], I = [], SEG = 8, by = b.baseY;
  for (const r of b.rails) {
    const pts = r.pts.map((p) => new THREE.Vector3(p[0], p[1] - by, p[2])); if (pts.length < 2) continue;
    const rad = Math.max(0.16, Math.min(0.4, r.r || 0.2)), ring0 = P.length / 3; let prevN = null;
    pts.forEach((p, i) => {
      const t = (pts[Math.min(i + 1, pts.length - 1)].clone().sub(pts[Math.max(i - 1, 0)])).normalize(); if (!isFinite(t.x)) t.set(0, 1, 0);
      let n = prevN ? prevN.clone().sub(t.clone().multiplyScalar(prevN.dot(t))) : new THREE.Vector3(0, 1, 0).sub(t.clone().multiplyScalar(t.y)); if (n.lengthSq() < 1e-6) n = new THREE.Vector3(1, 0, 0).sub(t.clone().multiplyScalar(t.x)); n.normalize(); prevN = n;
      const bn = new THREE.Vector3().crossVectors(t, n).normalize();
      for (let k = 0; k < SEG; k++) { const a = (k / SEG) * Math.PI * 2, c = Math.cos(a), s = Math.sin(a), nx = n.x * c + bn.x * s, ny = n.y * c + bn.y * s, nz = n.z * c + bn.z * s; P.push(p.x + nx * rad, p.y + ny * rad, p.z + nz * rad); N.push(nx, ny, nz); }
    });
    for (let i = 0; i + 1 < pts.length; i++) for (let k = 0; k < SEG; k++) { const a = ring0 + i * SEG + k, c = ring0 + i * SEG + (k + 1) % SEG, d = ring0 + (i + 1) * SEG + k, e = ring0 + (i + 1) * SEG + (k + 1) % SEG; I.push(a, d, c, c, d, e); }
  }
  const gg = new THREE.BufferGeometry(); gg.setAttribute('position', new THREE.Float32BufferAttribute(P, 3)); gg.setAttribute('normal', new THREE.Float32BufferAttribute(N, 3)); gg.setIndex(I);
  const m = new THREE.Mesh(gg, new THREE.MeshStandardMaterial({ color: new THREE.Color().setHSL(.12, .9, .55), emissive: new THREE.Color().setHSL(.12, .95, .45), emissiveIntensity: .8, roughness: .35, metalness: .3 }));
  m.name = 'grind-rails'; m.frustumCulled = false; m.userData.rails = true; return m;
}

/** Per frame: levels above the action fade out (with hysteresis: they hide 2.5 m above the highest fighter and come back at 1 m, so a jump never makes them flicker),
 *  and each level follows the real floor under the standing fighters (`off`, game metres) so feet stand ON the slab. */
export function updatePlatforms(g, b, top, dt, occl) {
  for (const lg of g.userData.levels) {
    const y = lg.userData.y;
    if (lg.userData.show && y > top + 2.5) lg.userData.show = false; else if (!lg.userData.show && y <= top + 1.0) lg.userData.show = true;
    const hid = occl && lg.userData.lys.some((v) => occl.has(v)), target = lg.userData.show ? (hid ? .12 : 1) : 0.07,   // a slab between the camera and a fighter turns translucent (like retail)
       k = 1 - Math.exp(-dt * 4); lg.userData.fade += (target - lg.userData.fade) * k;
    const f = lg.userData.fade, [m, ln] = lg.userData.mats;
    m.opacity = f; ln.opacity = f * .8; lg.visible = f > 0.02;
    let off = 0, no = 0; if (b.off) for (const v of lg.userData.lys) { const o = b.off.get(v); if (o != null) { off += o; no++; } } off = no ? off / no : 0; lg.position.y += (off - lg.position.y) * (1 - Math.exp(-dt * 3));
  }
}
