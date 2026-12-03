// Live/replay screenshots against a real (local) server: SERVER=http://127.0.0.1:8851 [MATCH=<id>|first live] [SECS=40] [RENDERER=3d|2d]. Logs how many objects each second carries, screenshots
// whenever objects are on screen (up to SHOTN), so a real-game run with projectile moves can be checked by eye.
import { chromium } from 'playwright-core';
import path from 'node:path';
const SERVER = process.env.SERVER || 'http://127.0.0.1:8851', SECS = +(process.env.SECS || 40), OUT = process.env.SHOTS || 'shots', R = process.env.RENDERER || '3d', TAG = process.env.TAG || 'ents', SHOTN = +(process.env.SHOTN || 6);
const b = await chromium.launch({ executablePath: process.env.CHROME || '/usr/bin/google-chrome', headless: true, args: ['--no-sandbox', '--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist'] });
const p = await (await b.newContext({ viewport: { width: 1280, height: 720 } })).newPage(); const errs = []; p.on('pageerror', (e) => errs.push(e.message)); p.on('console', (m) => { if (m.type() === 'error') errs.push(m.text()); });
await p.addInitScript((r) => localStorage.setItem('dissidia-spectator-settings', JSON.stringify({ renderer: r, fx: 'full', camera: 'follow' })), R);
let href = process.env.MATCH ? '#/match/' + process.env.MATCH : null;
if (!href) { await p.goto(SERVER + '/'); await p.waitForSelector('.mcard', { timeout: 60000 }); href = await p.$eval('.mcard', (e) => e.getAttribute('href')); }
await p.goto(SERVER + '/' + href.replace(/^\//, ''));
await p.waitForSelector(`.stage[data-viewer="${R}"]`, { timeout: 90000 });
await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.clock > 3, null, { timeout: 90000 });
let shots = 0; const log = [];
for (let i = 0; i < SECS; i++) {
  await p.waitForTimeout(1000);
  const r = await p.evaluate(() => { const v = window.__spectator.view, s = v.session, f = s.frames[s.frames.length - 1], c = s.sample(); return { clock: +s.clock.toFixed(1), n: c && c.ents ? c.ents.length : 0, kinds: c && c.ents ? c.ents.map((e) => e.kind + ':' + e.type).join(',') : '' }; });
  log.push(r.clock + ':' + r.n);
  if (r.n && shots < SHOTN && i % 2 === 0) { shots++; await p.screenshot({ path: path.join(OUT, `${TAG}_${R}_${shots}.png`) }); console.log('shot', `${TAG}_${R}_${shots}.png`, r.kinds); }
}
console.log('objects per second:', log.join(' '), '\nerrors:', errs);
await b.close();
