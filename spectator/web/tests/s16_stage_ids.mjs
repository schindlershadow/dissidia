// Every stage id the game can send resolves (refs #179): a name, a disc map file, a blockout; ids 13 / 14 are documented as never sent (no list entry, no arena on the disc).
//   node tests/s16_stage_ids.mjs        ISO=<disc> (optional, read-only) also checks every map file is on the disc and parses as a model, and the name matches the game's own text
import fs from 'node:fs';
import { STAGES, STAGE_MAP, UNUSED_STAGE_IDS, stageName } from '../src/stages.js';
let bad = 0; const ok = (c, m) => { console.log(c ? 'ok  ' : 'FAIL', m); if (!c) bad++; };
const SENDABLE = [...Array(22).keys()].filter((i) => !UNUSED_STAGE_IDS.includes(i));   // 0-12, 15-21: the 18 list entries + id 11 (Omega 31) + id 2 (Random / two05)
ok(SENDABLE.length === 20 && UNUSED_STAGE_IDS.join() === '13,14', 'ids 0-21 = 20 sendable + the two unused (13, 14)');
for (const id of SENDABLE) {
  const name = STAGES[id], map = STAGE_MAP[id], bo = new URL(`../public/stages/${id}.json`, import.meta.url);
  ok(!!name && !/^Stage /.test(stageName(id)) && /^[a-z]{3}\d\d$/.test(map || '') && fs.existsSync(bo), `stage ${id}: ${name} / map/${map}.gmo / blockout file`);
  if (fs.existsSync(bo)) { const j = JSON.parse(fs.readFileSync(bo, 'utf8')); ok(Array.isArray(j.levels) && j.levels.length > 0 && Array.isArray(j.bounds) && j.bounds.length === 4, `stage ${id}: blockout has levels and bounds`); }
}
ok(new Set(SENDABLE.map((i) => STAGE_MAP[i])).size === SENDABLE.length, 'every id has its own map file');
for (const id of UNUSED_STAGE_IDS) ok(STAGE_MAP[id] === undefined && STAGES[id] === undefined && stageName(id) === 'Stage ' + id && !fs.existsSync(new URL(`../public/stages/${id}.json`, import.meta.url)), `stage ${id}: unused, generated arena + "Stage ${id}"`);
// the game's own names (runtime/discord_presence.cpp stage_name) must agree
const cpp = fs.readFileSync(new URL('../../../psprecomp/games/dissidia/runtime/discord_presence.cpp', import.meta.url), 'utf8'), game = {};
for (const m of cpp.matchAll(/case (\d+): return "([^"]+)";/g)) if (+m[1] < 22) game[+m[1]] = m[2];
ok(Object.keys(game).length >= 18 && Object.entries(game).every(([i, n]) => STAGES[i] === n), `names equal the Discord presence table (${Object.keys(game).length} ids)`);
if (process.env.ISO) {
  const { isoOpen, isoGet, isoHas } = await import('../src/iso/isofs.js'); const { parseGMO } = await import('../src/iso/gmo.js');
  await isoOpen(await fs.openAsBlob(process.env.ISO));
  for (const id of SENDABLE) { const f = `map/${STAGE_MAP[id]}.gmo`; let good = false; try { good = isoHas(f) && parseGMO(await isoGet(f)).bones.length > 0; } catch { /* no */ } ok(good, `disc: ${f} is a model`); }
}
process.exit(bad ? 1 : 0);
