// What the winner says in the victory scene (docs/battle-engine/finish.md). Each character has a table of his battle lines, `voice_load_p_<code>.bin` in
// `voice/<lang>/voice_load_parameter.mpk`: "VOLD", u32 count at +8, rows of 24 bytes from +16 (name[16], s16 caption id, s8 volume in percent, s8 occasion, s8 condition, s16 value).
import { isoGet, isoHas } from '../iso/isofs.js';
import { mpkMember } from '../iso/stagelayout.js';
import { charCode } from '../protocol.js';

export const LINE_FILES = ['en', 'jp'].map((l) => `voice/${l}/voice_load_parameter.mpk`);
export const LINE_AT = 2.5;           // seconds into the scene: the game waits 50 frames, plays its VICTORY banner and then starts the line
const WON = 1, ANY = 5;               // occasion: 0 intro, 1 won, 2 lost; condition 5: no condition (0 = by level difference, used in story, arcade and colosseum fights only)

export function readLines(b) {
  if (!b || b.length < 16 || String.fromCharCode(...b.subarray(0, 4)) !== 'VOLD') return [];
  const d = new DataView(b.buffer, b.byteOffset, b.byteLength), out = [];
  for (let i = 0, n = d.getUint32(8, true); i < n && 40 + i * 24 <= b.length; i++) {
    const o = 16 + i * 24; let stem = ''; for (let k = o; k < o + 16 && b[k]; k++) stem += String.fromCharCode(b[k]);
    out.push({ stem, text: d.getInt16(o + 16, true), volume: d.getInt8(o + 18), occasion: d.getInt8(o + 19), cond: d.getInt8(o + 20), value: d.getInt16(o + 22, true) });
  }
  return out;
}
/** the lines the game chooses from (evenly, at random) when this character wins a versus or online fight */
export const victoryLines = (rows) => rows.filter((r) => r.occasion === WON && r.cond === ANY);
/** -> { stem, volume } or null (no disc, no such line). seed: the same fight gives the same line every time it is watched */
export async function victoryLine(charId, seed = 0) {
  const code = charCode(charId), file = LINE_FILES.find((f) => isoHas(f)); if (!code || !file) return null;
  try { const l = victoryLines(readLines(mpkMember(await isoGet(file), `voice_load_p_${code}.bin`))); return l.length ? l[Math.abs(seed) % l.length] : null; } catch (e) { return null; }
}
