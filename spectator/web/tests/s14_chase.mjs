// CHASE / CHASE_END in the viewer (refs #179): protocol round trip, ONE log row per chase for old streams that repeat CHASE every 0.2-0.4 s, exact start / end rows for streams with chase_end,
// the Session flag that bounds the speed lines.   node tests/s14_chase.mjs
import { fromWireEvent, toWireEvent } from '../src/protocol.js';
import { Session } from '../src/session.js';
import { LogModel } from '../src/ui/eventlog.js';
let fail = 0; const ok = (c, m) => { console.log((c ? 'ok ' : 'FAIL ') + m); if (!c) fail++; };
const match = { fighters: [{ team: 0, charId: 1 }, { team: 1, charId: 2 }] };
const fighters = [0, 1].map((i) => ({ i, x: i * 5, y: 0, z: 0, yaw: 0, script: 1, motion: 0, mt: 0, hp: 1000, brv: 1000, ex: 0, assist: 0, flags: 0 }));
const fr = (tick, ev) => ({ f: tick, t: tick / 30, fighters: fighters.map((x) => ({ ...x })), ev, ents: [] });
const wire = (k, t, v = 0, a = 0, b = 1) => fromWireEvent({ k, t, a, b, v });
// protocol
const ce = wire('chase_end', 100, 1);
ok(ce && ce.k === 'chaseEnd' && ce.src === 0 && ce.dst === 1 && ce.why === 1, 'chase_end decodes to chaseEnd {src, dst, why}');
const back = toWireEvent({ ...ce, t: 3 }); ok(back && back.k === 'chase_end' && back.a === 0 && back.b === 1 && back.v === 1, 'chaseEnd encodes back to chase_end');
ok(fromWireEvent({ k: 28, t: 5, a: 0, b: 1, v: 0 }).k === 'chaseEnd', 'numeric event id 28 is chase_end');
// old stream: CHASE for one pair every 0.3 s for 3 s, then one 20 s later
const frames = [fr(0, [])]; for (let i = 0; i < 10; i++) frames.push(fr(30 + i * 9, [wire('chase', 30 + i * 9)])); frames.push(fr(700, [wire('chase', 700)])); frames.push(fr(900, []));
{ const s = new Session(match); s.load(frames); const m = new LogModel(match); m.sync(s.eventLog, s.duration);
  const rows = m.entries.filter((e) => e.kind === 'chase'); ok(rows.length === 2, 'old stream: 11 chase events of 2 chases give 2 chase rows (got ' + rows.length + ')');
  ok(m.entries.some((e) => e.kind === 'chaseEnd'), 'old stream: the end is inferred (timeout)');
  ok(!s.chaseEnds, 'old stream: session.chaseEnds stays false (speed lines keep their 1.6 s)'); }
// new stream: start, end, start (same pair), end, start taken over by another attacker
const nf = [fr(0, []), fr(30, [wire('chase', 30)]), fr(120, [wire('chase_end', 120, 0)]), fr(200, [wire('chase', 200)]), fr(260, [wire('chase_end', 260, 1)]), fr(300, [])];
{ const s = new Session(match); s.load(nf); const m = new LogModel(match); m.sync(s.eventLog, s.duration);
  const k = m.entries.filter((e) => e.kind === 'chase' || e.kind === 'chaseEnd').map((e) => e.kind + '@' + e.t.toFixed(1)); ok(k.join() === 'chase@1.0,chaseEnd@4.0,chase@6.7,chaseEnd@8.7', 'new stream: exact start / end rows ' + k.join());
  ok(m.entries.filter((e) => e.kind === 'chaseEnd').every((e) => !e.hit), 'new stream: no inferred "connects" rows');
  ok(s.chaseEnds === true, 'new stream: session.chaseEnds set before the first chase (load scans the replay)'); }
// live: the flag turns on with the first chase_end
{ const s = new Session(match, { live: true }); s.push(nf[0]); s.push(nf[1]); ok(!s.chaseEnds, 'live: unknown before the first end'); s.push(nf[2]); ok(s.chaseEnds, 'live: set by the first chase_end'); }
process.exit(fail ? 1 : 0);
