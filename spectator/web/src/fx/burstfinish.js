// A recording that stops in the middle of the deciding EX Burst. Game clients before Dec 2026 stopped recording 5 s after the last KO, also when the winner had started a burst on the beaten foe.
// The rest is taken from the character's recorded burst (public/bursts), from the script the recording stopped in: the fighters of the match, their HP and names stay.
import { parseReplay } from '../protocol.js';
import { charIdAt, initChars, noteCharEvent } from '../chartrack.js';

const base0 = (import.meta.env && import.meta.env.BASE_URL) || '/';
/** the character's burst as the game played it (public/bursts, made by tools/burst_recordings.py) against `foe`: { match, frames, own }; null when there is none */
export async function burstRecording(charId, foe, version, get = (n) => fetch(`${base0}bursts/${n}.bin`)) {
  let j; try { const r = await get(charId + (version === 'ninja' ? '_ninja' : '')); if (!r.ok) return null; j = JSON.parse(await new Response(r.body.pipeThrough(new DecompressionStream('gzip'))).text()); } catch { return null; }
  const own = j.match.fighters.findIndex((f) => f.char === charId); for (const f of j.match.fighters) if (f.fid !== own) f.char = f.char_id = foe;
  const rep = parseReplay(j), t0 = rep.frames[0].t; for (const f of rep.frames) { f.t -= t0; for (const e of f.ev) e.t = f.t; }
  return { ...rep, own };
}
const inBurst = (s) => s >= 8000 && s < 8600, POSE = ['x', 'y', 'z', 'yaw', 'script', 'motion', 'mt', 'exBurst', 'form'];
/** who was still bursting on whom when the recording stopped: { a, b, i (index of the burst's first frame) } or null */
export function openBurst(frames) {
  const last = frames[frames.length - 1]; if (!last) return null; const a = last.fighters.findIndex((f) => !f.out && f.exBurst && inBurst(f.script)); if (a < 0) return null;
  for (let i = frames.length - 1; i >= 0 && last.t - frames[i].t < 40; i--) { const e = frames[i].ev.find((x) => x.k === 'exBurst' && x.src === a); if (e) return last.fighters[e.dst] && last.fighters[e.dst].ko ? { a, b: e.dst, i } : null; }
  return null;
}
/** the frames with the rest of the burst after them (the same array when nothing is missing or nothing is known) */
export async function finishBurst(match, frames, get) {
  const o = openBurst(frames); if (!o) return frames;
  const m = initChars({ ...match, charSwaps: null, fighters: match.fighters.map((f) => ({ ...f })) }); for (const f of frames) for (const e of f.ev) noteCharEvent(m, { ...e, t: f.t });   // (a slot's character can change)
  const charAt = (i) => charIdAt(m, i, frames[frames.length - 1].t), last = frames[frames.length - 1], cur = last.fighters[o.a], id = charAt(o.a), foe = charAt(o.b); let rec = null, at = -1;
  for (const v of id === 5 ? ['ninja', 'sage'] : ['']) {
    const r = await burstRecording(id, foe, v, get); if (!r) continue; const s = (k) => r.frames[k].fighters[r.own], n = r.frames.length; let seen = false;
    for (let k = 0; k < n && at < 0; k++) { if (s(k).script === cur.script) { seen = true; if (s(k).mt > cur.mt) at = k; } else if (inBurst(s(k).script) && (seen || s(k).script > cur.script)) at = k; }
    if (at >= 0) { rec = r; break; }
  }
  if (!rec) return frames;
  const other = rec.own ? 0 : 1, before = frames[Math.max(0, o.i - 1)], out = frames.slice(), over = last.ev.filter((e) => e.k === 'end'), f0 = rec.frames[at].f - 1, step = last.f / last.t;
  out[out.length - 1] = { ...last, ev: last.ev.filter((e) => e.k !== 'end') };
  const add = (f, fighters, ev) => { const t = f / step; out.push({ ...last, f, t, ents: [], fighters, ev: ev.map((e) => ({ ...e, f, t })) }); };
  let k = at; for (; k < rec.frames.length && inBurst(rec.frames[k].fighters[rec.own].script); k++) {
    const q = rec.frames[k], who = (i) => (i === rec.own ? o.a : i === other ? o.b : i), ev = q.ev.filter((e) => ['hit', 'snd', 'hpMove'].includes(e.k)).map((e) => ({ ...e, ...(e.src != null ? { src: who(e.src) } : {}), ...(e.dst != null ? { dst: who(e.dst) } : {}) }));
    const fs = last.fighters.map((f, i) => { const p = i === o.a ? q.fighters[rec.own] : i === o.b ? q.fighters[other] : null; if (!p) return f; const n = { ...f }; for (const key of POSE) if (p[key] !== undefined) n[key] = p[key]; return n; });
    add(last.f + q.f - f0, fs, ev);
  }
  // back where the fight was
  const l2 = out[out.length - 1]; add(l2.f + 1, last.fighters.map((f, i) => { const p = i === o.a || i === o.b ? before.fighters[i] : null; return p ? { ...f, x: p.x, y: p.y, z: p.z, yaw: p.yaw, exBurst: false, script: i === o.a ? 1 : f.script, motion: i === o.a ? -1 : f.motion, mt: 0 } : f; }), [{ k: 'exBurstEnd', src: o.a, dst: o.b }, ...over]);
  return out;
}
