// The end of a recording (the game's result scenes are cut at the decision), and when an assist is on the stage. No disc needed.
import { Session } from '../src/session.js';
let bad = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) bad++; };
const mk = (n = 2) => ({ id: 'x', fighters: Array.from({ length: n }, (_, i) => ({ charId: i + 1, team: i % 2, maxHp: 9000, name: 'P' + i })), stageId: 0, result: null });
const fr = (i, hp, ev = [], ents = []) => ({ f: i, t: i / 30, ev, ents, fighters: hp.map((h, k) => ({ x: k, y: 0, z: 0, yaw: 0, hp: h, brave: 100, ko: h <= 0, out: false, script: 0, motion: 0, mt: 0 })) });
const run = (n, f) => Array.from({ length: n }, (_, i) => f(i));

{ const s = new Session(mk()); s.load(run(900, (i) => fr(i, [500, i >= 300 ? 0 : 400], i === 300 ? [{ k: 'ko', src: 0, dst: 1 }] : i === 899 ? [{ k: 'end' }] : [])));
  ok(s.decided && s.decided.winner === 0 && Math.abs(s.duration - 13) < 0.1, `cut 3 s after the deciding KO (${s.duration.toFixed(2)} s)`);
  ok(s.eventLog.filter((e) => e.k === 'end').length === 1 && s.eventLog.at(-1).t <= s.duration, 'the end event moved to the new end, once'); }
{ const s = new Session(mk()); s.load(run(900, (i) => fr(i, [500, i >= 300 ? 0 : 400], i === 300 ? [{ k: 'ko', src: 0, dst: 1 }] : i === 420 ? [{ k: 'exBurstEnd', src: 0 }] : [])));
  ok(Math.abs(s.duration - 17) < 0.1, `a burst that kills is shown to its end (${s.duration.toFixed(2)} s)`); }
{ const s = new Session(mk(4)); s.load(run(900, (i) => fr(i, [500, i >= 300 ? 0 : 400, 500, 300], i === 300 ? [{ k: 'ko', src: 0, dst: 1 }] : [])));
  ok(!s.decided && s.duration > 29, 'a KO with a partner still standing cuts nothing'); }
{ const s = new Session(mk()); s.load(run(300, (i) => fr(i, [500, 400]))); ok(!s.decided && s.duration > 9.9, 'no KO (a forfeit): shown whole'); }

{ const live = (mode, back) => { const s = new Session({ ...mk(), mode }, { live: true }); const seen = []; run(900, (i) => fr(i, [500, i >= 300 && !(back && i > 500 && i < 700) ? 0 : 400], i === 300 || (back && i === 700) ? [{ k: 'ko', src: 0, dst: 1 }] : i === 302 ? [{ k: 'snd', kind: 'bgm', on: false, src: -1 }] : i === 899 ? [{ k: 'end' }] : [])).forEach((f) => { s.push(f); seen.push(!!s.decided); }); return [s, seen]; };
  const [a, sa] = live('duel'); ok(sa.indexOf(true) <= 303 && Math.abs(a.duration - 13) < 0.1, `live 1v1: over at the KO (frame ${sa.indexOf(true)}), later frames left out (${a.duration.toFixed(2)} s)`);
  const [b, sb] = live('ffa', true); b.live = false; b.trim(); ok(sb.indexOf(true) === 899 && Math.abs(b.duration - 700 / 30 - 3) < 0.1, `live with fighters in reserve: decided only when the match ends (frame ${sb.indexOf(true)}, ${b.duration.toFixed(2)} s)`); }

const A = (x, script) => ({ kind: 4, slot: 0, gen: 1, owner: 0, type: 18, x, y: 0, z: 0, yaw: 0, scale: 1, state: script & 255, life: script >> 8 });
{ const s = new Session(mk()); s.load(run(600, (i) => fr(i, [500, 400], [], [i < 100 ? A(0, 101) : i < 140 ? A(5 + i / 50, 240) : i < 200 ? A(8, 10041) : i < 206 ? A(8, 101) : A(8.1, 101)])));
  const on = s.frames.filter((f) => f.ents.length).map((f) => f.f), ev = s.eventLog.filter((e) => e.k === 'assist');
  ok(on[0] === 100 && on.at(-1) < 215, `an assist is there from the call until he is done (${on[0]}..${on.at(-1)})`);
  ok(ev.length === 1 && Math.abs(ev[0].t - 100 / 30) < 0.05, `one call event (${ev.map((e) => e.t.toFixed(2))})`);
  const e = s.frames[150].ents[0]; ok(e && e.script === 10041 && e.mt >= 9, 'he plays the move he is in'); }
{ const s = new Session(mk()); s.load(run(100, (i) => fr(i, [500, 400], [], [{ ...A(i, 10041), owner: -1 }]))); ok(s.frames.every((f) => !f.ents.length), 'an assist nobody owns is not drawn'); }
// the winner starts a burst after the KO
{ const F = (i, end) => { const b = i >= 310 && i < end, f = fr(i, [500, i >= 300 ? 0 : 400], i === 300 ? [{ k: 'ko', src: 0, dst: 1 }] : i === 310 ? [{ k: 'exBurst', src: 0, dst: 1 }] : i === end ? [{ k: 'exBurstEnd', src: 0, dst: 1 }] : []); if (b) Object.assign(f.fighters[0], { exBurst: true, script: i < 370 ? 8000 : 8101, mt: i < 370 ? i - 310 : (i - 370) }); return f; };
  const s = new Session(mk()); s.load(run(1500, (i) => F(i, 900))); ok(Math.abs(s.duration - 33) < 0.1, `a burst after the KO is shown to its end (${s.duration.toFixed(2)} s)`);
  const l = new Session({ ...mk(), mode: 'duel' }, { live: true }); let early = false; run(1500, (i) => F(i, 900)).forEach((f, i) => { if (i === 300) f.ev.push({ k: 'snd', kind: 'bgm', on: false }); l.push(f); if (i > 311 && i < 899 && l.decided) early = true; }); ok(!early && l.decided && Math.abs(l.duration - 33) < 0.1, `live too (${l.duration.toFixed(2)} s)`);
  const fs = await import('node:fs'), { finishBurst } = await import('../src/fx/burstfinish.js'), get = async (n) => { const f = new URL(`../public/bursts/${n}.bin`, import.meta.url); if (!fs.existsSync(f)) throw new Error(`public/bursts/${n}.bin is missing: this check needs the site's public folder`); return new Response(fs.readFileSync(f)); };
  const M = () => ({ ...mk(), fighters: mk().fighters.map((f, i) => ({ ...f, charId: i ? 1 : 30 })) }), cut = run(440, (i) => F(i, 900)); cut.at(-1).ev.push({ k: 'end', winner: 0 }); const full = await finishBurst(M(), cut, get), q = new Session(M()); q.load(full);
  const sc = [...new Set(full.map((f) => f.fighters[0].script))]; ok(sc.includes(8102) && sc.includes(8500) && full.at(-1).ev.some((e) => e.k === 'exBurstEnd') && full.every((f, i) => !i || f.f > full[i - 1].f), `a recording that stops in the burst goes on with the recorded one (${sc})`);
  ok(q.decided && q.decided.winner === 0 && full.filter((f) => f.ev.some((e) => e.k === 'end')).length === 1 && full.at(-1).fighters[1].hp === 0, 'and ends once, with the same winner');
  const w = run(900, (i) => fr(i, [500, 400])); ok(await finishBurst(M(), w, get) === w, 'other recordings are left alone'); }
// a burst he starts later, but before the game's own scene would begin
{ const F = (i) => { const f = fr(i, [500, i >= 300 ? 0 : 400], i === 300 ? [{ k: 'ko', src: 0, dst: 1 }, { k: 'snd', kind: 'bgm', on: false }] : i === 420 ? [{ k: 'exBurst', src: 0, dst: 1 }] : i === 840 ? [{ k: 'exBurstEnd', src: 0, dst: 1 }] : []); if (i >= 420 && i < 840) Object.assign(f.fighters[0], { exBurst: true, script: 8101, mt: i - 420 }); return f; };
  const s = new Session(mk()); s.load(run(1500, F)); ok(Math.abs(s.duration - 31) < 0.1, `a burst that starts 4 s after the KO is shown to its end (${s.duration.toFixed(2)} s)`);
  const l = new Session({ ...mk(), mode: 'duel' }, { live: true }); run(1500, F).forEach((f) => l.push(f)); ok(l.decided && Math.abs(l.duration - 31) < 0.1 && l.frames.filter((f) => f.fighters[0].exBurst).length === 420, `live too, with every frame of it (${l.duration.toFixed(2)} s)`); }
// a team loses one fighter to a KO, the other goes on and leaves much later: the KO was not the end
{ const s = new Session(mk(4)); s.load(run(6000, (i) => { const f = fr(i, [500, i >= 1800 ? 0 : 400, 500, 300], i === 1800 ? [{ k: 'ko', src: 0, dst: 1 }] : []); if (i >= 5900) f.fighters[3].out = true; return f; })); ok(!s.decided && s.duration > 199, `a KO long before the last foe left cuts nothing (${s.duration.toFixed(1)} s)`); }
{ const s = new Session(mk()); s.load(run(6000, (i) => { const f = fr(i, [500, i >= 1800 && i < 1950 ? 0 : 400], i === 1800 ? [{ k: 'ko', src: 0, dst: 1 }] : []); if (i >= 5900) f.fighters[1].out = true; return f; })); ok(!s.decided && s.duration > 199, 'nor one after which the next fighter came in'); }
console.log(bad ? bad + ' FAILED' : 'ALL OK'); process.exit(bad ? 1 : 0);
