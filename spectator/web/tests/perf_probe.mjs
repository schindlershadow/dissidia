// Perf probe: REPLAY=<file> [VIEWER=3d|2d] [CPU=4] [MOBILE=1] [SECONDS=8] [SEEK=0.3] [SETTINGS='{"stageDetail":"simple"}'] [ISO=<disc image>] [CDP=http://127.0.0.1:9222 SITE=<url>]
// Prints one JSON line of frame times (p50 / p95), draw calls, triangles, main-thread time per second and heap. With CDP + SITE it drives a real phone's Chrome instead (see docs/spectator.md "Performance").
import { chromium } from 'playwright-core';
import { start, page } from './lib2.mjs';
import { openReplay, measure } from './perf_lib.mjs';
const REPLAY = process.env.REPLAY, viewer = process.env.VIEWER || '3d', cpu = +(process.env.CPU || 1), mobile = process.env.MOBILE === '1';
const settings = JSON.parse(process.env.SETTINGS || '{}'), seekK = +(process.env.SEEK || 0.3), seconds = +(process.env.SECONDS || 8);
if (!REPLAY && !process.env.MATCH) { console.error('Set REPLAY=/path/to/replay.json (or MATCH=<stored id> with SITE)'); process.exit(2); }
let env, p, closeAll;
if (process.env.CDP) {
  const browser = await chromium.connectOverCDP(process.env.CDP); const ctx = browser.contexts()[0]; p = ctx.pages()[0]; await p.bringToFront(); await p.goto('about:blank'); p.errs = []; env = { url: process.env.SITE };
  closeAll = async () => { await p.goto('about:blank'); };   // (the phone's tab stays open; a hidden new tab would not run animation frames)
} else { env = await start(); p = await page(env, mobile ? { w: 412, h: 915, mobile: true } : { w: 1280, h: 720 }); closeAll = async () => { await env.stop(); }; }
try {
  const go = await openReplay(p, REPLAY, { settings, seekK, viewer }); await go(env.url);
  if (process.env.ISO || process.env.ISO_DEVICE) {   // ISO = a file on this machine; ISO_DEVICE = a path on the phone (raw CDP DOM.setFileInputFiles: no 1.7 GB upload)
    await p.evaluate(() => { document.body.insertAdjacentHTML('beforeend', '<input type="file" id="__iso" style="position:fixed;left:0;bottom:0;width:1px;height:1px;opacity:0">'); });
    if (process.env.ISO_DEVICE) { const c = await p.context().newCDPSession(p), { root } = await c.send('DOM.getDocument'), { nodeId } = await c.send('DOM.querySelector', { nodeId: root.nodeId, selector: '#__iso' }); await c.send('DOM.setFileInputFiles', { files: [process.env.ISO_DEVICE], nodeId }); }
    else await p.setInputFiles('#__iso', process.env.ISO);
    await p.evaluate(async () => { await window.__spectator.useIsoFile(document.getElementById('__iso').files[0]); });
    await p.waitForFunction(() => { const d = document.querySelector('.stage').dataset; return d.viewer === '2d' ? ['real', 'blockout'].includes(d.map2d) : d.models === 'iso' && ['on', 'failed', 'simple', 'nodisc'].includes(d.realstage); }, null, { timeout: 300000 });
  }
  if (process.env.FS === '1') {   // fullscreen as a viewer watches it (native requestFullscreen from a user-gesture evaluate, else the pseudo fullscreen)
    const c = await p.context().newCDPSession(p); await c.send('Runtime.evaluate', { expression: 'window.__spectator.view.toggleFs()', userGesture: true });
    await p.waitForFunction(() => document.querySelector('.stage-frame').classList.contains('fs-on'), null, { timeout: 10000 }); await p.evaluate(() => new Promise((r) => setTimeout(r, 1500)));
  }
  const r = await measure(p, { seconds, cpu });
  console.log(JSON.stringify({ fs: process.env.FS === '1', viewer, cpu, mobile, iso: !!(process.env.ISO || process.env.ISO_DEVICE), stage: await p.evaluate(() => { const d = document.querySelector('.stage').dataset; return d.realstage || d.map2d; }), settings, ...r }));
  if (p.errs && p.errs.length) console.log('errors:', p.errs.slice(0, 5));
} finally { await closeAll(); }
