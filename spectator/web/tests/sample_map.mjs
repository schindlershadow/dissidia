// The sample map covers every synth sound (bar the UI ticks), every mapped file exists and is small, and the disc's audio keeps priority over the samples.   node tests/sample_map.mjs
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { SFX, SYNTH_ONLY, MUSIC, MUSIC_IDS, trackFor } from '../src/audio/samplemap.js';
const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..'); let bad = 0; const ok = (c, m) => { console.log((c ? 'ok   ' : 'FAIL ') + m); if (!c) bad++; };
// synth names parsed from the source (synth.js needs a browser to import)
const src = fs.readFileSync(path.join(root, 'src/audio/synth.js'), 'utf8'), body = src.slice(src.indexOf('const R = {'), src.indexOf('export const synthNames'));
const names = [...body.matchAll(/^  (\w+): \(c, o, t/gm)].map((m) => m[1]);
ok(names.length >= 15, 'synth names found: ' + names.join(' '));
ok(names.every((n) => SYNTH_ONLY.includes(n) || (SFX[n] && SFX[n].files.length >= 2)), 'every synth sound has >= 2 sample variants (or is UI-only): missing ' + names.filter((n) => !SYNTH_ONLY.includes(n) && !(SFX[n] && SFX[n].files.length >= 2)).join(','));
ok(Object.keys(SFX).every((n) => names.includes(n)), 'no sample map entry without a synth fallback');
let total = 0; const miss = [];
for (const d of Object.values(SFX)) for (const f of d.files) { const p = path.join(root, 'public/audio/sfx', f + '.ogg'); if (!fs.existsSync(p)) miss.push(f); else total += fs.statSync(p).size; }
for (const d of Object.values(MUSIC)) { const p = path.join(root, 'public/audio/music', d.file + '.ogg'); if (!fs.existsSync(p)) miss.push(d.file); else total += fs.statSync(p).size; }
ok(miss.length === 0, 'all mapped files exist ' + miss.join(','));
ok(total < 6e6, `total bundled audio ${(total / 1e6).toFixed(2)} MB < 6 MB`);
ok(fs.existsSync(path.join(root, 'public/audio/CREDITS.txt')), 'CREDITS.txt present');
const credits = fs.readFileSync(path.join(root, 'public/audio/CREDITS.txt'), 'utf8'); ok(Object.values(MUSIC).every((m) => credits.includes(m.file + '.ogg')), 'every music file credited');
ok(trackFor('m1', 3) === trackFor('m1', 3) && new Set(Array.from({ length: 60 }, (_, i) => trackFor('match' + i, i))).size === MUSIC_IDS.length, 'track choice is stable per match and spreads over all tracks');
// ISO priority: the player only derives (synth / sample) sounds when no disc stream covers them, and the disc music replaces the bundled music
const pl = fs.readFileSync(path.join(root, 'src/audio/player.js'), 'utf8');
ok(/if \(this\.iso && this\.sawSnd\) return;\s+\/\/ the real sounds cover it\s*\n\s*this\.derived\(e\)/.test(pl), 'ISO: derived (sample / synth) sounds are skipped while the disc stream covers them');
ok(/if \(p\.startsWith\('cc:'\) \|\| !this\.iso\) return 'bundled';/.test(pl) && /return w != null && this\.bgmFail\.has\(w\) \? 'bundled' : 'disc';/.test(pl), 'ISO: the disc music replaces the bundled music unless it cannot be loaded or a bundled track is picked');
ok(/if \(!this\.iso\) preloadSfx\(\);/.test(pl), 'ISO: samples are only preloaded without a disc');
process.exit(bad ? 1 : 0);
