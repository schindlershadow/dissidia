// Real character rigs from the viewer's own ISO: GMO model + skeleton animations + the moveset's script -> motion table.
// Everything is decoded in the browser from Blob.slice reads; nothing is uploaded or stored (only kept in memory for the session).
import * as THREE from 'three';
import { ISO, isoHas, isoGet } from './isofs.js';
import { parseGMO, buildCharacter, poseMotion, poseBind } from './gmo.js';
import { charCode, scriptClass, isAttackScript } from '../protocol.js';
import { weaponTimelines, scriptPhases, restParts, visibleBones } from './weaponvis.js';

const COSTUME = ['zako', '1p', '2p', '3p'];   // protocol costume: 0 = manikin, 1..3 outfits
const parsed = new Map();   // key -> Promise<{gmo, map}>

function motionMapOf(objx) {
  const dv = new DataView(objx.buffer, objx.byteOffset, objx.byteLength);
  if (String.fromCharCode(...objx.slice(0, 3)) !== 'ARC') return new Map();
  const n = dv.getUint32(4, true);
  for (let i = 0; i < n; i++) {
    const o = 16 + i * 16, type = dv.getUint32(o, true);
    if (type !== 7) continue;
    const off = dv.getUint32(o + 8, true), size = dv.getUint32(o + 12, true), d = objx.subarray(off, off + size), v = new DataView(d.buffer, d.byteOffset, d.byteLength);
    const cnt = v.getUint32(4, true), map = new Map();
    for (let k = 0; k < cnt; k++) { const script = v.getUint16(8 + 8 * k, true), motion = v.getUint16(10 + 8 * k, true); if (!map.has(script)) map.set(script, motion); }
    return map;
  }
  return new Map();
}
export function rigAvailable(charId, costume = 0) {
  const code = charCode(charId); if (!code || !ISO.index) return false;
  return isoHas(`obj/p_${code}_${COSTUME[costume] ?? '1p'}.gmo`) || isoHas(`obj/p_${code}_1p.gmo`);
}
/** Cecil's Paladin form: the cutscene body mesh driven by the battle model's animations (retargeted by bone name) and weapon timelines */
function paladinData(dk, pal, tl, map, phases) {
  const idx = new Map(pal.bones.map((b, i) => [b.name, i])), re = (i) => idx.get(dk.bones[i] && dk.bones[i].name) ?? -1;
  const gmo = { ...pal, motions: dk.motions.map((m) => (m ? { ...m, binds: m.binds.map((bd) => ({ ...bd, bone: re(bd.bone) })) } : m)) };
  const tl2 = new Map(); for (const [mi, evs] of tl) tl2.set(mi, evs.map((e) => ({ ...e, bone: re(e.bone) })));
  return { gmo, map, tl: tl2, phases, charId: 7 };
}
const HIDE_PARTS = new Set(['z_fo100']);   // cutscene-only overlay parts
function load(charId, costume, assist) {
  const code = charCode(charId); let cs = COSTUME[costume] ?? '1p';
  if (!isoHas(`obj/p_${code}_${cs}.gmo`)) cs = '1p';
  const key = code + cs + (assist ? ':a' : '');
  if (!parsed.has(key)) parsed.set(key, (async () => {
    const gmo = parseGMO(await isoGet(`obj/p_${code}_${cs}.gmo`));
    const objx = isoHas(`obj/p_${code}.objx`) ? await isoGet(`obj/p_${code}.objx`) : null, map = objx ? motionMapOf(objx) : new Map();
    const tl = objx ? weaponTimelines(objx) : new Map(), phases = objx ? scriptPhases(objx) : new Map();   // which weapon parts are drawn (iso/weaponvis.js)
    if (assist && isoHas(`obj/p_${code}_a.objx`)) for (const [script, motion] of motionMapOf(await isoGet(`obj/p_${code}_a.objx`))) map.set(script, motion);   // an assist's own scripts
    const data = { gmo, map, tl, phases, charId };
    if (charId === 7 && !assist && isoHas('obj/p_for100_pal.gmo')) { try { data.pal = paladinData(gmo, parseGMO(await isoGet('obj/p_for100_pal.gmo')), tl, map, phases); } catch (e) { /* Dark Knight only */ } }
    return data;
  })());
  return parsed.get(key);
}

export class IsoRig {
  constructor(data, scene) {
    this.c = data.gmo; this.map = data.map; this.group = new THREE.Group(); this.tl = data.tl || new Map(); this.phases = data.phases || new Map();
    this.view = { scene: this.group, root: null, bones: null };
    buildCharacter(this.c, this.view);
    this.object = this.group; this.charId = data.charId; this.mi = -1; this.fallback = this.find(0);
    this.idle = this.map.get(1) ?? this.map.get(10) ?? 0; this.run = this.map.get(2) ?? this.idle;
    this.loops = new Set([this.idle, this.run]);
    const pm0 = this.view.partMeshes && this.view.partMeshes[0], box = new THREE.Box3().setFromObject(pm0 ? pm0.mesh : this.group); this.height = box.max.y - box.min.y || 1.8;   // the body only: hidden weapon parts must not make a fighter look taller
    this.lastScript = -1; this.rest = restParts(this.c, this.tl, data.charId);
    this.showParts({ script: 1, motion: -1 }, -1, 0);
    if (data.pal) { this.pal = new IsoRig(data.pal); this.group.add(this.pal.group); this.pal.group.visible = false; }
  }
  /** draw only the parts the game draws: rest weapon(s), switched by the playing motion's show / hide events */
  showParts(s, mi, f) {
    const vis = visibleBones(this.rest, this.tl, mi, f, { ex: !!s.exMode, phase: this.phases.get(s.script) || 0 });
    for (const p of this.rest.parts) { const pm = this.view.partMeshes && this.view.partMeshes[p.pi]; if (pm) pm.mesh.visible = vis.has(p.bone) && !HIDE_PARTS.has(p.name); }
  }
  /** Cecil: the Paladin model draws instead of the Dark Knight while the form flag is set */
  formSwap(on) { if (!this.pal) return false; this.pal.group.visible = on; if (this.view.root) this.view.root.visible = !on; return on; }
  find(i) { return this.c.motions[i] ? i : 0; }
  /** the animations the character's attack scripts play (distinct GMO motions), for a figure that shows off */
  attackMotions() { return [...new Set([...this.map].filter(([id, mi]) => isAttackScript(id, true) && this.c.motions[mi] && !this.loops.has(mi)).map(([, mi]) => mi))]; }
  /** frame `f` of GMO motion `mi` (held on its last frame) */
  playMotion(mi, f, exMode = false) {
    if (this.pal) this.formSwap(false);
    const m = this.c.motions[mi], k = Math.min(f, Math.max(1, m.end - m.start)); poseMotion(this.c, this.view, mi, m.start + k);
    this.showParts({ script: this.scriptOf(mi), motion: -1, exMode }, mi, k); this.mi = mi; this.mf = k;
  }
  /** the script that plays GMO motion `mi` (its weapon show / hide events are filtered by that script's phase) */
  scriptOf(mi) { if (!this._so) { this._so = new Map(); for (const [sc, m] of this.map) if (!this._so.has(m)) this._so.set(m, sc); } return this._so.get(mi) ?? 1; }
  /** Pose from the stream's script id and motion time (animation frames). */
  pose(s) {
    if (this.pal && this.formSwap(!!s.form)) { this.pal.pose({ ...s, form: 0 }); this.mi = this.pal.mi; this.mf = this.pal.mf; return; }
    // the stream's motion is a motion ID: the character's motion table (kind 7) gives the GMO animation; the script's own row is the fallback
    let mi = s.motion >= 0 && s.motion !== 65535 && this.map.has(s.motion) ? this.map.get(s.motion) : this.map.get(s.script);
    if (mi != null && !this.c.motions[mi]) mi = null;
    if (mi == null) { const cls = scriptClass(s.script, s.motion != null && s.motion >= 0 && s.motion !== 65535); mi = cls === 'run' ? this.run : this.idle; this.misses = (this.misses || 0) + (cls === 'attack' ? 1 : 0); }
    const m = this.c.motions[mi]; if (!m) { this.showParts(s, -1, 0); return poseBind(this.view); }
    const len = Math.max(1, m.end - m.start), loop = this.loops.has(mi) || scriptClass(s.script) === 'guard' || scriptClass(s.script) === 'air';
    let f = s.mt; f = loop ? f % len : Math.min(f, len);
    poseMotion(this.c, this.view, mi, m.start + f); this.showParts(s, mi, f); this.mi = mi; this.mf = f;   // (what plays: tests / the debug page)
  }
  dispose() {
    this.group.traverse((o) => { if (o.geometry) o.geometry.dispose(); if (o.material) { (Array.isArray(o.material) ? o.material : [o.material]).forEach((mt) => { if (mt.map) mt.map.dispose(); mt.dispose(); }); } });
  }
}
export async function createIsoRig(charId, costume, assist) { return new IsoRig(await load(charId, costume, assist)); }
