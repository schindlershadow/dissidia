// CHASE on real stored replays: how many of the (old, loose) chase events does the web's plausibility check keep?  node tests/s7_chase_replay.mjs DIR_WITH_r1.json...
// (the files are GET /api/matches/N/replay of stored matches; read-only copies, no server is touched by this test)
import fs from 'node:fs';
import { parseReplay } from '../src/protocol.js';
import { chasePlausible } from '../src/fx/chase.js';
const dir = process.argv[2] || '/tmp/rp'; let raw = 0, kept = 0, fail = 0;
if (!fs.existsSync(dir)) { console.log('skip: no replay dir', dir); process.exit(0); }
for (const f of fs.readdirSync(dir).filter((x) => /^r\d+\.json$/.test(x)).sort()) {
  const { match, frames } = parseReplay(JSON.parse(fs.readFileSync(`${dir}/${f}`, 'utf8')));
  const session = { frames, clock: 0, indexAt(t) { let lo = 0, hi = frames.length - 1; if (t < frames[0].t) return -1; while (lo < hi) { const m = (lo + hi + 1) >> 1; if (frames[m].t <= t) lo = m; else hi = m - 1; } return lo; } };
  const memo = {}; let r = 0, k = 0;
  for (const fr of frames) for (const e of (fr.ev || [])) if (e.k === 'chase') { r++; session.clock = e.t ?? fr.t; if (chasePlausible(session, match, { ...e, t: e.t ?? fr.t }, memo)) k++; }
  console.log(f, 'chase events', r, 'kept', k); raw += r; kept += k;
}
console.log('total', raw, '->', kept);
if (raw && kept > raw * 0.5) { console.log('FAIL: the check keeps most of the loose events'); fail = 1; }
process.exit(fail);
