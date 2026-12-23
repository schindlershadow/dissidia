// The separate object models of a stage: f_<stage>NNN.gmo inside map/maparc_<stage>_1.mpk, placed at the stage's points (stagelayout.js). Some stand for the map's own part all the time (rocks, crystals), the
// others only play how a part breaks. Which file a point uses: its .fobx type -> objentry id -> file stem (general_archive/main/main.bin, objentry.bin).
import * as THREE from 'three';
import { isoGet, isoHas } from './isofs.js';
import { parseGMO, buildCharacter, poseMotion } from './gmo.js';
import { readStageLayout, mpkMember, parseFinish } from './stagelayout.js';
import { boneWorlds, buildStageData, decodeTextures, placeGroups } from './stagemodel.js';

const MAIN = 'general_archive/main/main.bin';
let stems = null;
async function objStems() {
  if (stems) return stems; const oe = mpkMember(await isoGet(MAIN), 'objentry.bin'), d = new DataView(oe.buffer, oe.byteOffset, oe.byteLength), out = new Map();
  for (let i = 0, n = d.getUint32(4, true); i < n; i++) { const o = 8 + 0x44 * i; let s = ''; for (let k = o + 0x34; k < o + 0x44 && oe[k]; k++) s += String.fromCharCode(oe[k]); out.set(d.getUint16(o, true), s.toLowerCase()); }
  return (stems = out);
}
export const stageFiles = (name) => [`map/${name}.id`, `map/maparc_${name}_1.mpk`];
/** -> { layout, mpk } or null (a saved copy of the disc made before these files were kept) */
export async function loadLayout(name) {
  const [id, arc] = stageFiles(name); if (!isoHas(id) || !isoHas(arc)) return null;
  try { const mpk = await isoGet(arc), ids = await isoGet(id), layout = readStageLayout(name, ids, mpk), fin = layout && mpkMember(mpk, name + '.fin'); if (fin) layout.finish = parseFinish(fin, ids); return layout && { layout, mpk }; } catch (e) { console.warn('stage layout', name, e.message); return null; }
}

/** The break motion of an object model: the first of its 00x / 01x motions that really moves (a one frame one only holds the whole object), and its length in frames */
export function breakMotion(gmo) {
  let best = -1, len = 0;
  gmo.motions.forEach((m, i) => { if (!/^_0[01]\dA/.test(m.name) || len > 2) return; let hi = 0; for (const c of m.curves) hi = Math.max(hi, c.keys[(c.nk - 1) * c.per]); if (hi > len) { best = i; len = hi; } });
  return { motion: len > 2 ? best : -1, len };
}

export class StageObjects {
  /** c = the map's GMO */
  static async load(c, { layout, mpk }) {
    const o = new StageObjects(); o.layout = layout; o.mpk = mpk; o.map = c; o.files = new Map(); o.at = new Map(); const st = isoHas(MAIN) ? await objStems() : new Map(), W = boneWorlds(c), byName = new Map();
    c.bones.forEach((b, i) => { const m = /^INS_(.+)$/.exec(b.name); if (m && !byName.has(m[1])) byName.set(m[1], W[i]); });
    o.always = new Map();
    for (const r of layout.fobx.rows) {
      const m = layout.model(r.point), stem = m.obj >= 0 ? st.get(m.obj) : null, p = layout.points[r.point]; if (!stem || !mpkMember(mpk, stem + '.gmo')) continue;
      o.at.set(r.point, { stem, m: byName.get(p.name) || new THREE.Matrix4().compose(new THREE.Vector3(...p.pos), new THREE.Quaternion().setFromEuler(new THREE.Euler(...p.rot, 'ZYX')), new THREE.Vector3(...p.scale)) });
      if (m.always) { if (!o.always.has(stem)) o.always.set(stem, []); o.always.get(stem).push(r.point); }
    }
    return o;
  }
  /** An object model; it names its pictures but holds none of them: they are the map's own */
  gmo(stem) {
    if (!this.files.has(stem)) {
      const c = parseGMO(mpkMember(this.mpk, stem + '.gmo')), key = (t) => String(t.file || t.name).toLowerCase();
      for (const t of c.textures) if (!t.gim) { const m = this.map.textures.find((q) => q.gim && key(q) === key(t)); if (m) t.gim = m.gim; }
      this.files.set(stem, c);
    }
    return this.files.get(stem);
  }
  /** Puts the models that stand all the time into the stage's own groups (one draw per model material) and takes the map's stand-ins for them out */
  async bake(data, texs) {
    const mine = new Set([...this.always.values()].flat());
    for (const g of data.groups) if (g.own) { const keep = []; const own = []; g.own.forEach((p, i) => { if (!mine.has(p)) { keep.push(g.idx[i * 3], g.idx[i * 3 + 1], g.idx[i * 3 + 2]); own.push(p); } }); if (own.length !== g.own.length) { g.idx = g.idx instanceof Uint32Array ? new Uint32Array(keep) : new Uint16Array(keep); g.own = new Int16Array(own); } }
    for (const [stem, points] of this.always) {
      const c = this.gmo(stem), d = await buildStageData(c), base = texs.length; texs.push(...decodeTextures(c));
      data.groups.push(...placeGroups(d, points.map((point) => ({ point, m: this.at.get(point).m })), base)); data.tris += d.tris * points.length;
    }
    data.groups = data.groups.filter((g) => g.idx.length);
  }
  /** the breaking of one point: { object, len (seconds), pose(seconds) , dispose() } or null */
  breaking(point) {
    const a = this.at.get(point); if (!a) return null; const c = this.gmo(a.stem), { motion, len } = breakMotion(c); if (motion < 0) return null;
    const view = { scene: new THREE.Group() }; buildCharacter(c, view); view.bonesHelper.removeFromParent(); view.bonesHelper.dispose();
    const g = new THREE.Group(); g.add(view.scene); g.matrixAutoUpdate = false; g.matrix.copy(a.m); g.matrixWorldNeedsUpdate = true;
    return { object: g, len: len / 30, pose: (t) => poseMotion(c, view, motion, Math.max(0, Math.min(len, t * 30))), dispose() { g.removeFromParent(); g.traverse((n) => { if (n.isMesh) { n.geometry.dispose(); [n.material].flat().forEach((m) => { if (m.map) m.map.dispose(); m.dispose(); }); } }); } };
  }
}
