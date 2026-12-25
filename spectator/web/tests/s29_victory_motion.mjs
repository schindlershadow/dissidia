// How a disc motion runs: its curves, its frame range (start = where it loops back to), and the victory scene made of them.   ISO=<disc image> node tests/s29_victory_motion.mjs   (without ISO only the rules)
import * as THREE from 'three'; import { evalCurve, motionFrame } from '../src/iso/gmo.js';
let bad = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) bad++; };
const m = { start: 92, end: 172 };
ok(motionFrame(m, 0) === 0 && motionFrame(m, 91.5) === 91.5 && motionFrame(m, 171) === 171 && motionFrame(m, 172) === 92 && motionFrame(m, 252) === 92 && motionFrame(m, 260) === 100, 'a motion plays from frame 0 and then goes round start..end (recorded: tick 342 is followed by 184)');
ok(motionFrame({ start: 0, end: 68 }, 90) === 68 && motionFrame({ start: 0, end: 64 }, 70, true) === 6, 'one without a loop start holds its last frame, or goes round when its script does');
// keys as on the disc: in = -out = a third of the slope
const line = { interp: 2, dims: 1, nk: 4, per: 4, keys: Float32Array.from([0, 1, 2, 3].flatMap((i) => [i, i * 3, -1, 1])) }; let dev = 0; for (let f = 0; f <= 3; f += .125) dev = Math.max(dev, Math.abs(evalCurve(line, f)[0] - f * 3)); ok(dev < 1e-5, 'a straight line of keys is a straight line in between ' + dev);
if (process.env.ISO) {
  const { needIso } = await import('./iso_node.mjs'); await needIso(); const { CHARS } = await import('../src/protocol.js'), { loadIntroCam, introCamShot } = await import('../src/view3d/burstcam.js'), { VICTORY_CAM } = await import('../src/banter/lines.js'), { rigAvailable, createIsoRig } = await import('../src/iso/rigs.js').catch(() => ({}));
  let worst = [0, ''], n = 0, far = [0, ''], turn = [0, ''];
  for (const id of Object.keys(CHARS).map(Number)) {
    const cam = await loadIntroCam(id).catch(() => null), c = cam && cam[VICTORY_CAM]; if (!c) continue; n++; const mo = c.rig.c.motions[c.mi], name = CHARS[id][1], sh = []; for (let k = 0; k < (mo.end + mo.end - mo.start) * 4; k++) sh.push(introCamShot(cam, VICTORY_CAM, k / 2));   // 120 pictures a second, two rounds
    // the round itself: how much the speed changes from picture to picture, against the speed
    const v = sh.slice(1).map((s, k) => s.pos.distanceTo(sh[k].pos)), from = mo.start * 4 + 12, mean = v.slice(from).reduce((a, x) => a + x, 0) / (v.length - from);
    for (let k = from; k < v.length; k++) { const j = Math.abs(v[k] - v[k - 1]); if (j > worst[0]) worst = [j, name + ' picture ' + k + ' mean ' + mean.toFixed(4)]; }
    for (let k = from; k < sh.length; k++) { const a = sh[k].quat.angleTo(sh[k - 1].quat) * 180 / Math.PI; if (a > turn[0]) turn = [a, name]; }
    for (let f = 0; f < mo.end; f++) { const B = c.track.raw[f], d = B.pos.distanceTo(sh[f * 4].pos) - .25 * Math.max(B.pos.distanceTo(c.track.raw[f + 1].pos), f ? B.pos.distanceTo(c.track.raw[f - 1].pos) : 0); if (d > far[0]) far = [d, name + ' frame ' + f]; }
  }
  ok(n >= 30 && worst[0] < .002, `${n} victory cameras go round evenly: the step changes by ${(worst[0] * 1000).toFixed(2)} mm at most (${worst[1]})`); ok(turn[0] < 1.5, `no jump in the turn, also where the loop closes: ${turn[0].toFixed(2)} degrees (${turn[1]})`);
  ok(far[0] < .06, `and stay on the game's own path, within 6 cm and a quarter of a frame's move (${(far[0] * 1000).toFixed(0)} mm, ${far[1]})`);
}
console.log(bad ? bad + ' FAILED' : 'ALL OK'); process.exit(bad ? 1 : 0);
