// Camera probe on a replay (multi-level stages): REPLAY=<replay.json> [ISO=<disc>] [CAM=follow|fighter] [FOCUS=0] [TIMES=t1,t2 (s)|N samples] [SHOTS=dir] [TAG=name]
// Per sample: fighters (scene coords), camera position / look / pitch, level heights, on-screen position of every living fighter; optional screenshot.
import { start, page, shot } from './lib2.mjs';
const REPLAY = process.env.REPLAY, ISO = process.env.ISO; if (!REPLAY) { console.error('Set REPLAY=...'); process.exit(2); }
const TAG = process.env.TAG || 'probe', CAM = process.env.CAM || 'follow', SHOT = !!process.env.SHOT;
const env = await start();
try {
  const p = await page(env, { w: 1280, h: 720 });
  await p.addInitScript((s) => { const { cam, ...st } = s; localStorage.setItem('dissidia-spectator-settings', JSON.stringify(st)); sessionStorage.setItem('dissidia-spectator-settings-camera', cam); }, { cam: CAM, fx: 'off', renderer: '3d', stageDetail: 'full' });
  await p.goto(env.url); await p.waitForSelector('#replay-file', { state: 'attached' });
  await p.setInputFiles('#replay-file', REPLAY);
  await p.waitForSelector('.stage[data-viewer="3d"]', { timeout: 120000 });
  await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.frames.length > 100, null, { timeout: 120000 });
  if (ISO) {
    await p.evaluate(() => { document.body.insertAdjacentHTML('beforeend', '<input type="file" id="__iso" style="position:fixed;left:0;bottom:0;width:1px;height:1px;opacity:0">'); });
    await p.setInputFiles('#__iso', ISO);
    await p.evaluate(async () => { await window.__spectator.useIsoFile(document.getElementById('__iso').files[0]); });
    await p.waitForFunction(() => ['on', 'failed'].includes(document.querySelector('.stage').dataset.realstage), null, { timeout: 180000 });
    await p.waitForFunction(() => document.querySelector('.stage').dataset.models === 'iso', null, { timeout: 180000 });
  }
  const dur = await p.evaluate(() => { const v = window.__spectator.view; v.session.paused = true; v.syncPlay(); return v.session.duration; });
  const times = (process.env.TIMES || '24,31,44,53,62,65,118,124,150,160,172').split(',').map(Number);
  for (const t of times) {
    await p.evaluate((t) => window.__spectator.view.session.seek(t), t);
    await p.evaluate(() => new Promise((r) => setTimeout(r, 2500)));
    const r = await p.evaluate(() => {
      const v = window.__spectator.view.viewer, s = v._ls, c = v.cam, bo = v.bo, th = window.THREE;
      const dir = c.getWorldDirection(new c.position.constructor()); const pitch = Math.asin(dir.y) * 180 / Math.PI;
      const fi = v.followIdx(s);
      const scr = s.fighters.map((f, i) => { if (f.out) return null; const q = new c.position.constructor(f.x, f.y + 1, f.z).project(c); return [i, +q.x.toFixed(2), +q.y.toFixed(2), +f.y.toFixed(1)]; }).filter(Boolean);
      return { focus: fi, cam: c.position.toArray().map((x) => +x.toFixed(1)), pitch: +pitch.toFixed(0), fighters: s.fighters.map((f) => (f.out ? null : [+f.x.toFixed(0), +f.y.toFixed(1), +f.z.toFixed(0)])), scr, base: bo && bo.baseY };
    });
    console.log(TAG, 't', t, JSON.stringify(r));
    if (SHOT) await shot(p, `${TAG}_${t}`);
  }
  console.log('errors', p.errs);
} finally { await env.stop(); }
