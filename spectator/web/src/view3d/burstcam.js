// The game's own EX Burst camera: a bone of the burster's animation is the eye (it looks down -Z, +Y up) and its Z scale is the vertical field of view.
import * as THREE from 'three';
import { CHARS } from '../protocol.js';
import { isoHas } from '../iso/isofs.js';
import { createObjectRig } from '../iso/rigs.js';
import { INTRO_OWN, INTRO_WIDE, INTRO_CLOSE, VICTORY_CAM } from '../banter/lines.js';
const CAM_EVENT = 0x030C, BONES = ['camera_include', 'camera2_include'];
export const GAME_ASPECT = 480 / 272;
const S = new THREE.Vector3();
function boneShot(rig, name, mi, tick) {
  const i = rig.boneIndex(name); if (i < 0) return null; const pos = new THREE.Vector3(), quat = new THREE.Quaternion();
  rig.poseAt(mi, tick / 2)[i].decompose(pos, quat, S); const fov = Math.abs(S.z); return fov > 1.001 && fov < 170 ? { pos, quat, fov } : null;   // (a scale of 1 = the bone is not a camera now)
}
/** the shot a script's animation asks for at timeline tick `tick`, relative to the burster: {pos, quat, fov, preset}, or null (the script uses the normal camera) */
export function burstShot(rig, bank, motion, tick) {
  const tl = bank && bank.timelines.get(motion); if (!tl || !rig.c.motions[motion]) return null;
  let ev = null; for (const e of tl.ranged) if (e.op === CAM_EVENT && e.start <= tick && e.end >= tick) ev = e; if (!ev) return null;
  const k = ev.args[1] === 1 ? 1 : 0, s = boneShot(rig, BONES[k], motion, tick) || boneShot(rig, BONES[1 - k], motion, tick); return s && { ...s, preset: ev.args[0] };
}
/** whether a script's motion brings its own shots */
export const ownShots = (bank, script) => { const tl = bank && bank.timelines.get(bank.map.get(script)); return !!tl && tl.ranged.some((e) => e.op === CAM_EVENT); };
const PROMPT_CAM = 10000, objs = new Map();
/** a character's camera object `d_<code>` ({rig, shot(id) -> {rig, mi, len} or null}); null for who has none */
function loadCamObject(charId) {
  const stem = 'd_' + (CHARS[charId] || [])[1]; if (!isoHas(`obj/${stem}.gmo`) || !isoHas(`obj/${stem}.objx`)) return Promise.resolve(null);
  if (!objs.has(charId)) objs.set(charId, createObjectRig(stem).then((rig) => ({ rig, shot: (id) => { const mi = rig.motionOf(id, -1), m = mi == null ? null : rig.c.motions[mi]; return m ? { rig, mi } : null; } })).catch((e) => { objs.delete(charId); throw e; }));
  return objs.get(charId);
}
/** the camera of a character's button prompts, which bring no shots of their own: animation 10000 of the camera object */
export const loadPromptCam = (charId) => loadCamObject(charId).then((o) => o && o.shot(PROMPT_CAM));
const SPREAD = [.4, .24, .06];   // weights of a frame and of its neighbours 1 and 2 frames away
/** a camera object's shot between the frames the game shows. Its keys are rounded (half floats) and made for whole frames at 30 a second on a 272-line screen; read in between and drawn large the picture trembles.
 *  So the whole frames are taken, evened out over their neighbours (not across a cut) and joined by one smooth curve. */
function smoothShot(c, tick) {
  const m = c.rig.c.motions[c.mi], end = Math.floor(m.end), start = Math.round(m.start), len = end - start, loops = start > 0 && len > 0;
  if (!c.track) {
    const raw = []; for (let f = 0; f <= end; f++) raw.push(boneShot(c.rig, BONES[0], c.mi, f * 2)); if (loops) raw[end] = raw[start];   // (the loop's last frame is its first)
    raw.forEach((s, f) => { const a = raw[f - 1]; if (s && a && a.quat.dot(s.quat) < 0) s.quat.set(-s.quat.x, -s.quat.y, -s.quat.z, -s.quat.w); });
    c.track = { raw, out: [] };
  }
  const { raw, out } = c.track, wrap = (f) => (f < 0 ? 0 : f > end ? (loops ? start + (f - end) % len : end) : f);
  const cut = (a, b) => !a || !b || a.pos.distanceTo(b.pos) > 2 || a.quat.angleTo(b.quat) > .5 || Math.abs(a.fov - b.fov) > 15;
  const mix = (list) => {   // weighted mean of shots; the turns all on the same side
    const o = { pos: new THREE.Vector3(), quat: new THREE.Quaternion(0, 0, 0, 0), fov: 0 }, q0 = list[0][0].quat; let n = 0;
    for (const [s, w] of list) { const g = s.quat.dot(q0) < 0 ? -w : w; n += w; o.pos.addScaledVector(s.pos, w); o.fov += s.fov * w; o.quat.set(o.quat.x + s.quat.x * g, o.quat.y + s.quat.y * g, o.quat.z + s.quat.z * g, o.quat.w + s.quat.w * g); }
    o.pos.multiplyScalar(1 / n); o.fov /= n; o.quat.normalize(); return o;
  };
  /** frame `f` evened out; `f` may lie past the end: the loop goes on */
  const at = (f) => {
    const lap = loops && f > end + 2 ? start + (f - start) % len + len : f; if (lap in out) return out[lap]; const s = raw[wrap(lap)]; if (!s) return (out[lap] = null); const list = [[s, SPREAD[0]]];
    for (const d of [-1, 1]) for (let k = 1, a = s; k <= 2; k++) { const x = raw[wrap(lap + d * k)]; if (cut(a, x)) break; list.push([x, SPREAD[k]]); a = x; }
    return (out[lap] = mix(list));
  };
  const f = loops ? Math.max(0, tick / 2) : Math.min(Math.max(0, tick / 2), end), i = Math.floor(f), t = f - i, p1 = at(i), p2 = at(i + 1); if (!p1) return null;
  if (!t || cut(raw[wrap(i)], raw[wrap(i + 1)])) return { pos: p1.pos.clone(), quat: p1.quat.clone(), fov: p1.fov };
  const p0 = i > 0 && !cut(raw[wrap(i - 1)], raw[wrap(i)]) ? at(i - 1) : p1, p3 = cut(raw[wrap(i + 1)], raw[wrap(i + 2)]) ? p2 : at(i + 2), t2 = t * t, t3 = t2 * t;
  return mix([[p1, 1 - 2.5 * t2 + 1.5 * t3], [p0, -.5 * t + t2 - .5 * t3], [p2, .5 * t + 2 * t2 - 1.5 * t3], [p3, -.5 * t2 + .5 * t3]]);   // (Catmull-Rom)
}
/** the cameras of the battle intro (banter/lines.js names them) */
export const loadIntroCam = (charId) => loadCamObject(charId).then((o) => o && { [INTRO_OWN]: o.shot(INTRO_OWN), [INTRO_WIDE]: o.shot(INTRO_WIDE), [INTRO_CLOSE]: o.shot(INTRO_CLOSE), [VICTORY_CAM]: o.shot(VICTORY_CAM) });
// without the disc, or for a character whose camera object is not on it: the same angles, a little wider, for a fighter 1.8 m tall. [eye, look-at, fov]
const PLAIN = { [INTRO_OWN]: [[-1.7, 1.77, 2.33], [0, 1.3, 0], 30], [INTRO_WIDE]: [[1.9, .35, 2.1], [0, 1, 0], 50], [INTRO_CLOSE]: [[1.35, .85, 1.8], [.05, 1.35, 0], 36], [VICTORY_CAM]: [[.9, 1.5, 3], [0, 1.1, 0], 40] };
/** shot `id` at `tick`, relative to the speaker (he looks along +z): {pos, quat, fov} */
export function introCamShot(cam, id, tick, height = 1.8) {
  const c = cam && cam[id], own = c && smoothShot(c, tick); if (own) return own;
  const [e, l, fov] = PLAIN[id], k = height / 1.8, pos = new THREE.Vector3(...e).multiplyScalar(k);
  return { pos, quat: new THREE.Quaternion().setFromRotationMatrix(new THREE.Matrix4().lookAt(pos, new THREE.Vector3(...l).multiplyScalar(k), new THREE.Vector3(0, 1, 0))), fov };
}
/** its shot `tick` ticks after the prompts began, relative to the middle of the burst's own floor */
export const promptShot = (cam, tick) => boneShot(cam.rig, BONES[0], cam.mi, tick);
/** vertical field of view (degrees) that shows the game's whole picture on a screen of this aspect: unchanged on wide screens, wider on tall ones */
export const fitFov = (fov, aspect) => (aspect >= GAME_ASPECT ? fov : Math.min(150, 2 * Math.atan(Math.tan(fov * Math.PI / 360) * GAME_ASPECT / aspect) * 180 / Math.PI));
/** the camera for moments without an authored shot, and the steady one of reduced motion: both bodies from the side */
export function pairShot(a, b, aspect) {
  const dx = b.x - a.x, dz = b.z - a.z, sep = Math.hypot(dx, dz), side = sep > .3 ? Math.atan2(dz, dx) + Math.PI / 2 : Math.PI, look = new THREE.Vector3().addVectors(a, b).multiplyScalar(.5);
  const d = Math.max(5.5, a.distanceTo(b) * 1.1 + 4) * Math.max(1, 1.2 / aspect); return { look, pos: new THREE.Vector3(look.x + Math.cos(side) * d, look.y + d * .12, look.z + Math.sin(side) * d) };
}
