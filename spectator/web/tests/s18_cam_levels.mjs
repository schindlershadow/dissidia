// Camera on a multi-level stage (Ultimecia's Castle, stage 8; anonymised fixture cut from a real FFA match): when the fighters are on the lower levels the camera stays at THEIR level,
// a band above the lowest fighter, never near-vertical, everybody on screen (Follow = all fighters; Fighter = the chosen one); and the slab collision / fade helper.   SHOT=1 saves screenshots.
import { start, page, shot } from './lib2.mjs';
import { segmentSlabs } from '../src/blockout_data.js';
import fs from 'node:fs';
const FIX = new URL('./fixtures/ultimecia_m7_cam.json', import.meta.url).pathname;
let fails = 0; const ok = (c, m) => { if (!c) { fails++; console.log('FAIL', m); } else console.log('ok  ', m); };
// helper: a slab at game y 0, base -4 -> scene top y = 4, 1.4 thick, box x 0..10, z 0..10
{ const b = { baseY: -4, walk: [{ y: 0, boxes: [[0, 0, 10, 10]] }] };
  ok(segmentSlabs(b, 5, 5, 5, 5, 8, 5).t === 1, 'slab: a segment above the slab top hits nothing');
  const h = segmentSlabs(b, 5, -6, 5, 5, 8, 5); ok(h.t < 1 && h.levels.has(0), 'slab: a segment from below to above hits it (t ' + h.t.toFixed(2) + ')');
  ok(segmentSlabs(b, 5, 4, 5, 20, 4.5, 5).t === 1, 'slab: a start inside the slab is skipped (own floor)'); }
const env = await start();
try {
  for (const cam of ['follow', 'fighter']) {
    const p = await page(env, { w: 1280, h: 720 });
    await p.addInitScript((c) => { localStorage.setItem('dissidia-spectator-settings', JSON.stringify({ renderer: '3d', fx: 'off', stageDetail: 'full' })); sessionStorage.setItem('dissidia-spectator-settings-camera', c); }, cam);
    await p.goto(env.url); await p.waitForSelector('#replay-file', { state: 'attached' }); await p.setInputFiles('#replay-file', FIX);
    await p.waitForSelector('.stage[data-viewer="3d"]', { timeout: 120000 });
    await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.frames.length > 100, null, { timeout: 120000 });
    await p.evaluate(() => { const v = window.__spectator.view; v.session.paused = true; v.syncPlay(); });
    // lower levels = game y < -12 (scene < -8): the lowest fighter well under the top level (t=124: three fighters at -16..-12, 150: two)
    for (const [t, focus] of [[124, 1], [150, 1], [124, 0], [118, 0], [53, 2], [44, 3]]) {
      await p.evaluate(([t, f]) => { const v = window.__spectator.view; v.session.seek(t); v.viewer.setCamera(v.viewer.mode, f); v.viewer._camInit = false; }, [t, focus]);
      await p.evaluate(() => new Promise((r) => setTimeout(r, 2500)));
      const r = await p.evaluate(() => {
        const v = window.__spectator.view.viewer, s = v._ls, c = v.cam, fi = v.followIdx(s), V = c.position.constructor;
        const d = c.getWorldDirection(new V()), pool = s.fighters.map((f, i) => [f, i]).filter(([f]) => !f.out && !f.ko);
        const ref = v.mode === 'fighter' ? [s.fighters[fi]] : pool.map(([f]) => f), low = Math.min(...ref.map((f) => f.y)), high = Math.max(...ref.map((f) => f.y));
        const scr = ref.map((f) => { const q = new V(f.x, f.y + 1, f.z).project(c); return Math.max(Math.abs(q.x), Math.abs(q.y)) + (q.z > 1 ? 9 : 0); });
        return { dy: c.position.y - low, hi: c.position.y - high, pitch: Math.asin(d.y) * 180 / Math.PI, low, maxScr: Math.max(...scr) };
      });
      const tag = `${cam} t=${t} focus=${focus}: lowest ${r.low.toFixed(1)} cam +${r.dy.toFixed(1)} m pitch ${r.pitch.toFixed(0)} deg`;
      ok(r.dy >= 0.5 && r.hi <= 12, tag + ' (camera above the lowest followed fighter and at most 12 m above the highest)');
      ok(r.pitch > -32, tag + ' (not near-vertical)');
      ok(r.maxScr < 1, tag + ' (followed fighters visible on screen)');
      if (process.env.SHOT && (t === 124 || t === 150) && focus === 1) await shot(p, `s18_${cam}_${t}`);
    }
    ok(p.errs.length === 0, cam + ' no page errors ' + p.errs.join('|'));
    await p.context().close();
  }
} finally { await env.stop(); }
process.exit(fails ? 1 : 0);
