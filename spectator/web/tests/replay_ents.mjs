// Replay screenshots at the moments a stored match has projectiles / summons / assists: SERVER=http://127.0.0.1:8851 MATCH=1 RENDERER=3d|2d. Prints the object kinds found and shoots up to SHOTN frames.
import { chromium } from 'playwright-core';
import path from 'node:path';
const SERVER = process.env.SERVER || 'http://127.0.0.1:8851', OUT = process.env.SHOTS || 'shots', R = process.env.RENDERER || '3d', TAG = process.env.TAG || 'rent', SHOTN = +(process.env.SHOTN || 4), CAM = process.env.CAM || 'follow';
const b = await chromium.launch({ executablePath: process.env.CHROME || '/usr/bin/google-chrome', headless: true, args: ['--no-sandbox', '--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist'] });
const p = await (await b.newContext({ viewport: { width: 1280, height: 720 } })).newPage(); const errs = []; p.on('pageerror', (e) => errs.push(e.message)); p.on('console', (m) => { if (m.type() === 'error') errs.push(m.text()); });
await p.addInitScript(([r, c]) => { localStorage.setItem('dissidia-spectator-settings', JSON.stringify({ renderer: r, fx: 'full' })); sessionStorage.setItem('dissidia-spectator-settings-camera', c); }, [R, CAM]);
await p.goto(`${SERVER}/#/match/${process.env.MATCH || 1}`);
await p.waitForSelector(`.stage[data-viewer="${R}"]`, { timeout: 90000 });
await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.frames.length > 100, null, { timeout: 90000 });
const times = await p.evaluate((kinds) => { const s = window.__spectator.view.session, out = []; let last = -9; for (const f of s.frames) { const n = (f.ents || []).filter((e) => kinds.includes(e.kind)).length; if (n && f.t - last > 6) { out.push([f.t, n]); last = f.t; } } return out; }, (process.env.KINDS || '1,2,3').split(',').map(Number));
console.log('moments with objects:', JSON.stringify(times.slice(0, 20)));
let k = 0;
for (const [t] of times.slice(0, SHOTN)) {
  await p.evaluate((t) => { const v = window.__spectator.view, s = v.session; s.paused = true; v.syncPlay && v.syncPlay(); s.seek(t + 0.1); }, t);
  await p.waitForTimeout(900);
  const f = `${TAG}_${R}_${++k}.png`; await p.screenshot({ path: path.join(OUT, f) }); console.log('shot', f, 't=', t);
}
console.log('errors:', errs);
await b.close();
