// Procedural low-poly stand-in figures (original art, no game assets): a per-character DATA TABLE (palette, proportions, hair / helm / outfit, cape / wings / tails, weapon type)
// and a builder that turns one table row into a few merged, vertex-coloured geometries (one mesh per moving joint, one shared material for every figure).
// Geometries are built once per (character, costume) and shared by all instances; an instance is only ~10 small Groups + meshes.
import * as THREE from 'three';
import { mergeGeometries } from 'three/addons/utils/BufferGeometryUtils.js';

// ---------------------------------------------------------------------------------------------------------------- mesh kit
const _m = new THREE.Matrix4(), _q = new THREE.Quaternion(), _e = new THREE.Euler(), _p = new THREE.Vector3(), _s = new THREE.Vector3();
class Part {
  constructor(pal) { this.pal = pal; this.gs = []; }
  col(c) { const v = typeof c === 'string' ? this.pal[c] : c; return new THREE.Color(v === undefined ? 0xff00ff : v); }
  add(g, c, p = [0, 0, 0], r = [0, 0, 0], s = [1, 1, 1]) {
    g = g.index ? g.toNonIndexed() : g; g.deleteAttribute('uv');
    _m.compose(_p.set(...p), _q.setFromEuler(_e.set(...r)), _s.set(...s)); g.applyMatrix4(_m); g.computeVertexNormals();
    const col = this.col(c), n = g.attributes.position.count, a = new Float32Array(n * 3);
    for (let i = 0; i < n; i++) { a[i * 3] = col.r; a[i * 3 + 1] = col.g; a[i * 3 + 2] = col.b; }
    g.setAttribute('color', new THREE.BufferAttribute(a, 3)); this.gs.push(g); return this;
  }
  box(w, h, d, c, p, r, s) { return this.add(new THREE.BoxGeometry(w, h, d), c, p, r, s); }
  cyl(rt, rb, h, seg, c, p, r, s) { return this.add(new THREE.CylinderGeometry(rt, rb, h, seg, 1), c, p, r, s); }
  cone(rad, h, seg, c, p, r, s) { return this.add(new THREE.ConeGeometry(rad, h, seg, 1), c, p, r, s); }
  sph(rad, c, p, r, s, ws = 7, hs = 5) { return this.add(new THREE.SphereGeometry(rad, ws, hs), c, p, r, s); }
  oct(rad, c, p, r, s) { return this.add(new THREE.OctahedronGeometry(rad), c, p, r, s); }
  /** a thin tapered slab hanging down from the origin (cape / sash / hair lock / tail): width top, width bottom, length, thickness */
  slab(wt, wb, len, th, c, p = [0, 0, 0], r = [0, 0, 0]) { const g = new THREE.CylinderGeometry(wt / 1.4142, wb / 1.4142, len, 4, 1); g.rotateY(Math.PI / 4); g.scale(1, 1, th / Math.max(wt, 0.01)); g.translate(0, -len / 2, 0); return this.add(g, c, p, [r[0], 0, r[2]]); }
  get geo() { if (!this.gs.length) return null; const g = mergeGeometries(this.gs, false); for (const x of this.gs) x.dispose(); this.gs = []; g.computeBoundingBox(); g.computeBoundingSphere(); return g; }
}
export const shared = { mat: null };
export function figureMaterial() { return shared.mat || (shared.mat = new THREE.MeshStandardMaterial({ vertexColors: true, roughness: 0.78, metalness: 0.08 })); }

// ---------------------------------------------------------------------------------------------------------------- palettes / costumes
const hsl = (hex, f) => { const c = new THREE.Color(hex), o = {}; c.getHSL(o); f(o); return c.setHSL((o.h + 1) % 1, Math.min(1, Math.max(0, o.s)), Math.min(1, Math.max(0, o.l))).getHex(); };
/** costume 1 = as designed; 2 = main / sub swapped, accent hue-turned; 3 = everything hue-turned the other way, hair changed; 0 = grey manikin */
export function costumePalette(pal, costume) {
  if (costume === 2) { const o = { ...pal, main: pal.sub, sub: pal.main }; o.acc = hsl(pal.acc, (h) => { h.h += 0.5; }); if (pal.cape !== undefined) o.cape = hsl(pal.cape, (h) => { h.h += 0.33; }); if (pal.hair !== undefined) o.hair = hsl(pal.hair, (h) => { h.h += 0.08; h.l = 1 - h.l * 0.6; }); return o; }
  if (costume === 3) { const o = {}; for (const k of Object.keys(pal)) o[k] = (k === 'skin' || k === 'metal' || k === 'blade' || k === 'eye') ? pal[k] : hsl(pal[k], (h) => { h.h -= 0.31; }); return o; }
  if (costume === 0) { const o = {}; for (const k of Object.keys(pal)) o[k] = hsl(pal[k], (h) => { h.s = 0; }); return o; }
  return pal;
}

// ---------------------------------------------------------------------------------------------------------------- weapons (local frame: grip at the origin, the business end along +Y)
// hold = the blade's angle from straight up (towards the front) when idle; atk = animation family
const WEAPONS = {
  sword: { atk: 'slash', hold: 0.45, arm: -0.5, build(P, o) { const L = o.len || 0.95, W = o.wid || 0.1; P.cyl(0.03, 0.03, 0.24, 5, 'grip', [0, -0.02, 0]); P.box(W * 2.2 + 0.06, 0.045, 0.07, o.guard || 'acc', [0, 0.11, 0]); P.box(W, L, 0.03, o.blade || 'blade', [0, 0.12 + L / 2, 0]); P.cone(W * 0.72, 0.2, 4, o.blade || 'blade', [0, 0.12 + L + 0.09, 0], [0, Math.PI / 4, 0], [1, 1, 0.3]); } },
  big: { atk: 'slash', hold: 0.55, arm: -0.35, build(P, o) { const L = o.len || 1.3, W = o.wid || 0.24; P.cyl(0.035, 0.035, 0.34, 5, 'grip', [0, 0, 0]); P.box(W * 0.9, 0.06, 0.1, o.guard || 'acc', [0, 0.17, 0]); P.box(W, L, 0.05, o.blade || 'blade', [0, 0.2 + L / 2, 0]); P.box(W * 0.2, L, 0.07, o.spine || 'acc', [W * 0.4, 0.2 + L / 2, 0]);
      if (o.tip === 'flat') P.box(W, 0.08, 0.05, o.blade || 'blade', [0, 0.2 + L + 0.04, 0]); else if (o.tip === 'jag') { for (let i = 0; i < 4; i++) P.cone(0.05, 0.14, 3, o.blade || 'blade', [-W * 0.55, 0.45 + i * L * 0.22, 0], [0, 0, 1.4]); P.cone(W * 0.7, 0.3, 4, o.blade || 'blade', [0, 0.2 + L + 0.14, 0], [0, Math.PI / 4, 0], [1, 1, 0.3]); } else P.cone(W * 0.72, 0.3, 4, o.blade || 'blade', [0, 0.2 + L + 0.14, 0], [0, Math.PI / 4, 0], [1, 1, 0.3]); } },
  katana: { atk: 'slash', hold: 1.25, arm: -0.4, build(P, o) { const L = o.len || 1.6; P.cyl(0.025, 0.025, 0.3, 5, 'grip', [0, 0, 0]); P.cyl(0.07, 0.07, 0.02, 6, 'acc', [0, 0.16, 0]); P.box(0.04, L, 0.02, o.blade || 'blade', [0, 0.17 + L / 2, 0]); P.cone(0.03, 0.14, 4, o.blade || 'blade', [0, 0.17 + L + 0.07, 0], [0, Math.PI / 4, 0], [1, 1, 0.5]); } },
  gunblade: { atk: 'slash', hold: 1.0, arm: -0.5, build(P, o) { const L = o.len || 0.9; P.box(0.08, 0.26, 0.14, 'grip', [0, 0, 0]); P.box(0.05, 0.1, 0.1, 'acc', [0, -0.05, 0.1]); P.box(0.11, L, 0.04, o.blade || 'blade', [0, 0.13 + L / 2, 0]); P.box(0.05, 0.28, 0.07, 'acc', [0, 0.27, 0.0]); P.cone(0.08, 0.2, 4, o.blade || 'blade', [0, 0.13 + L + 0.09, 0], [0, Math.PI / 4, 0], [1, 1, 0.3]); } },
  spear: { atk: 'stab', hold: 0.25, arm: -0.3, build(P, o) { const L = o.len || 2.1; P.cyl(0.028, 0.028, L, 6, 'grip', [0, L * 0.3, 0]); P.cone(0.08, 0.45, 4, o.blade || 'blade', [0, L * 0.8 + 0.2, 0], [0, Math.PI / 4, 0], [1, 1, 0.45]); P.box(0.34, 0.05, 0.06, 'acc', [0, L * 0.8 - 0.04, 0]); P.cone(0.06, 0.2, 4, 'acc', [-0.17, L * 0.8 - 0.1, 0], [0, 0, 3.4]); P.cone(0.06, 0.2, 4, 'acc', [0.17, L * 0.8 - 0.1, 0], [0, 0, -3.4]); P.cyl(0.04, 0.02, 0.2, 5, 'acc', [0, -L * 0.2, 0]); } },
  staff: { atk: 'slam', hold: 0.08, arm: -0.25, build(P, o) { const L = o.len || 1.6; P.cyl(0.028, 0.034, L, 6, 'grip', [0, L * 0.33, 0]); P.oct(0.11, 'acc', [0, L * 0.33 + L / 2 + 0.1, 0]); P.cone(0.04, 0.2, 4, o.blade || 'metal', [-0.1, L * 0.33 + L / 2 - 0.02, 0], [0, 0, 0.5]); P.cone(0.04, 0.2, 4, o.blade || 'metal', [0.1, L * 0.33 + L / 2 - 0.02, 0], [0, 0, -0.5]); } },
  rod: { atk: 'cast', hold: 0.5, arm: -0.6, build(P, o) { const L = o.len || 0.75; P.cyl(0.022, 0.026, L, 6, 'grip', [0, L * 0.3, 0]); P.oct(o.orb || 0.09, 'acc', [0, L * 0.3 + L / 2 + 0.07, 0]); P.cyl(0.04, 0.04, 0.03, 6, 'metal', [0, L * 0.3 + L / 2 - 0.02, 0]); } },
  orb: { atk: 'cast', hold: 1.2, arm: -0.9, build(P, o) { P.sph(o.orb || 0.13, 'acc', [0, 0.08, 0.04], undefined, undefined, 8, 6); P.cyl(0.05, 0.05, 0.03, 6, 'metal', [0, -0.04, 0]); } },
  dagger: { atk: 'quick', hold: 1.3, arm: -0.7, build(P, o) { const L = o.len || 0.42; P.cyl(0.025, 0.025, 0.14, 5, 'grip', [0, 0, 0]); P.box(0.12, 0.03, 0.05, 'acc', [0, 0.08, 0]); P.box(0.06, L, 0.02, o.blade || 'blade', [0, 0.09 + L / 2, 0]); P.cone(0.042, 0.12, 4, o.blade || 'blade', [0, 0.09 + L + 0.05, 0], [0, Math.PI / 4, 0], [1, 1, 0.3]); } },
  axe: { atk: 'slash', hold: 0.5, arm: -0.4, build(P, o) { const L = o.len || 1.0; P.cyl(0.03, 0.03, L, 5, 'grip', [0, L * 0.3, 0]); P.box(0.34, 0.26, 0.05, o.blade || 'blade', [0.15, L * 0.8, 0]); P.cone(0.1, 0.2, 4, 'acc', [-0.03, L * 0.8 + 0.12, 0]); } },
  gun: { atk: 'shoot', hold: 1.5, arm: -1.35, build(P, o) { const L = o.len || 0.3; P.box(0.06, 0.16, 0.08, 'grip', [0, 0, 0]); P.box(0.065, L, 0.075, o.blade || 'metal', [0, 0.1 + L / 2 - 0.05, 0.02]); P.box(0.04, 0.05, 0.05, 'acc', [0, 0.12, 0.07]); } },
  rifle: { atk: 'shoot', hold: 1.5, arm: -1.2, build(P) { P.box(0.07, 0.3, 0.1, 'grip', [0, 0.02, 0]); P.box(0.07, 0.85, 0.08, 'metal', [0, 0.5, 0]); P.box(0.06, 0.2, 0.12, 'acc', [0, 0.3, -0.07]); P.box(0.05, 0.08, 0.06, 'metal', [0, 0.95, 0.05]); } },
  fist: { atk: 'punch', hold: 0.0, arm: -1.0, build(P, o) { P.sph(0.1, o.blade || 'glove', [0, -0.02, 0.02], undefined, [1.15, 1.1, 1.2]); P.cyl(0.095, 0.085, 0.14, 6, o.cuff || 'acc', [0, 0.1, 0]); if (o.spikes) for (let i = -1; i <= 1; i++) P.cone(0.025, 0.1, 4, 'metal', [i * 0.05, -0.02, 0.13], [Math.PI / 2, 0, 0]); } },
  claw: { atk: 'punch', hold: 0.0, arm: -1.0, build(P, o) { P.sph(0.12, 'skin', [0, -0.02, 0], undefined, [1.1, 1, 1.1]); for (let i = -1; i <= 1; i++) P.cone(0.03, 0.34, 4, o.blade || 'metal', [i * 0.06, -0.15, 0.1], [0.4, 0, 0]); } },
  none: { atk: 'punch', hold: 0, arm: -0.2, build() {} },
};

// ---------------------------------------------------------------------------------------------------------------- hair / headgear
const HAIR = {
  short(H, p, o) { H.sph(0.15, 'hair', [0, 0.05, -0.01], undefined, [1, 0.85, 1.05]); H.box(0.26, 0.05, 0.05, 'hair', [0, 0.09, 0.12]); },
  spiky(H, p, o) { HAIR.short(H, p, o); const n = o.n || 6; for (let i = 0; i < n; i++) { const a = (i / n) * 6.283, up = o.up || 0.2; H.cone(0.06, up + 0.08 * (i % 2), 4, 'hair', [Math.sin(a) * 0.1, 0.17, Math.cos(a) * 0.1 - 0.02], [Math.cos(a) * 0.7, 0, -Math.sin(a) * 0.7]); } },
  bob(H, p, o) { HAIR.short(H, p, o); H.box(0.05, 0.2, 0.26, 'hair', [-0.14, -0.04, -0.02]); H.box(0.05, 0.2, 0.26, 'hair', [0.14, -0.04, -0.02]); H.box(0.28, 0.2, 0.05, 'hair', [0, -0.04, -0.14]); },
  long(H, p, o) { HAIR.short(H, p, o); p.push({ joint: 'head', pos: [0, 0.1, -0.13], anim: 'sway', build: (Q) => { Q.slab(0.28, o.tip || 0.18, o.len || 0.6, 0.08, 'hair', [0, 0, 0]); } }); },
  pony(H, p, o) { HAIR.short(H, p, o); p.push({ joint: 'head', pos: [0, 0.1, -0.14], anim: 'tail', build: (Q) => { Q.slab(0.08, 0.04, o.len || 0.42, 0.07, 'hair', [0, 0, 0], [0.5, Math.PI / 4, 0]); Q.sph(0.05, 'acc', [0, 0, 0]); } }); },
  wild(H, p, o) { HAIR.spiky(H, p, { n: 8, up: 0.3 }); p.push({ joint: 'head', pos: [0, 0.08, -0.12], anim: 'sway', build: (Q) => { Q.slab(0.3, 0.3, o.len || 0.4, 0.1, 'hair', [0, 0, 0]); } }); },
  none() {},
};
const HELM = {
  helm(H, p, o) { H.sph(0.17, o.hc || 'metal', [0, 0.02, 0], undefined, [1, 1.08, 1.05]); H.box(0.22, 0.04, 0.05, 'eye', [0, 0.03, 0.15]); H.box(0.04, 0.12, 0.05, 'eye', [0, -0.03, 0.15]); if (o.plume) H.slab(0.07, 0.1, o.plume, 0.05, 'acc', [0, 0.17, 0.0], [-0.5, Math.PI / 4, 0]); },
  horns(H, p, o) { HELM.helm(H, p, o); for (const s of [-1, 1]) { H.cone(0.06, o.horn || 0.4, 5, o.hornc || 'metal', [s * 0.17, 0.12, 0], [0, 0, -s * 0.9]); H.cone(0.045, (o.horn || 0.4) * 0.5, 5, o.hornc || 'metal', [s * 0.31, 0.27, 0], [0, 0, s * 0.2]); } },
  winged(H, p, o) { if (o.open) { H.sph(0.155, o.hc || 'metal', [0, 0.07, -0.01], undefined, [1, 0.8, 1.05]); } else HELM.helm(H, p, o); for (const s of [-1, 1]) { H.box(0.03, 0.04, 0.22, 'acc', [s * 0.17, 0.08, -0.04], [0.4, 0, 0]); H.cone(0.07, 0.34, 3, o.wc || 'metal', [s * 0.24, 0.17, -0.05], [-0.3, 0, -s * 1.1], [1, 0.4, 1]); } },
  onion(H, p, o) { H.sph(0.17, 'metal', [0, 0.04, 0]); H.sph(0.12, 'acc', [0, 0.2, 0]); H.cone(0.04, 0.15, 5, 'acc', [0, 0.34, 0]); H.box(0.28, 0.04, 0.06, 'acc', [0, 0.06, 0.12]); },
  hat(H, p, o) { H.cyl(0.3, 0.3, 0.025, 8, 'hat', [0, 0.1, 0]); H.cone(0.17, o.h || 0.5, 7, 'hat', [0, 0.1 + (o.h || 0.5) / 2, 0], [-0.15, 0, 0.1]); H.cyl(0.175, 0.175, 0.05, 7, 'acc', [0, 0.14, 0]); },
  crown(H, p, o) { HAIR.long(H, p, o); for (let i = 0; i < 5; i++) { const a = i / 5 * 6.283; H.cone(0.035, 0.14, 4, 'gold', [Math.sin(a) * 0.12, 0.2, Math.cos(a) * 0.12]); } H.cyl(0.13, 0.13, 0.05, 7, 'gold', [0, 0.16, 0]); },
  jester(H, p, o) { H.sph(0.16, 'hc', [0, 0.08, 0], undefined, [1, 0.8, 1.05]); for (const [s, c] of [[-1, 'acc'], [1, 'main']]) { H.cone(0.1, 0.5, 5, c, [s * 0.25, 0.0, 0], [0, 0, s * 2.4]); H.sph(0.045, 'gold', [s * 0.46, -0.16, 0]); } H.cone(0.1, 0.4, 5, 'sub', [0, 0.26, -0.1], [-0.9, 0, 0]); },
  band(H, p, o) { HAIR[o.hair || 'short'](H, p, o); H.box(0.31, 0.06, 0.29, 'acc', [0, 0.06, 0]); p.push({ joint: 'head', pos: [0, 0.05, -0.15], anim: 'tail', build: (Q) => { Q.slab(0.07, 0.04, 0.34, 0.03, 'acc', [0, 0, 0]); } }); },
  bighorns(H, p, o) { H.sph(0.15, 'hair', [0, 0.04, 0], undefined, [1, 0.9, 1.05]); for (const s of [-1, 1]) for (let i = 0; i < 3; i++) H.cone(0.06 - i * 0.012, 0.55 - i * 0.1, 4, o.hornc || 'acc', [s * (0.16 + i * 0.07), 0.12 + i * 0.12, -0.04], [0, 0, -s * (0.5 + i * 0.5)]); },
  antlers(H, p, o) { HELM.helm(H, p, { hc: 'metal' }); for (const s of [-1, 1]) for (let i = 0; i < 4; i++) H.cone(0.045, 0.34 - i * 0.04, 4, 'hornc', [s * (0.14 + i * 0.08), 0.16 + i * 0.15, -0.03], [0, 0, -s * (0.4 + i * 0.12)]); },
  beast(H, p, o) { H.sph(0.18, 'skin', [0, 0.03, 0.01], undefined, [1.05, 1, 1.15]); H.box(0.22, 0.05, 0.06, 'eye', [0, 0.04, 0.17]); H.box(0.16, 0.08, 0.1, 'skin', [0, -0.09, 0.15]); for (const s of [-1, 1]) { H.cone(0.07, 0.5, 5, 'hornc', [s * 0.14, 0.2, -0.03], [-0.4, 0, -s * 0.6]); H.cone(0.04, 0.3, 4, 'hornc', [s * 0.2, 0.0, 0.0], [0, 0, -s * 1.6]); } },
  none() {},
};

// ---------------------------------------------------------------------------------------------------------------- the humanoid
const HIP = 0.915;
/** builds the shared geometries of one character (costume applied through the palette) */
export function buildTemplate(def, costume) {
  const pal = costumePalette({ skin: 0xe8b890, hair: 0x4a3a2a, main: 0x777788, sub: 0x444455, acc: 0xccaa44, metal: 0xb8bec8, blade: 0xe4e8f0, boot: 0x3a3028, glove: 0x3a3028, grip: 0x4a3426, eye: 0x22222a, gold: 0xe0b040, hat: 0x6a2a90, hc: 0xe0d0b0, hornc: 0xc8c0a0, ...def.pal }, costume);
  const w = def.w || 1, att = [], T = new Part(pal), HP = new Part(pal), H = new Part(pal), AR = [new Part(pal), new Part(pal)], LG = [new Part(pal), new Part(pal)], WR = new Part(pal), WL = new Part(pal);
  const o = def.o || {}, sleeve = def.sleeves || 'long', legs = def.legs || 'pants', skin = o.bodySkin || 'skin';
  const chestC = def.chest || 'main', armC = sleeve === 'metal' ? 'metal' : sleeve === 'bare' ? skin : 'main', cw = 0.2 * w;
  // pelvis + belt
  HP.box(0.34 * w, 0.2, 0.22 * w, legs === 'bare' ? skin : 'sub', [0, 0.02, 0]); HP.box(0.36 * w, 0.06, 0.24 * w, def.belt || 'acc', [0, 0.12, 0]);
  // torso: tapered hexagon, shoulders, neck
  T.cyl(cw, cw * 0.72, 0.52, 6, chestC, [0, 0.38, 0], [0, 0, 0], [1, 1, 0.66]);
  if (def.bare) T.box(cw * 1.2, 0.22, 0.04, skin, [0, 0.46, cw * 0.58]);
  T.cyl(0.055, 0.065, 0.1, 5, skin, [0, 0.67, 0]);
  if (def.collar) T.cyl(0.13 * (def.collar === 'fur' ? 1.35 : 1), 0.15 * (def.collar === 'fur' ? 1.4 : 1), def.collar === 'fur' ? 0.14 : 0.1, 7, def.collar === 'fur' ? 0xf4f0e8 : 'acc', [0, 0.66, 0.0]);
  if (def.tabard) { T.box(0.2 * w, 0.62, 0.02, def.tabard, [0, 0.12, cw * 0.66 + 0.01]); T.box(0.2 * w, 0.62, 0.02, def.tabard, [0, 0.12, -cw * 0.66 - 0.01]); }
  if (def.plate) { T.cyl(cw * 1.08, cw * 0.8, 0.34, 6, def.plateC || 'metal', [0, 0.44, 0.02], [0, 0, 0], [1, 1, 0.74]); for (const s of [-1, 1]) T.sph(0.13 * Math.max(1, w * 0.95), def.padC || 'metal', [s * (cw + 0.06), 0.62, 0], undefined, [1, 0.7, 1.05]); }
  if (def.pads === 'spiked') for (const s of [-1, 1]) { T.cone(0.07, 0.3, 4, def.padC || 'metal', [s * (cw + 0.1), 0.78, 0], [0, 0, -s * 0.5]); T.cone(0.05, 0.2, 4, def.padC || 'metal', [s * (cw + 0.2), 0.7, 0.0], [0, 0, -s * 1.1]); }
  if (def.pads === 'one') T.sph(0.15, def.padC || 'metal', [cw + 0.07, 0.64, 0], undefined, [1, 0.7, 1.1]);
  // legs
  for (let i = 0; i < 2; i++) { const L = LG[i], s = i ? 1 : -1, lc = legs === 'bare' ? skin : 'sub', short = legs === 'shorts' || o.shortLeg === i;
    const lw = (def.baggy ? 1.45 : 1) * 0.135;
    L.box(lw * w, 0.46, lw * 1.05 * w, lc, [0, -0.24, 0]); L.box(lw * 0.9 * w, 0.38, lw * w, short ? skin : (legs === 'armor' ? 'metal' : lc), [0, -0.64, 0]);
    if (legs === 'armor') { L.sph(0.08 * w, 'metal', [0, -0.46, 0.05]); }
    L.box(0.12 * w, 0.2, 0.14 * w, 'boot', [0, -0.78, 0.005]); L.box(0.12 * w, 0.07, 0.21 * w, 'boot', [0, -0.88, 0.04]);
    if (def.boots === 'tall') L.box(0.135 * w, 0.3, 0.15 * w, 'boot', [0, -0.66, 0.0]); }
  // arms (index 0 = the weapon arm at -X, 1 = the off arm at +X)
  const wide = def.wideSleeves ? 1.7 : 1;
  for (let i = 0; i < 2; i++) { const A = AR[i], s = i ? 1 : -1, aw = 0.1 * Math.max(0.85, w * 0.9);
    A.box(aw * wide, 0.32, aw * wide, armC, [0, -0.16, 0]); A.box(aw * 0.88 * wide, 0.3, aw * 0.88 * wide, sleeve === 'short' ? skin : armC, [0, -0.45, 0.025]);
    A.sph(0.055 * w, def.glove ? 'glove' : skin, [0, -0.63, 0.04]); if (def.glove) A.cyl(0.06 * w, 0.065 * w, 0.1, 5, 'glove', [0, -0.57, 0.03]);
    if (def.cuffs) A.cyl(0.07 * w, 0.07 * w, 0.05, 5, 'acc', [0, -0.55, 0.03]);
    if (def.pads === 'bracers') A.box(aw * 1.1, 0.14, aw * 1.1, 'metal', [0, -0.5, 0.025]);
  }
  // head
  H.sph(0.135, skin, [0, 0, 0], undefined, [1, 1.12, 1.02], 8, 6); if (o.eyes !== false) for (const s of [-1, 1]) H.box(0.03, 0.03, 0.02, 'eye', [s * 0.05, 0.015, 0.128]);
  if (def.mask) H.box(0.26, 0.1, 0.03, def.mask, [0, -0.03, 0.125]);
  if (def.beard) H.box(0.18, 0.1, 0.1, 'hair', [0, -0.1, 0.07]);
  (HELM[def.helm] || HAIR[def.hair] || HAIR.none)(H, att, { ...(def.ho || {}), ...(def.hair ? { hair: def.hair } : {}) });
  if (def.helm && def.hair && def.helm !== 'band' && HAIR[def.hair] && def.helm !== 'crown') HAIR[def.hair](H, att, def.ho || {});
  // coat / robe / dress skirts (attachments hanging from the hips; they flare when running)
  const sk = def.skirt;
  if (sk) att.push({ joint: 'hips', pos: [0, 0.1, 0], anim: 'skirt', build: (Q) => { const len = sk.len || 0.6, r0 = (sk.r0 || 0.19) * w, r1 = (sk.r1 || 0.26) * w; Q.cyl(r0, r1, len, sk.seg || 7, sk.c || 'main', [0, -len / 2, 0], [0, 0, 0], [1, 1, sk.z || 0.85]); if (sk.trim) Q.cyl(r1 * 1.01, r1 * 1.03, 0.06, sk.seg || 7, sk.trim, [0, -len + 0.03, 0], [0, 0, 0], [1, 1, sk.z || 0.85]); } });
  if (def.coat) att.push({ joint: 'hips', pos: [0, 0.08, 0], anim: 'coat', build: (Q) => { const c = def.coat, len = c.len || 0.8; for (const s of [-1, 1]) Q.slab(0.17 * w, 0.22 * w, len, 0.04, c.c || 'main', [s * 0.1 * w, 0, 0.1]); Q.slab(0.34 * w, 0.46 * w, len * 0.95, 0.04, c.c || 'main', [0, 0, -0.1]); if (c.trim) Q.slab(0.34 * w, 0.46 * w, 0.06, 0.05, c.trim, [0, -len * 0.9, -0.1]); } });
  if (def.cape) { const c = def.cape; att.push({ joint: 'torso', pos: [0, 0.62, -cw * 0.62], anim: 'cape', build: (Q) => { const len = c.len || 0.9; Q.slab((c.w || 0.46) * w, (c.w2 || 0.62) * w, len, 0.03, 'cape', [0, 0, 0], [0, Math.PI / 4, 0]); Q.box(0.5 * w, 0.06, 0.07, c.trim || 'acc', [0, 0.02, 0.02]); if (c.rag) for (let i = -1; i <= 1; i++) Q.cone(0.08, 0.18, 3, 'cape', [i * 0.19 * w, -len - 0.05, 0], [Math.PI, 0, 0]); } }); }
  if (def.wings) { const wg = def.wings; for (const s of [-1, 1]) { if (wg.one && s === -1) continue; att.push({ joint: 'torso', pos: [s * 0.1, 0.55, -0.15], anim: 'wing', side: s, build: (Q) => { const n = wg.n || 4; for (let i = 0; i < n; i++) { const L = (wg.len || 1) * (1 - i * 0.14); Q.cone(0.1 * (wg.fat || 1), L, 4, i % 2 && wg.c2 ? wg.c2 : 'wing', [s * (0.25 + L * 0.42 * Math.cos(0.5 + i * 0.28)), 0.15 + L * 0.4 * Math.sin(0.5 + i * 0.28) - i * 0.12, 0], [0, 0, -s * (1.0 + i * 0.3)], [1, 1, 0.3]); } Q.box(0.08, 0.3, 0.06, 'wing', [s * 0.08, 0.1, 0], [0, 0, 0]); } }); } }
  if (def.tail) { const t = def.tail; att.push({ joint: 'hips', pos: [0, 0.0, -0.12], anim: 'tail', build: (Q) => { Q.slab(t.w || 0.06, 0.03, t.len || 0.6, 0.06, t.c || 'hair', [0, 0, 0], [0.5, Math.PI / 4, 0]); if (t.tip) Q.cone(0.07, 0.15, 4, t.tip, [0, -(t.len || 0.6) - 0.05, 0], [Math.PI, 0, 0]); } }); }
  if (def.scarf) att.push({ joint: 'torso', pos: [0, 0.66, -0.06], anim: 'tail', build: (Q) => { Q.cyl(0.14, 0.15, 0.09, 6, 'acc', [0, 0.03, 0.06]); Q.slab(0.1, 0.14, def.scarf, 0.03, 'acc', [0.07, 0, 0.0], [0.15, Math.PI / 4, 0]); } });
  if (def.tendrils) att.push({ joint: 'torso', pos: [0, 0.55, -0.12], anim: 'sway', build: (Q) => { for (let i = 0; i < def.tendrils; i++) { const a = (i - (def.tendrils - 1) / 2) * 0.5; Q.slab(0.07, 0.015, 0.9 + (i % 2) * 0.3, 0.05, i % 2 ? 'acc' : 'sub', [Math.sin(a) * 0.3, 0 - Math.abs(a) * 0.2, 0], [0, Math.PI / 4, -a * 0.6]); } } });
  if (def.backSwords) att.push({ joint: 'torso', pos: [0, 0.4, -0.2], anim: 'static', build: (Q) => { def.backSwords.forEach((c, i) => { const a = (i - (def.backSwords.length - 1) / 2) * 0.55; Q.box(0.07, 0.9, 0.025, c, [Math.sin(a) * 0.5, 0.15 + Math.abs(a) * 0.05, 0], [0, 0, -a]); Q.box(0.2, 0.04, 0.05, 'gold', [Math.sin(a) * 0.5 - Math.sin(a) * 0.5 * 0, -0.28, 0], [0, 0, -a]); }); } });
  if (def.shield) { const sd = def.shield; AR[1].cyl(sd.r || 0.26, sd.r2 || sd.r || 0.26, 0.05, sd.seg || 7, sd.c || 'metal', [0.0, -0.36, 0.14], [Math.PI / 2, 0, 0], [1, 1, sd.tall || 1.2]); AR[1].cyl((sd.r || 0.26) * 0.45, (sd.r || 0.26) * 0.45, 0.06, 6, sd.c2 || 'acc', [0, -0.36, 0.145], [Math.PI / 2, 0, 0], [1, 1, sd.tall || 1.2]); }
  // weapons
  const wd = WEAPONS[def.weapon && def.weapon.t || 'sword'], od = def.off && !def.off.shield && def.off.t ? WEAPONS[def.off.t] : null;
  wd.build(WR, def.weapon || {}); if (od) od.build(WL, def.off);
  const tpl = { def, wd, od, pal, w, geos: { hips: HP.geo, torso: T.geo, head: H.geo, armR: AR[0].geo, armL: AR[1].geo, legR: LG[0].geo, legL: LG[1].geo, wR: WR.geo, wL: od ? WL.geo : null }, att: att.map((a) => { const Q = new Part(pal); a.build(Q); return { joint: a.joint, pos: a.pos, anim: a.anim, side: a.side || 0, geo: Q.geo }; }) };
  return tpl;
}
export { HIP };
