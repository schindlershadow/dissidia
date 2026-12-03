// ISO model test: hands the user's ISO (read-only, via a test-only file input) to the viewer. Nothing from the disc is stored or committed.
import { start, page, shot } from './lib2.mjs';
const ISO = process.env.ISO; if (!ISO) { console.error('Set ISO=/path/to/your/Dissidia-012.iso (read-only)'); process.exit(2); }
const env = await start();
const wait = (p, ms) => p.evaluate((m) => new Promise((r) => setTimeout(r, m)), ms);
try {
  const api = async (path) => (await fetch(`http://127.0.0.1:${env.mockPort}${path}`)).json();
  const mode = process.argv[2] || 'duel';
  const m = (await api(`/api/matches?mode=${mode}&limit=1`)).matches[0];
  const p = await page(env); p.on('console', (c) => { if (/ISO|rig|GMO/i.test(c.text())) console.log('page:', c.text().slice(0, 200)); });
  await p.addInitScript((s) => localStorage.setItem('dissidia-spectator-settings', JSON.stringify(s)), { fx: 'off' });
  await p.goto(env.url + '#/match/' + m.id);
  await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.viewer && window.__spectator.view.session.frames.length > 10, null, { timeout: 90000 });
  await p.evaluate(() => { document.body.insertAdjacentHTML('beforeend', '<input type="file" id="__iso" style="position:fixed;left:0;bottom:0;width:1px;height:1px;opacity:0">'); });
  await p.setInputFiles('#__iso', ISO);
  const t0 = Date.now();
  await p.evaluate(async () => { const f = document.getElementById('__iso').files[0]; await window.__spectator.useIsoFile(f); });
  console.log('iso opened', Date.now() - t0, 'ms');
  await p.evaluate(() => { const v = window.__spectator.view; v.session.paused = true; v.syncPlay(); v.session.seek(5); });
  await p.waitForFunction(() => document.querySelector('.stage').dataset.models === 'iso', null, { timeout: 120000 });
  console.log('rigs ready', Date.now() - t0, 'ms');
  await wait(p, 800); await shot(p, '09_iso_models_' + mode);
  await p.evaluate(() => window.__spectator.view.session.seek(14)); await wait(p, 800); await shot(p, '09_iso_models_' + mode + '_b');
  console.log(p.errs);
} finally { await env.stop(); }
