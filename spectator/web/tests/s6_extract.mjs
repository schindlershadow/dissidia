// Extracted-disc store with the REAL disc (no file handles = the Firefox / Safari / phone path, emulated in Chromium): ISO=<disc> REPLAY=<replay.json>
// OPFS size before / after extraction, reload auto-load with no prompt, real models + stage from the archive alone, "Forget saved disc" frees it.
import { start, page } from './lib2.mjs';
const ISO = process.env.ISO, REPLAY = process.env.REPLAY; if (!ISO || !REPLAY) { console.error('Set ISO= and REPLAY='); process.exit(2); }
const env = await start(); let fail = 0; const ok = (c, m) => { console.log(c ? 'ok  ' : 'FAIL', m); if (!c) fail++; };
const opfsSize = (p) => p.evaluate(async () => { const walk = async (d) => { let n = 0; for await (const [, h] of d.entries()) n += h.kind === 'file' ? (await h.getFile()).size : await walk(h); return n; }; return walk(await navigator.storage.getDirectory()); });
const mb = (n) => (n / 1048576).toFixed(1) + ' MB';
try {
  const p = await page(env, { w: 1280, h: 720 }); await p.addInitScript(() => { delete window.showOpenFilePicker; localStorage.setItem('dissidia-spectator-settings', JSON.stringify({ fx: 'off', renderer: '3d', stageDetail: 'lite' })); });
  await p.goto(env.url); await p.waitForSelector('#bell', { state: 'attached' });
  const before = await opfsSize(p); console.log('OPFS before', mb(before));
  await p.evaluate(() => { document.body.insertAdjacentHTML('beforeend', '<input type="file" id="__iso" style="position:fixed;left:0;bottom:0;width:1px;height:1px;opacity:0">'); }); await p.setInputFiles('#__iso', ISO);
  const t0 = Date.now();
  await p.evaluate(async () => { await window.__spectator.useIsoFile(document.getElementById('__iso').files[0]); await window.__spectator.keepCopy(); });
  const after = await opfsSize(p); console.log('OPFS after', mb(after), 'in', Date.now() - t0, 'ms');
  ok(after > 40e6 && after < 450e6, 'archive holds the characters, stages, music and banter voices (' + mb(after) + ', the disc is 1.7 GB)');
  await p.reload(); await p.waitForSelector('#bell', { state: 'attached' }); await p.waitForFunction(() => window.__spectator.isoState.ready, null, { timeout: 20000 });
  ok(await p.evaluate(() => window.__spectator.isoState.via) === 'extract', 'reload: loaded from the archive with no picker and no prompt');
  ok(await p.$eval('#iso-btn .lbl', (e) => e.textContent) === 'Disc loaded from last visit', 'status: Disc loaded from last visit');
  await p.setInputFiles('#replay-file', REPLAY); await p.waitForSelector('.stage[data-viewer="3d"]', { timeout: 60000 });
  await p.waitForFunction(() => document.querySelector('.stage').dataset.models === 'iso', null, { timeout: 120000 });
  await p.waitForFunction(() => ['on', 'failed'].includes(document.querySelector('.stage').dataset.realstage), null, { timeout: 120000 });
  const d = await p.evaluate(() => ({ m: document.querySelector('.stage').dataset.models, s: document.querySelector('.stage').dataset.realstage }));
  ok(d.m === 'iso' && d.s === 'on', 'real models and the real stage come from the archive alone: ' + JSON.stringify(d));
  ok(await p.evaluate(() => window.__spectator.isoState.extractBytes) > 40e6, 'stored size known (' + mb(await p.evaluate(() => window.__spectator.isoState.extractBytes)) + ')');
  await p.evaluate(async () => { const a = await import('/src/iso/state.js'); await a.forgetDisc(); });
  const gone = await opfsSize(p); ok(gone < 1e6, 'Forget saved disc frees the storage (' + mb(gone) + ')');
  console.log('errors', p.errs); ok(p.errs.length === 0, 'no page errors');
} finally { await env.stop(); }
process.exit(fail ? 1 : 0);
