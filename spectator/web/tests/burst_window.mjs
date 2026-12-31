// An EX Burst start that names fighters who are not there opens no window, and a window whose fighter is gone ends.   node tests/burst_window.mjs
import { Session } from '../src/session.js';
import { fromWireMatch, fromWireEvent, blankState } from '../src/protocol.js';
let bad = 0; const ok = (c, m) => { console.log((c ? 'ok   ' : 'FAIL ') + m); if (!c) bad++; };
const match = fromWireMatch({ id: 1, mode: 0, fighters: [{ fid: 0, char: 13, team: 0 }, { fid: 1, char: 14, team: 1 }] });
const run = (a, b, gone) => {
  const s = new Session(match); let last = null;
  for (let i = 0; i < 1200; i++) {
    const fighters = match.fighters.map((f, k) => ({ ...blankState(f), out: false, x: 60 + k }));
    const f = { t: i / 30, f: i, ents: [], ev: i === 5 ? [fromWireEvent({ k: 'exb_start', a, b, t: i })] : [], fighters: gone && i > 10 ? fighters.slice(0, 1) : fighters };
    s.trackBursts(last, f); last = f;
  }
  return s.bursts;
};
ok(run(9, 1).length === 0 && run(0, 9).length === 0, 'a burst of or on a fighter who is not in the match is ignored');
ok(run(0, 0).length === 0, 'nor one on himself');
ok(run(1, 0, true).every((w) => w.t1 != null && w.t1 < 1), 'the window of a fighter who is gone ends');
const w = run(0, 1); ok(w.length === 1 && w[0].t1 != null, 'a real one opens and ends');
process.exit(bad ? 1 : 0);
