// A throwing session listener (an effect, the log ...) must not starve the audio player or stall the event cursor (refs #179).   node tests/s14_listeners.mjs
import { Session } from '../src/session.js';
let fail = 0; const ok = (c, m) => { console.log((c ? 'ok ' : 'FAIL ') + m); if (!c) fail++; };
const fighters = [0, 1].map((i) => ({ i, x: 0, y: 0, z: 0, yaw: 0, script: 1, motion: 0, mt: 0, hp: 1000, brv: 1000, ex: 0, assist: 0, flags: 0 }));
const fr = (f, ev) => ({ f, t: f / 30, fighters: fighters.map((x) => ({ ...x })), ev, ents: [] });
const s = new Session({ fighters: [{ team: 0 }, { team: 1 }] });
s.load([fr(0, []), fr(1, [{ k: 'hit', kind: 'hp', src: 0, dst: 1, amount: 5 }, { k: 'snd', kind: 'se', src: 0, cue: 100071 }]), fr(2, [{ k: 'snd', kind: 'bgm', src: -1, cue: 98, on: true, at: 0 }])]);
const got = []; const err = console.error; let logged = 0; console.error = () => { logged++; };
s.on((e) => { if (e.k === 'hit') throw new Error('boom'); }); s.on((e) => got.push(e.kind || e.k));
s.clock = 0; s.cursor = 0; s.tick(0.2); s.tick(0.2);
console.error = err;
ok(got.join() === 'hp,se,bgm', 'later listeners still got every event: ' + got.join());
ok(logged === 1, 'the error was reported once');
ok(s.cursor === 3, 'cursor advanced past the failing event');
process.exit(fail ? 1 : 0);
