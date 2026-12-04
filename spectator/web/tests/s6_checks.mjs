// Spectator-6 unit checks (node only): move-effect table coverage, timing, reduced motion, projectile suppression, EX Burst windows.
import { CHARS } from '../src/protocol.js';
import { PROFILES, recipeForHp, recipeForBrv, MoveFxPlayer, RECIPE_NAMES, stepEnd, EL, accentOf } from '../src/fx/movefx.js';
import { Session } from '../src/session.js';
let fails = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) fails++; };
ok(Object.keys(CHARS).every((id) => PROFILES[id]), 'every character has a move-effect profile (' + Object.keys(CHARS).length + ')');
let hp = 0, brv = 0, bad = 0;
for (const id of Object.keys(CHARS)) {
  for (const t of ['Lightning Strike', 'Ultima', 'Final Heaven', 'Shockwave Pulsar', 'Zzz Unknown Move', '']) { const r = recipeForHp(+id, t, 10071); hp++; if (!r.steps.length || !EL[r.el] || r.steps.some((s) => !(s.d > 0))) bad++; }
  for (const sc of [100, 101, 203, 10000, 10004, 10012, 10043, 10055]) { const r = recipeForBrv(+id, sc); brv++; if (!r.steps.length || !EL[r.el]) bad++; }
}
ok(bad === 0, `${hp} HP and ${brv} BRV recipes resolve with valid steps and elements`);
ok(recipeForHp(31, 'Lightning Strike').kind === 'dashslash' && recipeForHp(31, 'Lightning Strike').el === 'thunder', 'explicit title: Lightning Strike = thunder dash slash');
ok(recipeForHp(16, 'Hell?s Judgement').kind === 'pillar', 'title with a glyph gap still matches (Hell?s Judgement)');
ok(RECIPE_NAMES.every((n) => stepEnd(recipeForHp(31, n).steps) < 60), 'every recipe ends within 2 s of motion');
// player: timing by motion time, reduced motion, projectile suppression, idle = nothing
const match = { fighters: [{ charId: 31 }, { charId: 11 }] };
const mk = (script, mt, ents = []) => ({ t: 1, ents, fighters: [{ x: 0, y: 0, z: 0, yaw: 0, script, mt, target: 1, out: false, ko: false }, { x: 0, y: 0, z: 5, yaw: 3, script: 1, mt: 0, target: 0, out: false, ko: false }] });
const pos = (s) => (i) => s.fighters[i];
let pl = new MoveFxPlayer(match); let s = mk(10071, 0); pl.hpMove({ src: 0, name: 'Lightning Strike' }, s);
pl.frame(mk(1, 0), pos(s)); s = mk(10071, 2); pl.frame(s, pos(s));
const at = (mt, level = 'full', ents) => { const q = new MoveFxPlayer(match); q.hpMove({ src: 0, name: 'Lightning Strike' }, mk(1, 0)); q.frame(mk(1, 0), pos(mk(1, 0))); const x = mk(10071, mt, ents); return q.frame(x, pos(x), level); };
ok(at(2).some((p) => p.k === 'streak'), 'dash streaks at motion frame 2');
ok(at(10).some((p) => p.k === 'arc'), 'slash arc at motion frame 10');
ok(at(80).length === 0, 'nothing after the move ended (motion frame 80)');
ok(at(2, 'calm').every((p) => !['arc', 'streak', 'swirl', 'bolt', 'shards'].includes(p.k)), 'reduced motion: no sweeping primitives');
ok(at(2, 'off').length === 0, 'effects off: nothing');
{ const q = new MoveFxPlayer({ fighters: [{ charId: 11 }, { charId: 31 }] }); const x = mk(10094, 12); q.hpMove({ src: 0, name: 'Ultima' }, mk(1, 0)); q.frame(mk(1, 0), pos(x)); const a = q.frame(x, pos(x)); const b = (() => { const q2 = new MoveFxPlayer({ fighters: [{ charId: 11 }, { charId: 31 }] }); q2.hpMove({ src: 0, name: 'Ultima' }, mk(1, 0)); q2.frame(mk(1, 0), pos(x)); const y = mk(10094, 12, [{ kind: 1, owner: 0 }]); return q2.frame(y, pos(y)); })();
  ok(a.some((p) => p.k === 'pillar') && !b.some((p) => p.k === 'pillar'), 'a move that spawns its own projectile gets no duplicate pillar / beam / burst'); }
ok(accentOf('thunder') === 'bolt' && accentOf('ice') === 'shards' && accentOf('holy') === 'cross' && accentOf('fire') === 'flame' && accentOf('dark') === 'void', 'element bursts: thunder bolt, ice shards, holy cross, fire flame, dark void');
// EX Burst windows: teleport remap, end by event, cinematic ease
const m2 = { fighters: [{ charId: 31, team: 0, hpMax: 9000 }, { charId: 16, team: 1, hpMax: 9000 }], stage: 8 };
const fr = (f, t, a, b, ev = []) => ({ f, t, timer: 0, ents: [], ev, fighters: [{ x: a[0], y: -4, z: a[1], yaw: 0, script: a[2] || 1, motion: -1, mt: 0, hp: 9000, brv: 100, assist: -1, ex: 0 }, { x: b[0], y: -4, z: b[1], yaw: 3, script: b[2] || 1, motion: -1, mt: 0, hp: b[3] ?? 9000, brv: 100, assist: -1, ex: 0 }] });
const se = new Session(m2, {}); se.push(fr(1, 1, [20, 30], [22, 30])); se.push(fr(2, 2, [0, 0, 8000], [0, 0, 700], [{ k: 'exBurst', src: 0, dst: 1 }])); se.push(fr(3, 4, [0, 0, 8102], [0, 0, 550, 8000])); se.push(fr(4, 5, [0, 0, 8500], [0, 0, 700, 7000], [{ k: 'exBurstEnd', src: 0, dst: 1, done: true }])); se.push(fr(5, 6, [20, 30], [22, 30]));
const c = se.sample(3); ok(c.cine && c.cine.a === 0 && c.cine.b === 1, 'burst window open mid burst');
ok(Math.hypot(c.fighters[0].x - 21, c.fighters[0].z - 30) < 4 && Math.abs(c.fighters[0].x - c.fighters[1].x) + Math.abs(c.fighters[0].z - c.fighters[1].z) > 1.4, 'burst pair shown where the fight was, apart from each other');
ok(se.sample(4.9).cine && Math.round(se.sample(4.9).cine.dmg) === 1900, 'damage so far = victim HP lost since the burst began');
ok(se.sample(5.5).cine === null && se.sample(0.5).cine === null, 'no cinematic before the event or after the end event');
console.log(fails ? fails + ' FAILED' : 'ALL PASSED'); process.exit(fails ? 1 : 0);
