// Podium with the REAL models from your own ISO (read-only, nothing stored): ISO=/path/to/Dissidia-012.iso node tests/s7_podium_iso.mjs
import { start, page, shot } from './lib2.mjs';
const ISO = process.env.ISO; if (!ISO) { console.error('Set ISO=...'); process.exit(2); }
const env = await start();
try {
  const p = await page(env, { w: 1280, h: 900 });
  await p.addInitScript(() => localStorage.setItem('dissidia-isobanner-never', '1'));
  await p.goto(env.url + '#/players'); await p.waitForSelector('#podium[data-mode="3d"]', { timeout: 30000 });
  await p.evaluate(() => { document.body.insertAdjacentHTML('beforeend', '<input type="file" id="__iso" style="position:fixed;left:0;bottom:0;width:1px;height:1px;opacity:0">'); });
  await p.setInputFiles('#__iso', ISO);
  await p.evaluate(async () => { await window.__spectator.useIsoFile(document.getElementById('__iso').files[0]); });
  await p.waitForSelector('#podium[data-models="iso"]', { timeout: 120000 });
  await p.evaluate(() => new Promise((r) => setTimeout(r, 1500)));
  await shot(p, 's7_podium_iso'); console.log(p.errs);
} finally { await env.stop(); }
