// Stand-in figures for viewers without an ISO: ORIGINAL procedural low-poly fighters, one per character, built from the data table in standin_data.js by figures.js
// (colour scheme, build, hair / helm, cape / wings / tail, weapon type evoke each fighter; no game art, no ripped or fan models, no third-party assets).
// One vertex-coloured material is shared by every figure, geometry is built once per (character, costume) and shared, an instance is ~10 joint groups.
// StandIn.update({x,y,z,script,ko,air,guard,exBurst,summon}, dt) keeps the old contract (idle / run / jump / guard / attack / hit / KO / cheer poses, weapon swings on attacks).
import * as THREE from 'three';
import { scriptClass } from '../protocol.js';
import { STANDINS, GENERIC } from './standin_data.js';
import { buildTemplate, figureMaterial, HIP } from './figures.js';

const templates = new Map();
function template(charId, costume) {
  const key = charId + ':' + costume; let t = templates.get(key);
  if (!t) { t = buildTemplate(STANDINS[charId] || GENERIC, costume); templates.set(key, t); }
  return t;
}
const ease = (x) => { x = Math.min(1, Math.max(0, x)); return x * x * (3 - 2 * x); };
const ph3 = (u, a, b, c) => (u < 0.3 ? a + (b - a) * ease(u / 0.3) : u < 0.5 ? b + (c - b) * ease((u - 0.3) / 0.2) : c + (a - c) * ease((u - 0.5) / 0.5));
const KEYS = ['legL', 'legR', 'aLx', 'aLz', 'aRx', 'aRz', 'tw', 'lean', 'bob', 'headX', 'rigX', 'rigY', 'wR', 'wL', 'lunge'];
const DUR = { slash: 0.52, stab: 0.5, slam: 0.62, cast: 0.6, quick: 0.42, shoot: 0.4, punch: 0.36, spin: 0.9 };

export class StandIn {
  constructor(tpl, costume) {
    this.tpl = tpl; this.body = tpl.def === STANDINS[0] ? 'generic' : 'procedural'; this.scale = tpl.def.s || 1; this.costume = costume;
    const mat = figureMaterial(), mk = (g) => { const m = new THREE.Mesh(g, mat); m.frustumCulled = false; return m; }, grp = (p, par) => { const g = new THREE.Group(); if (p) g.position.set(...p); if (par) par.add(g); return g; };
    const w = tpl.w, G = tpl.geos, cw = 0.2 * w;
    const object = this.object = new THREE.Group(); object.scale.setScalar(this.scale);
    const rig = this.rig = grp(null, object), hips = this.hips = grp([0, HIP, 0], rig); if (G.hips) hips.add(mk(G.hips));
    const J = this.J = { hips, torso: grp([0, 0, 0], hips) };
    J.legR = grp([-0.1 * w, 0, 0], hips); J.legL = grp([0.1 * w, 0, 0], hips); if (G.legR) J.legR.add(mk(G.legR)); if (G.legL) J.legL.add(mk(G.legL));
    if (G.torso) J.torso.add(mk(G.torso)); J.head = grp([0, 0.85, 0], J.torso); if (G.head) J.head.add(mk(G.head));
    J.armR = grp([-(cw + 0.07), 0.6, 0], J.torso); J.armL = grp([cw + 0.07, 0.6, 0], J.torso); if (G.armR) J.armR.add(mk(G.armR)); if (G.armL) J.armL.add(mk(G.armL));
    J.wR = grp([0, -0.63, 0.05], J.armR); if (G.wR) J.wR.add(mk(G.wR));
    J.wL = grp([0, -0.63, 0.05], J.armL); if (G.wL) J.wL.add(mk(G.wL));
    this.att = tpl.att.filter((a) => a.geo).map((a) => { const g = grp(a.pos, J[a.joint]); g.add(mk(a.geo)); return { g, anim: a.anim, side: a.side, ph: Math.random() * 6 }; });
    this.cur = {}; this.tgt = {}; for (const k of KEYS) this.cur[k] = this.tgt[k] = 0;
    this.t = 0; this.ph = 0; this.script = -1; this.koDone = false; this.koT = 0; this.hitT = 0; this.atk = null; this.speed = 0; this.px = null; this.pz = null; this.hpHint = 0; this.pose = 'idle'; this.air = 0;
    this.apply(0);
  }
  get ready() { return true; }
  /** target pose for the current state; poses are blended (exponential) so state changes never pop */
  target(s, cls, dt) {
    const T = this.tgt, wd = this.tpl.wd, od = this.tpl.od, hasShield = !!this.tpl.def.shield, two = wd.atk === 'shoot' || wd.atk === 'punch';
    for (const k of KEYS) T[k] = 0;
    const br = Math.sin(this.t * 2.2) * 0.03;
    // idle
    T.aRx = wd.arm + br; T.aRz = 0.1; T.aLx = od ? od.arm + br : hasShield ? -0.7 : two ? wd.arm + br : -0.12 + br; T.aLz = 0.1; T.wR = wd.hold - wd.arm; T.wL = od ? od.hold - od.arm : 0; T.lean = 0.02; T.bob = br * 0.5;
    if (two) { T.aRz = T.aLz = -0.2; T.lean = 0.12; T.legL = 0.25; T.legR = -0.25; }
    this.pose = 'idle';
    const run = s.ko ? 0 : (this.speed > 1.6 || cls === 'run') ? Math.min(1.6, Math.max(0.8, this.speed / 4.5)) : 0;
    if (s.ko) { const k = ease(this.koT / 0.5); this.pose = 'ko'; T.rigX = -1.5 * k; T.rigY = 0.12 * k; T.aLz = T.aRz = 0.7 * k; T.aLx = T.aRx = -0.2; T.legL = 0.15 * k; T.legR = -0.15 * k; T.headX = 0.2; return; }
    if (this.atk) {
      const a = this.atk, u = Math.min(1, a.t / a.dur), v = a.v, f = a.kind;
      if (u < 1) {
        this.pose = 'attack';
        if (f === 'spin') { T.tw = u * 12.57; T.aRx = T.aLx = -1.45; T.aRz = T.aLz = 1.3; T.wR = wd.hold - T.aRx + (wd.atk === 'punch' ? 0 : 0.4); T.wL = od ? od.hold - T.aLx : 0; T.legL = 0.4; T.legR = -0.4; T.lean = 0.1; T.bob = Math.sin(u * 3.14) * 0.15; }
        else if (f === 'slash') {
          if (v === 0) { T.aRx = ph3(u, T.aRx, -2.9, -1.0); T.wR += ph3(u, 0, -1.0, 1.1); T.tw = ph3(u, 0, -0.55, 0.7); T.lean = ph3(u, 0.02, -0.1, 0.4); T.aLx = ph3(u, T.aLx, -1.6, -0.5); T.legL = ph3(u, 0, -0.2, 0.5); T.legR = ph3(u, 0, 0.2, -0.4); }
          else if (v === 1) { T.aRx = -1.5; T.aRz = ph3(u, -0.1, -1.5, 0.9); T.tw = ph3(u, 0, 0.95, -0.95); T.wR += ph3(u, 0, 0.3, -0.4); T.lean = 0.2; T.aLx = ph3(u, T.aLx, -1.2, -0.6); T.legL = ph3(u, 0, 0.3, -0.3); T.legR = ph3(u, 0, -0.3, 0.3); }
          else { T.aRx = ph3(u, T.aRx, -1.1, -2.0); T.aRz = ph3(u, -0.1, 0.7, -0.9); T.tw = ph3(u, 0, -0.7, 0.7); T.wR += ph3(u, 0, 0.8, -0.5); T.lean = ph3(u, 0, 0.15, -0.1); T.legL = ph3(u, 0, 0.4, 0.1); T.legR = ph3(u, 0, -0.4, -0.1); }
          if (od) T.aLx = ph3((u + 0.35) % 1, od.arm, -1.0, -1.5);
          T.lunge = ph3(u, 0, -0.08, 0.2);
        } else if (f === 'stab') { T.aRx = ph3(u, T.aRx, -1.0, -1.5); T.wR += ph3(u, 0, -0.1, 1.2); T.aLx = ph3(u, T.aLx, -0.9, -1.3); T.lean = ph3(u, 0, -0.1, 0.35); T.lunge = ph3(u, 0, -0.1, 0.4); T.legL = ph3(u, 0, -0.3, 0.7); T.legR = ph3(u, 0, 0.3, -0.5); }
        else if (f === 'slam') { T.aRx = ph3(u, T.aRx, -2.9, -1.2); T.aLx = ph3(u, T.aLx, -2.5, -1.1); T.wR += ph3(u, 0, -0.5, 1.2); T.lean = ph3(u, 0, -0.1, 0.4); T.tw = ph3(u, 0, 0.3, -0.2); T.legL = ph3(u, 0, 0, 0.4); T.legR = ph3(u, 0, 0, -0.3); }
        else if (f === 'cast') { T.aRx = ph3(u, T.aRx, -1.0, -2.2); T.aLx = ph3(u, T.aLx, -1.0, -2.2); T.aRz = T.aLz = ph3(u, -0.1, 0.5, 0.2); T.wR += ph3(u, 0, -0.6, 0.6); T.wL += ph3(u, 0, -0.6, 0.6); T.headX = -0.2; T.bob = ph3(u, 0, 0, 0.1); T.lean = ph3(u, 0, -0.08, 0.05); }
        else if (f === 'quick') { T.aRx = ph3(u, T.aRx, -0.6, -1.7); T.aLx = ph3((u + 0.5) % 1, T.aLx, -0.6, -1.7); T.tw = ph3(u, 0.4, -0.2, -0.5); T.wR += ph3(u, 0, 0.6, 0); T.wL += ph3((u + 0.5) % 1, 0, 0.6, 0); T.lean = 0.2; T.lunge = ph3(u, 0, 0, 0.25); T.legL = ph3(u, 0, 0.2, 0.5); T.legR = ph3(u, 0, -0.2, -0.4); }
        else if (f === 'shoot') { const r = ph3(u, 0, 0, 0.5); T.aRx = T.aLx = -1.45 - r * 0.3; T.aRz = T.aLz = -0.15; T.wR = T.wL = wd.hold - T.aRx + r * 0.3; T.lean = -0.05 - r * 0.1; T.legL = 0.3; T.legR = -0.3; T.tw = (v - 1) * 0.15; }
        else if (f === 'punch') { const right = v % 2 === 0; T.aRx = right ? ph3(u, T.aRx, -0.4, -1.57) : -1.1; T.aLx = right ? -1.1 : ph3(u, T.aLx, -0.4, -1.57); T.tw = (right ? 1 : -1) * ph3(u, 0, -0.5, 0.5); T.lunge = ph3(u, 0, 0, 0.3); T.lean = 0.18; T.legL = right ? 0.35 : -0.1; T.legR = right ? -0.1 : 0.35; T.wR = 0.7; T.wL = 0.7; }
        return;
      }
    }
    if (this.hitT > 0) { const k = this.hitT / 0.35; this.pose = 'hit'; T.rigX = -0.45 * k; T.aLx = T.aRx = -0.6 * k; T.aLz = T.aRz = 0.4 * k; T.headX = -0.3 * k; T.legL = 0.2; T.legR = -0.2; return; }
    if (s.exBurst || s.summon) { this.pose = 'cheer'; T.aLx = T.aRx = -2.8; T.aLz = T.aRz = 0.3; T.bob = Math.abs(Math.sin(this.t * 6)) * 0.1; T.wR = 0.3; return; }
    if (s.guard || cls === 'guard') { this.pose = 'guard'; T.aLx = T.aRx = -1.35; T.aLz = T.aRz = -0.75; T.lean = 0.12; T.wR = 0.3; T.wL = 0.3; T.legL = 0.25; T.legR = -0.25; return; }
    if (s.air || s.y > 0.4) { this.pose = 'air'; T.legL = -0.7; T.legR = 0.45; T.aLz = T.aRz = 0.9; T.aLx = -0.3; T.aRx = wd.arm * 0.6; T.lean = 0.1; return; }
    if (run) {
      this.pose = 'run'; const sn = Math.sin(this.ph), cs = Math.cos(this.ph);
      T.legR = sn * 0.95; T.legL = -sn * 0.95; T.aLx = sn * 0.85 - 0.1; T.aRx = two ? wd.arm - sn * 0.2 : wd.arm * 0.5 - sn * 0.5; T.aRz = 0.1; T.aLz = 0.1; T.lean = 0.2 * Math.min(1.2, run); T.bob = Math.abs(cs) * 0.07; T.tw = sn * 0.12; if (this.tpl.def.shield || od) T.aLx = od ? od.arm - sn * 0.4 : -0.7;
    }
  }
  apply(dt) {
    const C = this.cur, T = this.tgt, k = dt <= 0 ? 1 : 1 - Math.exp(-dt * (this.pose === 'attack' ? 34 : this.pose === 'hit' ? 30 : 15));
    for (const key of KEYS) C[key] += (T[key] - C[key]) * k;
    const J = this.J;
    this.rig.rotation.x = C.rigX; this.rig.position.set(0, C.rigY, C.lunge); this.hips.position.y = HIP + C.bob;
    J.legL.rotation.x = C.legL; J.legR.rotation.x = C.legR;
    J.torso.rotation.set(C.lean, C.tw, 0); J.head.rotation.x = C.headX - C.lean * 0.5; J.head.rotation.y = -C.tw * 0.4;
    J.armR.rotation.set(C.aRx, 0, -C.aRz); J.armL.rotation.set(C.aLx, 0, C.aLz);   // z: positive = outward on both sides after the sign flip
    J.wR.rotation.x = C.wR; J.wL.rotation.x = C.wL;
    const run = this.pose === 'run' ? 1 : 0, t = this.t;
    for (const a of this.att) {
      const g = a.g;
      if (a.anim === 'cape') { g.rotation.x = 0.1 + run * 0.65 + Math.sin(t * 3 + a.ph) * 0.04 + Math.max(0, C.lean) * 0.4 + (this.pose === 'air' ? 0.5 : 0); g.rotation.z = Math.sin(t * 1.7 + a.ph) * 0.03 + Math.sin(this.ph * 2) * 0.04 * run; }
      else if (a.anim === 'coat') { g.rotation.x = 0.04 + run * 0.4 + Math.sin(t * 3 + a.ph) * 0.03; }
      else if (a.anim === 'skirt') { const sc = 1 + run * 0.08 + Math.sin(this.ph) * 0.04 * run; g.scale.set(sc, 1, sc); g.rotation.x = run * 0.1; }
      else if (a.anim === 'tail') { g.rotation.x = 0.25 + run * 0.7 + Math.sin(t * 5 + a.ph) * 0.1; g.rotation.z = Math.sin(t * 3.1 + a.ph) * 0.12; }
      else if (a.anim === 'sway') { g.rotation.x = 0.04 + run * 0.4 + Math.sin(t * 2.4 + a.ph) * 0.05; g.rotation.z = Math.sin(t * 1.9 + a.ph) * 0.07; }
      else if (a.anim === 'wing') { g.rotation.z = a.side * (Math.sin(t * 3 + a.ph) * 0.1 + (this.pose === 'air' ? 0.35 : 0) + (this.pose === 'attack' ? 0.2 : 0)); g.rotation.y = a.side * 0.2; }
    }
  }
  /** Choose a pose from the stream state (script class + flags + measured speed). */
  update(s, dt) {
    if (this.px != null && dt > 0) this.speed += (Math.hypot(s.x - this.px, s.z - this.pz) / dt - this.speed) * Math.min(1, dt * 8);
    this.px = s.x; this.pz = s.z;
    const cls = scriptClass(s.script), changed = s.script !== this.script; this.script = s.script;
    this.t += dt; this.ph += dt * (6 + this.speed * 1.1);
    if (s.ko) this.koT = this.koDone ? this.koT + dt : 0.0001; else this.koT = 0;
    this.koDone = !!s.ko;
    if (!s.ko) {
      if (cls === 'hit') { if (changed) { this.hitT = 0.35; this.atk = null; } }
      else if (cls === 'attack' || cls === 'special') {
        if (changed) { const f = (cls === 'special' || this.hpHint > 0 || (s.script >= 10070 && s.script < 10100)) ? 'spin' : this.tpl.wd.atk; this.atk = { kind: f, t: 0, dur: DUR[f] || 0.5, v: s.script % 3 }; }
      } else if (cls !== 'attack' && cls !== 'special') { if (this.atk && this.atk.t > this.atk.dur) this.atk = null; }
    } else this.atk = null;
    if (this.atk) this.atk.t += dt; if (this.hitT > 0) this.hitT = Math.max(0, this.hitT - dt);
    this.hpHint = Math.max(0, this.hpHint - dt);
    this.target(s, cls, dt); this.apply(dt);
  }
  dispose() { /* geometries and the material are shared and live for the page's lifetime */ }
}

/** costume: 1 = the character's own palette, 2 / 3 = alternates, 0 = grey manikin */
export async function createStandIn(charId, costume = 1) {
  const c = [0, 1, 2, 3].includes(costume) ? costume : 1;
  return new StandIn(template(charId, c), c);
}
export const preloadBodies = () => Promise.resolve();
export const STANDIN_IDS = Object.keys(STANDINS).map(Number);
/** draw-call / triangle cost of one figure (for tests and the docs) */
export function standInCost(charId, costume = 1) {
  const si = new StandIn(template(charId, costume), costume); let meshes = 0, tris = 0; si.object.traverse((n) => { if (n.isMesh) { meshes++; tris += n.geometry.attributes.position.count / 3; } }); return { meshes, tris };
}
