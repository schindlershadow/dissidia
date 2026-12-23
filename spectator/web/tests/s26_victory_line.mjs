// The winner's spoken line in the victory scene: the table's format and choice; with ISO= every character's line on the disc, decoded.
import { readLines, victoryLines, victoryLine } from '../src/audio/victoryline.js';
let bad = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) bad++; };
const rows = [['cl_battle_11', 0, 2, 13], ['cl_battle_26', 1, 0, 0], ['cl_battle_27', 1, 5, 0], ['cl_battle_29', 1, 5, 0], ['cl_battle_34', 2, 5, 0]], b = new Uint8Array(16 + rows.length * 24), d = new DataView(b.buffer);
b.set(new TextEncoder().encode('VOLD')); d.setUint32(8, rows.length, true); rows.forEach(([n, k, c, v], i) => { const o = 16 + i * 24; b.set(new TextEncoder().encode(n), o); d.setInt16(o + 16, 7, true); d.setInt8(o + 18, 100); d.setInt8(o + 19, k); d.setInt8(o + 20, c); d.setInt16(o + 22, v, true); });
ok(readLines(b).length === 5 && victoryLines(readLines(b)).map((l) => l.stem).join() === 'cl_battle_27,cl_battle_29', 'only the unconditional victory lines are chosen from');
ok(readLines(new Uint8Array(8)).length === 0 && (await victoryLine(13)) === null, 'no table / no disc: no line');
if (process.env.ISO) {
  const { needIso } = await import('./iso_node.mjs'); await needIso(); const { CHARS } = await import('../src/protocol.js'), { loadLine } = await import('../src/banter/voice.js'), { isoHas } = await import('../src/iso/isofs.js');
  const miss = [], len = []; for (const id of Object.keys(CHARS).map(Number)) { const set = new Set(); for (let s = 0; s < 3; s++) { const l = await victoryLine(id, s); if (l) set.add(l.stem); if (l && !s) { const q = await loadLine(l.stem); if (q) len.push(q.seconds); else miss.push(l.stem); } if (l && !['en', 'jp'].some((x) => isoHas(`voice/${x}/battle/${l.stem}.at3`))) miss.push(l.stem); } if (set.size !== 3) console.log('  ', id, CHARS[id][1], set.size, 'line(s)'); }
  ok(!miss.length && len.length >= 31, `${len.length} characters speak, every line decodes (${Math.min(...len).toFixed(1)}..${Math.max(...len).toFixed(1)} s) ${miss}`);
}
console.log(bad ? bad + ' FAILED' : 'ALL OK'); process.exit(bad ? 1 : 0);
