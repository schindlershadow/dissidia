// Counts the audio events (se / voice / bgm) of a stored match on a local server: SERVER=http://127.0.0.1:8865 MATCH=1 node tests/audio_events_count.mjs  (exit 1 when there are none)
const SERVER = process.env.SERVER || 'http://127.0.0.1:8865', MATCH = process.env.MATCH || '1';
const rf = await (await fetch(`${SERVER}/api/matches/${MATCH}/replay`)).json();
const frames = rf.frames || rf.ticks || [];
const c = {}, cues = {}, byFighter = {}; let bgm = [];
for (const f of frames) for (const e of f.e || f.ev || []) {
  const k = typeof e.k === 'number' ? e.k : e.k; if (!['se', 'voice', 'bgm'].includes(k)) continue;
  c[k] = (c[k] || 0) + 1; if (k !== 'bgm') { cues[k + ':' + e.v] = (cues[k + ':' + e.v] || 0) + 1; const w = k + ':fid' + e.a; byFighter[w] = (byFighter[w] || 0) + 1; } else if (bgm.length < 6) bgm.push([f.t, e.b, e.v & 1023, e.v >>> 10]);
}
const top = Object.entries(cues).sort((a, b) => b[1] - a[1]).slice(0, 8);
console.log('frames', frames.length, 'audio events by type', JSON.stringify(c), 'top cues', JSON.stringify(top), 'by emitter', JSON.stringify(byFighter), 'bgm [tick, playing, track, secs]', JSON.stringify(bgm));
process.exit(c.se && c.voice ? 0 : 1);
