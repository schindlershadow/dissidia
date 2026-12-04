// 2D map checks: REPLAYS=a.json,b.json,c.json [ISO=<disc>] [TAG=name]. Without ISO: the blockout drawing (data-map2d=blockout); with ISO: the real stage rendered once from above (data-map2d=real) + the map image itself.
import { start, page } from './lib2.mjs';
import fs from 'node:fs';
const LIST = (process.env.REPLAYS || process.env.REPLAY || '').split(',').filter(Boolean), ISO = process.env.ISO, TAG = process.env.TAG || 's6map'; if (!LIST.length) { console.error('Set REPLAYS=a.json,b.json'); process.exit(2); }
const env = await start(); let fail = 0; const ok = (c, m) => { console.log(c ? 'ok  ' : 'FAIL', m); if (!c) fail++; };
const SH = process.env.SHOTS || 'shots'; fs.mkdirSync(SH, { recursive: true });
try {
  for (const file of LIST) {
    const p = await page(env, { w: 1280, h: 720 });
    await p.addInitScript((s) => localStorage.setItem('dissidia-spectator-settings', JSON.stringify(s)), { fx: 'off', renderer: '2d', camera: 'follow' });
    await p.goto(env.url); await p.waitForSelector('#replay-file', { state: 'attached' }); await p.setInputFiles('#replay-file', file);
    await p.waitForSelector('.stage[data-viewer="2d"]', { timeout: 60000 });
    await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.frames.length > 100, null, { timeout: 120000 });
    const stageId = await p.evaluate(() => window.__spectator.view.match.stage);
    await p.waitForFunction(() => ['blockout', 'arena'].includes(document.querySelector('.stage').dataset.map2d), null, { timeout: 20000 });
    const st0 = await p.evaluate(() => document.querySelector('.stage').dataset.map2d);
    await p.evaluate(() => { const v = window.__spectator.view; v.session.paused = true; v.session.seek(v.session.t0 + 20); }); await p.evaluate(() => new Promise((r) => setTimeout(r, 700)));
    await (await p.$('.stage')).screenshot({ path: `${SH}/${TAG}_stage${stageId}_blockout.png` }); ok(st0 === 'blockout', `stage ${stageId}: blockout drawing without ISO (${st0})`);
    if (ISO) {
      await p.evaluate(() => { document.body.insertAdjacentHTML('beforeend', '<input type="file" id="__iso" style="position:fixed;left:0;bottom:0;width:1px;height:1px;opacity:0">'); });
      await p.setInputFiles('#__iso', ISO); const t0 = Date.now();
      await p.evaluate(async () => { await window.__spectator.useIsoFile(document.getElementById('__iso').files[0]); });
      await p.waitForFunction(() => document.querySelector('.stage').dataset.map2d === 'real', null, { timeout: 240000 });
      console.log('real map ready in', Date.now() - t0, 'ms'); await p.evaluate(() => new Promise((r) => setTimeout(r, 700)));
      await (await p.$('.stage')).screenshot({ path: `${SH}/${TAG}_stage${stageId}_real.png` });
      const info = await p.evaluate(() => { const m = window.__spectator.view.viewer.map; const d = m.canvas.getContext('2d').getImageData(0, 0, m.w, m.h).data; let lit = 0, n = 0; for (let i = 0; i < d.length; i += 64) { n++; if (d[i] + d[i + 1] + d[i + 2] > 60) lit++; } return { w: m.w, h: m.h, bounds: m.bounds, litFrac: lit / n, png: m.canvas.toDataURL('image/png') }; });
      fs.writeFileSync(`${SH}/${TAG}_stage${stageId}_mapimage.png`, Buffer.from(info.png.split(',')[1], 'base64'));
      ok(info.litFrac > .15, `stage ${stageId}: map image ${info.w}x${info.h} has content (${(info.litFrac * 100).toFixed(0)}% lit)`);
    }
    console.log('errors', p.errs); ok(p.errs.length === 0, 'no page errors'); await p.context().close();
  }
} finally { await env.stop(); }
process.exit(fail ? 1 : 0);
