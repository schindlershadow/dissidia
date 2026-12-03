// Objects on the wire (`o`): parsed into frame.ents, interpolated by the session, written back by the replay writer; broken / lethal derivations of the HUD model.
import { fromWireMatch, fromWireTick, toWireTick } from '../src/protocol.js';
import { Session } from '../src/session.js';
let fails = 0; const ok = (c, m) => { if (!c) { fails++; console.log('FAIL', m); } else console.log('ok  ', m); };
const match = fromWireMatch({ id: 'm', mode: 1, stage: 3, fighters: [{ fid: 0, team: 0, owner: 0, char_id: 11, hp_max: 9000, brv_base: 1000 }, { fid: 1, team: 1, owner: 1, char_id: 18, hp_max: 9000, brv_base: 1000 }], players: [{ pid: 0, name: 'a' }, { pid: 1, name: 'b' }] });
const tick = (t, o) => ({ m: 'm', t, f: [0, 1].map((i) => ({ i, x: i * 5, y: 0, z: 0, yaw: 0, s: 1, mo: 65535, mt: 0, hp: 9000, brv: 1000, ex: 0, as: 255, fl: 0, tg: 255 })), o });
const a = fromWireTick(tick(0, [[3, 0, 1, 1476, 2, 1, 1.5, 0, 0.5, 0, 1, 255, 32]]), match, null), b = fromWireTick(tick(1, [[3, 0, 1, 1476, 2, 3, 1.5, 0, 0.5, 0, 1, 255, 32]]), match, a);
ok(a.ents.length === 1 && a.ents[0].kind === 1 && a.ents[0].type === 1476 && a.ents[0].owner === 0 && a.ents[0].id === 3 * 256 + 2, 'object parsed');
ok(fromWireTick(tick(2, undefined), match, b).ents.length === 0, 'absent o = no objects');
const s = new Session(match); s.load([a, b]); const mid = s.sample(a.t + (b.t - a.t) / 2);
ok(Math.abs(mid.ents[0].x - 2) < 0.2, 'object position interpolated (' + mid.ents[0].x.toFixed(2) + ')');
const back = toWireTick(a, match, 'm'); ok(JSON.stringify(back.o) === JSON.stringify(tick(0, [[3, 0, 1, 1476, 2, 1, 1.5, 0, 0.5, 0, 1, 255, 32]]).o), 'replay writer keeps the objects');
const br = fromWireTick({ ...tick(3), f: tick(3).f.map((f) => ({ ...f, brv: 0, fl: 0 })) }, match, b);
ok(br.fighters.every((f) => !f.broken), 'BRV 0 without the break flag is not broken');
ok(fromWireTick({ ...tick(3), f: tick(3).f.map((f) => ({ ...f, fl: 4 })) }, match, b).fighters.every((f) => f.broken), 'the break flag is');
process.exit(fails ? 1 : 0);
