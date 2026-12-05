// Screenshots of the double KO with the user's disc loaded (real models / stage), match 8's real tick 688.  ISO=/path/to/Dissidia-012.iso (read-only) node tests/shots_multiko_iso.mjs
import fs from 'node:fs';
import { start, shot } from './lib2.mjs';
const ISO = process.env.ISO; if (!ISO) { console.error('Set ISO=...'); process.exit(2); }
const j = JSON.parse(fs.readFileSync(new URL('./fixtures/multiko_match8.json', import.meta.url), 'utf8')), wire = { format: 'dissidia-spectator-replay', version: 1, match: j.match, frames: j.frames };
const env = await start();
try {
  const ctx = await env.browser.newContext({ viewport: { width: 1280, height: 720 } }), p = await ctx.newPage();
  await p.addInitScript(() => { localStorage.setItem('dissidia-isobanner-never', '1'); localStorage.setItem('dissidia-spectator-settings', JSON.stringify({ renderer: '3d', fx: 'full' })); });
  await p.goto(env.url); await p.waitForSelector('.mcard');
  await p.evaluate(async (rep) => { const mm = await import('/src/memory.js'), pr = await import('/src/protocol.js'); mm.memory.file = { ...pr.parseReplay(rep), name: 'x.json' }; location.hash = '#/file'; }, wire);
  await p.waitForSelector('.stage[data-viewer="3d"]'); await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.frames.length > 50);
  await p.evaluate(() => { document.body.insertAdjacentHTML('beforeend', '<input type="file" id="__iso" style="position:fixed;left:0;bottom:0;width:1px;height:1px;opacity:0">'); });
  await p.setInputFiles('#__iso', ISO);
  await p.evaluate(async () => { await window.__spectator.useIsoFile(document.getElementById('__iso').files[0]); });
  await p.evaluate(() => { const v = window.__spectator.view; v.session.paused = true; v.session.seek(v.session.tMin + 1); });
  await p.waitForFunction(() => document.querySelector('.stage').dataset.models === 'iso', null, { timeout: 180000 });
  await p.evaluate(() => { const v = window.__spectator.view, add = v.fx.add.bind(v.fx); v.fx.add = (el, ms) => add(el, ms * 40); const s = v.session; s.paused = true; s.ended = false; s.seek(688 / 30 - 0.4); s.paused = false; });
  await p.waitForSelector('.fx-mk .mk-title', { timeout: 60000 });
  await p.evaluate(() => { const v = window.__spectator.view; v.session.paused = true; v.viewer._ko.ms = 1e9; v.fx.mk && (v.fx.mk.until = 1e15); document.head.insertAdjacentHTML('beforeend', '<style>.fx-mk { animation: none !important; opacity: 1 !important; }</style>'); });
  await p.evaluate(() => new Promise((r) => { let i = 0; const f = () => (++i >= 90 ? r() : requestAnimationFrame(f)); f(); }));
  await shot(p, 'multiko_double_3d_iso');
  console.log(await p.evaluate(() => document.querySelector('.fx-mk .mk-title').textContent + ' / ' + document.querySelector('.stage').dataset.models));
} finally { await env.stop(); }
