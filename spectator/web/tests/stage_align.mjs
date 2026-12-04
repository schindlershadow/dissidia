// Fighters vs the stage's blockout (generated from the stage's own map geometry): the share of standing fighter samples (not airborne / down / KO / out) that stand on a walkable level of the
// right height (the viewer draws the real stage in the same coordinates, so this is the alignment of the picture).   node tests/stage_align.mjs <replay.json>...   (no ISO needed)
// Each file may be a replay export ({match, frames}) as written by GET /api/matches/N/replay.
import fs from 'node:fs';
import { parseReplay } from '../src/protocol.js';
import { STAGE_MAP } from '../src/stages.js';
const base = new URL('../public/stages/', import.meta.url);
function floorAt(b, x, y, z) {
  for (let i = b.walk.length - 1; i >= 0; i--) { const l = b.walk[i]; if (l.y > y + 1.2) continue; for (const bx of l.boxes) if (x >= bx[0] - 1 && x <= bx[2] + 1 && z >= bx[1] - 1 && z <= bx[3] + 1) return l.y; }
  return null;
}
let bad = 0;
for (const f of process.argv.slice(2)) {
  const pm = parseReplay(JSON.parse(fs.readFileSync(f, 'utf8'))), id = pm.match.stage;
  const bf = new URL(`${id}.json`, base); if (!fs.existsSync(bf)) { console.log(f, 'stage', id, 'no blockout'); bad++; continue; }
  const b = JSON.parse(fs.readFileSync(bf, 'utf8')); b.walk = b.levels.filter((l) => l.walk).sort((a, c) => a.y - c.y);
  let n = 0, on = 0, off = 0, gap = [];
  for (const fr of pm.frames) for (const s of fr.fighters) {
    if (s.air || s.down || s.ko || s.out || s.script >= 100 || s.hp <= 0) continue; n++;
    const l = floorAt(b, s.x, s.y, s.z); if (l == null) { off++; continue; } if (Math.abs(s.y - l) < 1.5) on++; gap.push(s.y - l);
  }
  gap.sort((p, q) => p - q);
  const pct = (100 * on / n).toFixed(1);
  console.log(`${f.split('/').pop()}: stage ${id} (map/${STAGE_MAP[id]}.gmo): ${n} standing samples, ${pct} % on a blockout level of the right height, ${(100 * off / n).toFixed(1)} % outside every box, median feet - floor ${gap.length ? gap[gap.length >> 1].toFixed(2) : '-'}`);
  if (on / n < 0.85) bad++;
}
process.exit(bad ? 1 : 0);
