// Stand-in figures for viewers without an ISO: KayKit "Adventurers" (CC0, Kay Lousberg), bundled in public/models (see CREDITS.md).
import * as THREE from 'three';
import { GLTFLoader } from 'three/addons/loaders/GLTFLoader.js';
import { clone } from 'three/addons/utils/SkeletonUtils.js';
import { scriptClass } from '../protocol.js';

const BODY_FOR = {   // roles, not likenesses: sword users, mages, brutes, nimble
  Knight: [1, 3, 7, 13, 14, 15, 22, 24, 31, 25 + 100], Mage: [4, 6, 8, 10, 11, 12, 16, 21, 28, 18],
  Barbarian: [2, 20, 25, 32, 27, 26], Rogue: [5, 9, 17, 19, 29, 30],
};
const bodyOf = (charId) => { for (const [b, ids] of Object.entries(BODY_FOR)) if (ids.includes(charId)) return b; return ['Knight', 'Mage', 'Barbarian', 'Rogue'][charId % 4]; };
const SHOW = { Knight: ['1H_Sword', 'Round_Shield'], Mage: ['2H_Staff'], Barbarian: ['2H_Axe'], Rogue: ['Knife', 'Knife_Offhand'] };
const WEAPON = /Sword|Shield|Staff|Wand|Axe|Knife|Crossbow|Spellbook|Mug|Throwable|Dagger/;
const SCALE = { Knight: 1.0, Mage: 0.94, Barbarian: 1.12, Rogue: 0.97 };

const cache = new Map();
const loader = new GLTFLoader();
const base = import.meta.env.BASE_URL || './';
const loadBody = (b) => { if (!cache.has(b)) cache.set(b, loader.loadAsync(`${base}models/${b}.glb`)); return cache.get(b); };

const ATTACKS = ['1H_Melee_Attack_Slice_Diagonal', '1H_Melee_Attack_Chop', '1H_Melee_Attack_Slice_Horizontal', '1H_Melee_Attack_Stab'];
const LOOPS = new Set(['Idle', 'Running_A', 'Jump_Idle', 'Blocking']);

export class StandIn {
  constructor(object, clips, body) {
    this.object = object; this.body = body; this.scale = SCALE[body] || 1; object.scale.setScalar(this.scale);
    this.mixer = new THREE.AnimationMixer(object); this.actions = {}; this.cur = ''; this.script = -1; this.koDone = false; this.hit = 0; this.speed = 0; this.px = null; this.pz = null;
    for (const c of clips) this.actions[c.name] = this.mixer.clipAction(c);
    this.play('Idle');
  }
  play(name, fade = 0.15, ts = 1) {
    const a = this.actions[name]; if (!a) return;
    if (this.cur === name && LOOPS.has(name)) return;
    const prev = this.actions[this.cur];
    a.reset(); a.setLoop(LOOPS.has(name) ? THREE.LoopRepeat : THREE.LoopOnce, Infinity); a.clampWhenFinished = true; a.timeScale = ts;
    if (prev && prev !== a) a.crossFadeFrom(prev, fade, false);
    a.play(); this.cur = name;
  }
  /** Choose a clip from the stream state (script class + flags + measured speed). */
  update(s, dt) {
    if (this.px != null && dt > 0) this.speed += (Math.hypot(s.x - this.px, s.z - this.pz) / dt - this.speed) * Math.min(1, dt * 8);
    this.px = s.x; this.pz = s.z;
    const cls = scriptClass(s.script), changed = s.script !== this.script; this.script = s.script;
    if (s.ko) { if (!this.koDone) { this.play('Death_A', 0.1); this.koDone = true; } }
    else {
      this.koDone = false;
      if (cls === 'hit') { if (changed) { this.hit ^= 1; this.play(this.hit ? 'Hit_A' : 'Hit_B', 0.05); } }
      else if (cls === 'attack' || cls === 'special') { if (changed) this.play(this.hpHint > 0 || cls === 'special' || (s.script >= 10070 && s.script < 10100) ? '2H_Melee_Attack_Spin' : ATTACKS[s.script % 4], 0.08, 1.4); }
      else if (s.exBurst || s.summon) this.play('Cheer', 0.1);
      else if (s.guard || cls === 'guard' || s.broken && false) this.play('Blocking');
      else if (s.air || s.y > 0.4) this.play('Jump_Idle');
      else if (this.speed > 1.6 || cls === 'run') this.play('Running_A', 0.15, Math.min(1.8, Math.max(.8, this.speed / 4.5)));
      else if (!this.actions[this.cur] || LOOPS.has(this.cur) || this.actions[this.cur].paused || !this.actions[this.cur].isRunning()) this.play('Idle');
    }
    this.hpHint = Math.max(0, (this.hpHint || 0) - dt);
    this.mixer.update(dt);
  }
  dispose() { this.mixer.stopAllAction(); }
}

export async function createStandIn(charId) {
  const body = bodyOf(charId), gltf = await loadBody(body), obj = clone(gltf.scene);
  obj.traverse((n) => {
    if (n.isMesh || n.isSkinnedMesh) { n.frustumCulled = false; if (WEAPON.test(n.name)) n.visible = (SHOW[body] || []).includes(n.name); }
  });
  return new StandIn(obj, gltf.animations, body);
}
export const preloadBodies = (ids) => Promise.all([...new Set(ids.map(bodyOf))].map(loadBody));
