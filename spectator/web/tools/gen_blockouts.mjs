// DEVELOPMENT-TIME generator of public/stages/<id>.json from the stage's own walkable geometry: the upward facing triangles of map/<name>.gmo (read from YOUR disc, nothing of the model is stored),
// clustered into floor levels by height, rasterised on a 1 m grid, downsampled to 2 m cells and merged into coarse boxes. Only numbers (boxes, bounds, levels) are written.
//   ISO=<disc> node tools/gen_blockouts.mjs [ids...]   (default: every id of src/stages.js STAGE_MAP)     DUMP=<dir> also writes <id>.grid.json for tools/blockout_sheet.py
import fs from 'node:fs'; import path from 'node:path'; import { fileURLToPath } from 'node:url';
import { isoOpen, isoGet, isoHas } from '../src/iso/isofs.js';
import { parseGMO } from '../src/iso/gmo.js';
import { buildStageData } from '../src/iso/stagemodel.js';
import { STAGE_MAP } from '../src/stages.js';
const here = path.dirname(fileURLToPath(import.meta.url)), out = path.join(here, '..', 'public', 'stages');
if (!process.env.ISO) { console.error('Set ISO=<your disc>'); process.exit(2); }
await isoOpen(await fs.openAsBlob(process.env.ISO));
const ids = process.argv.slice(2).length ? process.argv.slice(2).map(Number) : Object.keys(STAGE_MAP).map(Number);
const CS = 2, UP = 0.75, ROI = JSON.parse(fs.readFileSync(path.join(here, 'roi.json')));   // roi.json: the playfield of each stage as the in-game sweep probe saw it (bounds); floors the probe missed are searched inside it, grown by 30 % + 10 m
for (const id of ids) {
  const name = STAGE_MAP[id]; if (!name || !isoHas(`map/${name}.gmo`)) { console.log('stage', id, 'no map'); continue; }
  const data = await buildStageData(parseGMO(await isoGet(`map/${name}.gmo`)), {});
  const roi = ROI[id], rb = roi ? roi.bounds : null, mx = rb ? (rb[2] - rb[0]) * .3 + 10 : 0, mz = rb ? (rb[3] - rb[1]) * .3 + 10 : 0;
  const tris = []; let minY = 1e9;   // {ax,ay,az,bx,..., area, y}
  for (const g of data.groups) {
    const P = g.pos; for (let i = 1; i < P.length; i += 3) minY = Math.min(minY, P[i]);
    if (g.layer === 'sky') continue;
    for (let i = 0; i < g.idx.length; i += 3) {
      const a = g.idx[i] * 3, b = g.idx[i + 1] * 3, c = g.idx[i + 2] * 3;
      const ux = P[b] - P[a], uy = P[b + 1] - P[a + 1], uz = P[b + 2] - P[a + 2], vx = P[c] - P[a], vy = P[c + 1] - P[a + 1], vz = P[c + 2] - P[a + 2];
      const nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx, len = Math.hypot(nx, ny, nz); if (len < 1e-6) continue;
      if (ny / len < UP) continue;   // upward facing only
      const area = Math.abs(ny) / 2; if (area < 0.05) continue;   // projected area (m2)
      if (rb) { const cx = (P[a] + P[b] + P[c]) / 3, cz = (P[a + 2] + P[b + 2] + P[c + 2]) / 3; if (cx < rb[0] - mx || cx > rb[2] + mx || cz < rb[1] - mz || cz > rb[3] + mz) continue; }
      tris.push([P[a], P[a + 2], P[b], P[b + 2], P[c], P[c + 2], (P[a + 1] + P[b + 1] + P[c + 1]) / 3, area]);
    }
  }
  // levels: repeatedly take the 0.25 m height bin with the most floor area, collect everything within 0.9 m of it
  const levels = []; let rest = tris.slice();
  for (let n = 0; n < 16 && rest.length; n++) {
    const bins = new Map(); for (const t of rest) { const k = Math.round(t[6] * 4); bins.set(k, (bins.get(k) || 0) + t[7]); }
    let bk = 0, bv = -1; for (const [k, v] of bins) { let s = 0; for (let d = -3; d <= 3; d++) s += bins.get(k + d) || 0; if (s > bv) { bv = s; bk = k; } }
    if (bv < 24) break;
    const y0 = bk / 4, mine = [], other = []; for (const t of rest) (Math.abs(t[6] - y0) <= 0.9 ? mine : other).push(t); rest = other;
    let sw = 0, sy = 0; for (const t of mine) { sw += t[7]; sy += t[6] * t[7]; }
    levels.push({ y: sy / sw, tris: mine, area: sw });
  }
  // a level far below the stage's own floor is scenery (clouds, the abyss), far above it is a ceiling / background: keep base - 40 (or roi.ymin: stage 19's cloud decks) .. base + 70 (base = the probe's floor height)
  if (roi && roi.base != null) for (let k = levels.length - 1; k >= 0; k--) if (levels[k].y < (roi.ymin != null ? roi.ymin : roi.base - 40) || levels[k].y > roi.base + 70) levels.splice(k, 1);
  levels.sort((a, b) => a.y - b.y);
  // raster: 1 m cells (centre inside a triangle), then 2 m cells with >= 2 of 4 filled, then boxes by merging equal row runs
  let x0 = 1e9, z0 = 1e9, x1 = -1e9, z1 = -1e9; for (const l of levels) for (const t of l.tris) for (let k = 0; k < 6; k += 2) { x0 = Math.min(x0, t[k]); x1 = Math.max(x1, t[k]); z0 = Math.min(z0, t[k + 1]); z1 = Math.max(z1, t[k + 1]); }
  if (!levels.length) { console.log('stage', id, 'no walkable geometry'); continue; }
  const gx0 = Math.floor(x0 / CS) * CS - CS, gz0 = Math.floor(z0 / CS) * CS - CS, W1 = Math.ceil((x1 - gx0) / 1) + 2, H1 = Math.ceil((z1 - gz0) / 1) + 2;
  const outLevels = [], grids = [];
  for (const l of levels) {
    const g1 = new Uint8Array(W1 * H1);
    for (const t of l.tris) {
      const [ax, az, bx, bz, cx, cz] = t, mnx = Math.min(ax, bx, cx), mxx = Math.max(ax, bx, cx), mnz = Math.min(az, bz, cz), mxz = Math.max(az, bz, cz);
      const i0 = Math.max(0, Math.floor(mnx - gx0)), i1 = Math.min(W1 - 1, Math.floor(mxx - gx0)), j0 = Math.max(0, Math.floor(mnz - gz0)), j1 = Math.min(H1 - 1, Math.floor(mxz - gz0));
      const d = (bz - cz) * (ax - cx) + (cx - bx) * (az - cz); if (Math.abs(d) < 1e-9) continue;
      let any = false;
      for (let j = j0; j <= j1; j++) for (let i = i0; i <= i1; i++) { const px = gx0 + i + .5, pz = gz0 + j + .5; if (rb && (px < rb[0] - mx || px > rb[2] + mx || pz < rb[1] - mz || pz > rb[3] + mz)) continue; const l1 = ((bz - cz) * (px - cx) + (cx - bx) * (pz - cz)) / d, l2 = ((cz - az) * (px - cx) + (ax - cx) * (pz - cz)) / d; if (l1 >= 0 && l2 >= 0 && 1 - l1 - l2 >= 0) { g1[j * W1 + i] = 1; any = true; } }
      if (!any && t[7] > 0.3) { const i = Math.floor((ax + bx + cx) / 3 - gx0), j = Math.floor((az + bz + cz) / 3 - gz0); if (i >= 0 && j >= 0 && i < W1 && j < H1) g1[j * W1 + i] = 1; }   // a thin sliver: its centroid cell
    }
    const W2 = Math.ceil(W1 / CS), H2 = Math.ceil(H1 / CS), g2 = new Uint8Array(W2 * H2);
    for (let j = 0; j < H2; j++) for (let i = 0; i < W2; i++) { let s = 0; for (let b = 0; b < CS; b++) for (let a = 0; a < CS; a++) { const ii = i * CS + a, jj = j * CS + b; if (ii < W1 && jj < H1) s += g1[jj * W1 + ii]; } if (s >= CS * CS / 2) g2[j * W2 + i] = 1; }
    // runs per row, merged vertically
    const boxes = []; let open = new Map();
    for (let j = 0; j <= H2; j++) {
      const runs = []; if (j < H2) for (let i = 0; i < W2;) { if (!g2[j * W2 + i]) { i++; continue; } let k = i; while (k < W2 && g2[j * W2 + k]) k++; runs.push([i, k]); i = k; }
      const next = new Map(); for (const [a, b] of runs) { const key = a + ',' + b, o = open.get(key); next.set(key, o ? { ...o } : { a, b, j0: j }); }
      for (const [key, o] of open) if (!next.has(key)) boxes.push([gx0 + o.a * CS, gz0 + o.j0 * CS, gx0 + o.b * CS, gz0 + j * CS]);
      open = next;
    }
    if (boxes.length) { outLevels.push({ y: Math.round(l.y * 10) / 10, walk: true, boxes }); grids.push({ y: l.y, area: l.area, w: W2, h: H2, g: Array.from(g2) }); }
  }
  let bx0 = 1e9, bz0 = 1e9, bx1 = -1e9, bz1 = -1e9; for (const l of outLevels) for (const b of l.boxes) { bx0 = Math.min(bx0, b[0]); bz0 = Math.min(bz0, b[1]); bx1 = Math.max(bx1, b[2]); bz1 = Math.max(bz1, b[3]); }
  const main = outLevels.reduce((a, b) => (b.boxes.reduce((s, q) => s + (q[2] - q[0]) * (q[3] - q[1]), 0) > a.area ? { l: b, area: b.boxes.reduce((s, q) => s + (q[2] - q[0]) * (q[3] - q[1]), 0) } : a), { l: outLevels[0], area: 0 }).l;
  const oldS = roi || null;
  const nb = outLevels.reduce((s, l) => s + l.boxes.length, 0);
  const json = { id, step: CS, centre: [Math.round((bx0 + bx1) / 2), Math.round((bz0 + bz1) / 2)], radius: Math.round(Math.max(bx1 - bx0, bz1 - bz0) / 2), bounds: [bx0, bz0, bx1, bz1], base: Math.round(main.y * 10) / 10, floor: Math.round(main.y * 10) / 10, pit: Math.round(minY),
    levels: outLevels, start: oldS && oldS.start ? oldS.start : [[Math.round((bx0 + bx1) / 2) - 6.5, main.y, Math.round((bz0 + bz1) / 2)], [Math.round((bx0 + bx1) / 2) + 6.5, main.y, Math.round((bz0 + bz1) / 2)]], src: `upward faces of map/${name}.gmo (tools/gen_blockouts.mjs, development time; numbers only)` };
  fs.writeFileSync(path.join(out, id + '.json'), JSON.stringify(json));
  if (process.env.DUMP) { fs.mkdirSync(process.env.DUMP, { recursive: true }); fs.writeFileSync(path.join(process.env.DUMP, id + '.grid.json'), JSON.stringify({ id, name, gx0, gz0, cs: CS, levels: grids, json })); }
  console.log(`stage ${id} (${name}): ${tris.length} upward tris, ${outLevels.length} levels, ${nb} boxes, bounds ${bx0},${bz0}..${bx1},${bz1}, base ${json.base}`);
}
