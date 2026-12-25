// Every sound bank the player can ask for (audio/vendor/sharedsnd.js) is one the saved disc data gets up front: a bank stored only when first heard is silent for
// everyone who watches from saved data. ISO=<disc.iso>: also checks the names against that disc.
import fs from 'node:fs';
import SharedSnd from '../src/audio/vendor/sharedsnd.js';
import '../src/iso/extract.js';   // (first: it and the list import each other)
import { extractGroups } from '../src/iso/extract_manifest.js';
import { isoOpen, isoHas } from '../src/iso/isofs.js';
const STORY = /party_command|p_org200|_wld01_/;   // the story mode's menus, last boss and world map: never in a match
let fails = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) fails++; };
const disc = process.env.ISO; if (disc) { const f = await fs.openAsBlob(disc); f.name = 'disc.iso'; await isoOpen(f); }
const saved = new Set(extractGroups().filter((g) => !g.lazy).flatMap((g) => g.names())), banks = new Map();
for (let id = 100; id < 70000; id += 100) { const l = SharedSnd.cueLocation(id * 100); if (l && l.battle && l.path && !STORY.test(l.path)) banks.set(l.path, l.group); }
for (const g of new Set(banks.values())) {
  const all = [...banks].filter(([, x]) => x === g).map(([p]) => p).filter((p) => !disc || isoHas(p)), miss = all.filter((p) => !saved.has(p));
  ok(all.length > 0 && !miss.length, `${g}: ${all.length} files, ${miss.length} not saved${miss.length ? ' (' + miss.slice(0, 6).join(', ') + ')' : ''}`);
}
console.log(fails ? fails + ' FAILED' : 'ALL PASSED'); process.exit(fails ? 1 : 0);
