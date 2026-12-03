// Camera / blockout screenshots on REAL replays (JSON from the server's public API): node tests/shots_camera.mjs REPLAY.json TAG [moments=8]  (ISO=/path for game models)
// For each of N moments: seeks, lets the camera settle, screenshots the stage element and checks that every living fighter is inside the screen (feet + head, 3% margin).
import { start, page, shot } from './lib.mjs';
const file = process.argv[2], tag = process.argv[3] || 'c', N = +(process.argv[4] || 8), cam = process.env.CAM || 'follow';
const iso = process.env.ISO, env = await start();
const wait = (p, ms) => p.evaluate((m) => new Promise((r) => setTimeout(r, m)), ms);
let bad = 0;
try {
  const p = await page(env, { w: +(process.env.W || 1280), h: +(process.env.H || 720) });
  await p.addInitScript((s) => localStorage.setItem('dissidia-spectator-settings', JSON.stringify(s)), { fx: 'calm' });
  await p.goto(env.url); await p.waitForSelector('.mcard');
  await p.setInputFiles('#replay-file', file);
  await p.waitForFunction(() => location.hash === '#/file' && window.__spectator.view && window.__spectator.view.viewer && window.__spectator.view.session.frames.length > 100, null, { timeout: 90000 });
  if (iso) {
    await p.evaluate(() => { document.body.insertAdjacentHTML('beforeend', '<input type="file" id="__iso" style="position:fixed;left:0;bottom:0;width:1px;height:1px;opacity:0">'); });
    await p.setInputFiles('#__iso', iso);
    await p.evaluate(async () => { await window.__spectator.useIsoFile(document.getElementById('__iso').files[0]); });
    await p.waitForFunction(() => document.querySelector('.stage').dataset.models === 'iso', null, { timeout: 180000 });
  }
  await p.evaluate((c) => { const v = window.__spectator.view; v.setCam(c); v.fighterSel && (v.fighterSel.value = 0); }, cam);
  console.log('blockout:', await p.evaluate(() => !!window.__spectator.view.viewer.bo));
  const dur = await p.evaluate(() => { const s = window.__spectator.view.session; return [s.t0, s.duration]; });
  for (let i = 0; i < N; i++) {
    const t = dur[0] + (dur[1] - dur[0]) * (0.08 + 0.84 * i / (N - 1));
    // play 2.5 s (real time) from just before the moment so the camera has eased there
    await p.evaluate((t0) => { const v = window.__spectator.view; v.session.paused = false; v.session.speed = 1; v.session.seek(t0); }, t - 2.5);
    await wait(p, 2600);
    await p.evaluate(() => { window.__spectator.view.session.paused = true; });
    await wait(p, 250);
    const m = await p.evaluate(() => {
      const v = window.__spectator.view.viewer, s = window.__spectator.view.session.sample(), out = [];
      s.fighters.forEach((f, i) => { if (f.out || f.ko) return; const fi = v.fighters[i]; if (!fi.group.visible) return;
        for (const hh of [0, 2]) { const q = fi.group.position.clone(); q.y += hh; q.project(v.cam); out.push([i, hh, +q.x.toFixed(2), +q.y.toFixed(2), q.z < 1]); } });
      return out;
    });
    const off = m.filter((r) => Math.abs(r[2]) > 0.97 || Math.abs(r[3]) > 0.97 || !r[4]);
    if (off.length) bad++;
    console.log(`moment ${i} t=${t.toFixed(1)}: ${m.length / 2} fighter(s) in play, ${off.length ? 'OUT OF VIEW ' + JSON.stringify(off) : 'all in view'}`);
    const el = await p.$('.stage'); await el.screenshot({ path: `${process.env.SHOTS || 'shots'}/cam_${tag}_${cam}_${String(i + 1).padStart(2, '0')}.png` });
  }
  console.log(p.errs, bad ? bad + ' moment(s) with a fighter out of view' : 'all moments: every living fighter in view');
} finally { await env.stop(); }
