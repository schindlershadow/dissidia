// DEVELOPMENT-TIME survey of the stages' textures, to find light sources (psprecomp/games/dissidia/docs/stage-light-sources.md): every texture of
// map/<name>.gmo and of the stage's separate objects (map/maparc_<name>_*.mpk), with the game's own hash (ge_texture_bound_hash), its bright colour and
// where the parts that use it stand. Reads YOUR disc.
//   DISC=<extracted disc folder> OUT=<dir> node tools/stage_textures.mjs [ids...]   -> OUT/<id>.json, OUT/<id>_<n>.rgba (for a contact sheet)
import fs from 'node:fs'; import path from 'node:path';
import * as THREE from 'three';
import { dhash } from '../src/iso/isofs.js';
import { parseGMO } from '../src/iso/gmo.js';
import { decodeGIM } from '../src/iso/gim.js';
import { STAGE_MAP, buildStageData } from '../src/iso/stagemodel.js';
const { DISC, OUT } = process.env; if (!DISC || !OUT) { console.error('Set DISC=<extracted disc> OUT=<dir>'); process.exit(2); }
fs.mkdirSync(OUT, { recursive: true });
const find = (dir, n) => path.join(dir, fs.readdirSync(dir).find((f) => f.toLowerCase() === n));
const data = find(path.join(DISC, 'PSP_GAME', 'USRDIR'), 'data'), info = fs.readFileSync(find(data, 'package_info.bin')), pkg = fs.openSync(find(data, 'package.bin'), 'r');
const files = new Map(); for (let i = 0, n = info.readUInt32LE(8); i < n; i++) files.set(info.readUInt32LE(16 + i * 12), [info.readUInt32LE(20 + i * 12) * 2048, info.readUInt32LE(24 + i * 12) & 0x0FFFFFFF]);
const get = (name) => { const e = files.get(dhash(name)); if (!e) return null; const b = new Uint8Array(e[1]); fs.readSync(pkg, b, 0, b.length, e[0]); return b; };

/** fnv1a_hash of psp_ge_texture.cpp (its default mode: the whole texture up to 256 KiB) */
const M = (1n << 64n) - 1n, K = 0xFF51AFD7ED558CCDn;
function hash(b) {
  const dv = new DataView(b.buffer, b.byteOffset, b.length), h0 = 0x9E3779B97F4A7C15n ^ BigInt(b.length), l = [0n, 0x1234567n, 0x2345678n, 0x3456789n].map((x) => (h0 + x) & M), mix = (h, w) => { h = ((h ^ w) * K) & M; return h ^ (h >> 32n); };
  let i = 0; for (; i + 32 <= b.length; i += 32) for (let k = 0; k < 4; k++) l[k] = mix(l[k], dv.getBigUint64(i + k * 8, true));
  let h = l[0] ^ ((l[1] * 0x9E3779B1n) & M) ^ ((l[2] * 0xC2B2AE3Dn) & M) ^ ((l[3] * 0x27D4EB2Fn) & M);
  for (; i + 8 <= b.length; i += 8) h = mix(h, dv.getBigUint64(i, true));
  if (i < b.length) { let w = 0n; for (let k = b.length - 1; k >= i; k--) w = (w << 8n) | BigInt(b[k]); h = mix(h, w); }
  h = (h * 0xC4CEB9FE1A85EC53n) & M; return Number((h ^ (h >> 32n)) & 0xFFFFFFFFn);
}
function gimHash(g) {
  const dv = new DataView(g.buffer, g.byteOffset, g.byteLength);
  const block = (s, e, want) => { for (let o = s; o + 16 <= e;) { const t = dv.getUint16(o, true), size = dv.getUint32(o + 4, true); if (!size) return -1; if (t === want) return o; if (t === 2 || t === 3) { const r = block(o + dv.getUint32(o + 12, true), o + size, want); if (r >= 0) return r; } o += size; } return -1; };
  const im = (o) => { const h = o + dv.getUint32(o + 12, true), u = (x) => dv.getUint16(h + x, true), pitch = Math.ceil(Math.ceil(u(8) * u(12) / 8) / u(14)) * u(14), at = h + dv.getUint32(h + 0x30, true); return { w: u(8), h: u(10), raw: g.subarray(at, at + pitch * Math.ceil(u(10) / u(16)) * u(16)) }; };
  const a = im(block(16, g.length, 4)), p = block(16, g.length, 5);
  return (Math.imul(hash(a.raw), 0x9E3779B1) ^ (p >= 0 ? hash(im(p).raw) : 0) ^ (Math.ceil(Math.log2(a.w)) | (Math.ceil(Math.log2(a.h)) << 8))) >>> 0;
}
/** connected parts of a group: [[centre xyz, size xyz], ...], the largest first */
function parts(g) {
  const n = g.pos.length / 3, par = Array.from({ length: n }, (_, i) => i), f = (x) => { while (par[x] !== x) x = par[x] = par[par[x]]; return x; }, at = new Map(), box = new Map();
  for (let i = 0; i < n; i++) { const k = [0, 1, 2].map((a) => Math.round(g.pos[i * 3 + a] * 50)).join(); if (at.has(k)) par[f(i)] = f(at.get(k)); else at.set(k, i); }
  for (let i = 0; i < g.idx.length; i += 3) { par[f(g.idx[i])] = f(g.idx[i + 1]); par[f(g.idx[i + 1])] = f(g.idx[i + 2]); }
  for (const i of g.idx) { const r = f(i); let b = box.get(r); if (!b) box.set(r, b = [1e9, 1e9, 1e9, -1e9, -1e9, -1e9]); for (let a = 0; a < 3; a++) { b[a] = Math.min(b[a], g.pos[i * 3 + a]); b[a + 3] = Math.max(b[a + 3], g.pos[i * 3 + a]); } }
  const q = (x) => Math.round(x * 10) / 10;
  return [...box.values()].map((b) => [[0, 1, 2].map((a) => q((b[a] + b[a + 3]) / 2)), [0, 1, 2].map((a) => q(b[a + 3] - b[a]))]).sort((x, y) => Math.hypot(...y[1]) - Math.hypot(...x[1]));
}
/** a mesh that several bones draw (an object standing in many places): the group once per place; buildStageData keeps only the last */
function copies(c, anchors, g) {
  const at = (name) => { const a = anchors.find((x) => x.bone === name && x.root === g.owner); return a && new THREE.Matrix4().fromArray(a.m); };
  const me = c.bones.find((b) => b.name === g.bone && b.drawPart >= 0), here = me && at(g.bone); if (!here) return [g];
  const back = here.invert(), v = new THREE.Vector3();
  return c.bones.filter((b) => b.drawPart === me.drawPart).map((b) => { const m = at(b.name); if (!m) return null; m.multiply(back); const pos = new Float32Array(g.pos.length); for (let i = 0; i < pos.length; i += 3) v.fromArray(g.pos, i).applyMatrix4(m).toArray(pos, i); return { ...g, bone: b.name, pos }; }).filter(Boolean);
}
function members(mpk) {
  const dv = new DataView(mpk.buffer, mpk.byteOffset, mpk.byteLength), str = (o) => { let s = ''; while (mpk[o]) s += String.fromCharCode(mpk[o++]); return s; };
  return Array.from({ length: dv.getUint32(8, true) }, (_, i) => { const b = 16 + i * 16, o = dv.getUint32(b + 4, true); return [str(dv.getUint32(b, true)), mpk.subarray(o, o + dv.getUint32(b + 8, true))]; });
}
for (const id of process.argv.slice(2).length ? process.argv.slice(2).map(Number) : Object.keys(STAGE_MAP).map(Number)) {
  const name = STAGE_MAP[id], models = [[name, get(`map/${name}.gmo`)]], out = { id, name, anchors: [], textures: [] };
  for (let k = 0; k < 4; k++) { const m = get(`map/maparc_${name}_${k}.mpk`); if (m) for (const [f, b] of members(m)) if (/\.gmo$/i.test(f)) models.push([f, b]); }
  for (const [file, raw] of models) {
    if (!raw) { console.error('stage', id, file, 'is not on the disc'); continue; }
    let c, d; try { c = parseGMO(raw); d = await buildStageData(c, { tagOwner: true }); } catch (e) { console.error('stage', id, file, e.message); continue; }
    if (file === name) out.anchors = d.anchors.map((a) => [a.root, a.bone, ...a.m.slice(12, 15).map((x) => Math.round(x * 10) / 10)]);
    c.textures.forEach((t, ti) => {
      let im; try { im = decodeGIM(t.gim); } catch (e) { return; } if (!im) return;
      const use = d.groups.filter((g) => g.tex === ti).flatMap((g) => copies(c, d.anchors, g)); let vc = [0, 0, 0], vn = 0; for (const g of use) for (let i = 0; i < g.col.length; i += 3) { vn++; for (let a = 0; a < 3; a++) vc[a] += g.col[i + a]; }
      fs.writeFileSync(path.join(OUT, `${id}_${out.textures.length}.rgba`), im.rgba);
      out.textures.push({ file, tex: ti, hash: gimHash(t.gim).toString(16).padStart(8, '0'), w: im.w, h: im.h, vertexColour: vc.map((x) => Math.round(x / Math.max(1, vn) * 100) / 100), uses: use.map((g) => ({ mesh: g.owner + '/' + g.bone, blend: g.alphaFlag, parts: parts(g) })) });
    });
  }
  fs.writeFileSync(path.join(OUT, id + '.json'), JSON.stringify(out)); console.log('stage', id, name, out.textures.length, 'textures');
}
