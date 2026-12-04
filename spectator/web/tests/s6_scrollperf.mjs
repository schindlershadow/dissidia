// History page scroll cost at phone size with 6x CPU throttle (Chromium; the layers that were slow in Firefox for Android cost here too): frame times while scrolling.  node tests/s6_scrollperf.mjs [label]
import { start, page } from './lib2.mjs';
const env = await start();
try {
  const p = await page(env, { w: 390, h: 844, mobile: true });
  const cdp = await p.context().newCDPSession(p); await cdp.send('Emulation.setCPUThrottlingRate', { rate: 6 });
  await p.goto(env.url + '#/history'); await p.waitForSelector('.hrow', { timeout: 30000 });
  const n = await p.$$eval('.hrow', (e) => e.length);
  const r = await p.evaluate(() => new Promise((res) => {
    const ft = []; let last = performance.now(), y = 0, dir = 1, t0 = last; const el = document.scrollingElement; el.scrollTop = 0;
    const step = (t) => { ft.push(t - last); last = t; y += dir * 14; if (y > el.scrollHeight - innerHeight || y < 0) { dir = -dir; y = Math.max(0, Math.min(y, el.scrollHeight - innerHeight)); } el.scrollTop = y; if (t - t0 < 4000) requestAnimationFrame(step); else res(ft); };
    requestAnimationFrame(step);
  }));
  r.shift(); r.sort((a, b) => a - b); const avg = r.reduce((a, b) => a + b, 0) / r.length;
  console.log(process.argv[2] || 'run', 'rows', n, 'frames', r.length, 'avg ms', avg.toFixed(1), 'median', r[r.length >> 1].toFixed(1), 'p95', r[Math.floor(r.length * .95)].toFixed(1), 'max', r[r.length - 1].toFixed(1));
} finally { await env.stop(); }
