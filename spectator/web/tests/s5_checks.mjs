// Spectator-5 pure checks (no browser): stage table (one source of truth), blockout files, assist / core styles, game-time step (pause).
import fs from 'node:fs'; import path from 'node:path'; import { fileURLToPath } from 'node:url';
import { STAGES, STAGE_MAP, stageName } from '../src/stages.js';
import { stageName as pName, STAGES as pStages } from '../src/protocol.js';
import { entStyle, charColor, EK, entSize } from '../src/fx/entstyle.js';
import { gameDt } from '../src/gdt.js';
const here = path.dirname(fileURLToPath(import.meta.url)); let fails = 0; const ok = (c, m) => { if (!c) { fails++; console.log('FAIL', m); } else console.log('ok  ', m); };
// 6: names
ok(pStages === STAGES && pName === stageName, 'protocol.js re-exports the one stage table');
ok(stageName(2) === 'Pandaemonium (Alt.)' && stageName(11) === 'Edge of Madness' && stageName(9) === 'Crystal World' && stageName(7) === "Planet's Core", 'ids 2, 11, 9, 7 have their real names');
ok(stageName(13) === 'Stage 13', 'an id with no data keeps a plain label');
const dir = path.join(here, '..', 'public', 'stages'); const files = fs.readdirSync(dir).filter((f) => f.endsWith('.json'));
for (const f of files) { const j = JSON.parse(fs.readFileSync(path.join(dir, f))); const id = +f.replace('.json', ''); ok(j.id === id && !('name' in j) && STAGES[id], `blockout ${f}: id matches, no second name, id is in the stage table`); }
for (const id of Object.keys(STAGE_MAP)) ok(files.includes(id + '.json') && STAGES[id], `stage ${id} (${STAGE_MAP[id]}): has a name and a blockout file`);
// 7: entities
ok(entStyle({ kind: EK.ASSIST, type: 20 }).col === charColor(20) && charColor(20) !== charColor(1), 'an assist takes its character colour');
ok(entStyle({ kind: EK.CORE }).shape === 'core' && entStyle({ kind: EK.OBJECT }).shape === 'object', 'core and unknown objects have their own non-humanoid shapes');
ok(entSize({ scale: 255 }) <= 1.1, 'a projectile glow is capped (no screen-filling orbs)');
// pause: game time does not move -> nothing integrates
{ const v = {}; const a = gameDt(v, { t: 5 }, 0.016), b = gameDt(v, { t: 5 }, 0.016), c = gameDt(v, { t: 5 }, 0.5), d = gameDt(v, { t: 5.03 }, 0.016), e = gameDt(v, { t: 2 }, 0.016), f = gameDt(v, { t: 40 }, 0.016);
  ok(a === 0 && b === 0 && c === 0, 'paused: the game-time step is 0 whatever the wall clock does (even 10 s of frames)'); ok(Math.abs(d - 0.03) < 1e-9, 'playing: the step is the game time that passed'); ok(e === -1 && f === -1, 'a seek (back or far) snaps: -1'); }
console.log(fails ? `${fails} FAILED` : 'all spectator-5 checks passed'); process.exit(fails ? 1 : 0);
