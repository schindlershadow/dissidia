// Scroll cost of History / Players / Live at phone size with CPU throttle. Frame vsync is disabled (--disable-frame-rate-limit) so rAF intervals are real frame costs
// (p95 < 16 ms is the target at 4x and 6x).  node tests/s7_scrollperf.mjs [label]   env RATES=4,6  PAGES=history,players,live
import { spawn } from 'node:child_process';
import { createServer } from 'vite';
import { chromium } from 'playwright-core';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
const mockPort = 8890 + Math.floor(Math.random() * 90);
const mock = spawn('node', ['mock/server.mjs', String(mockPort)], { cwd: root, stdio: ['ignore', 'pipe', 'inherit'] });
await new Promise((res, rej) => { mock.stdout.on('data', (d) => { if (String(d).includes('mock spectator server')) res(); }); mock.on('exit', (c) => rej(new Error('mock exited ' + c))); });
process.env.SPECTATOR_BASE = '/'; process.env.SPECTATOR_SERVER = `http://127.0.0.1:${mockPort}`;
const vite = await createServer({ root, logLevel: 'error', server: { port: 0, host: '127.0.0.1' }, configFile: path.join(root, 'vite.config.js') });
await vite.listen(); const url = `http://127.0.0.1:${vite.httpServer.address().port}/`;
const browser = await chromium.launch({ executablePath: '/usr/bin/google-chrome', headless: true, args: ['--no-sandbox', '--disable-frame-rate-limit', '--disable-gpu-vsync', '--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader'] });
const rates = (process.env.RATES || '4,6').split(',').map(Number), pages = (process.env.PAGES || 'history,players,live').split(',');
const sel = { history: ['#/history', '.hrow'], players: ['#/players', 'a.link-plate'], live: ['#/', '.mcard'] };
const out = {};
try {
  for (const pg of pages) for (const rate of rates) {
    const ctx = await browser.newContext({ viewport: { width: 390, height: 844 }, isMobile: true, hasTouch: true, deviceScaleFactor: 2 });
    const p = await ctx.newPage(); const cdp = await ctx.newCDPSession(p);
    await p.goto(url + sel[pg][0]); await p.waitForSelector(sel[pg][1], { timeout: 30000 });
    await cdp.send('Emulation.setCPUThrottlingRate', { rate });
    const r = await p.evaluate(() => new Promise((res) => {
      const ft = []; let last = 0, y = 0, dir = 1, t0 = 0; const el = document.scrollingElement; el.scrollTop = 0;
      const step = (t) => { if (!t0) { t0 = t; last = t; } else ft.push(t - last); last = t; y += dir * 14; const mx = Math.max(1, el.scrollHeight - innerHeight);
        if (y > mx || y < 0) { dir = -dir; y = Math.max(0, Math.min(y, mx)); } el.scrollTop = y; if (t - t0 < 4000) requestAnimationFrame(step); else res({ ft, h: el.scrollHeight }); };
      requestAnimationFrame(step);
    }));
    const f = r.ft.sort((a, b) => a - b), q = (x) => f[Math.min(f.length - 1, Math.floor(f.length * x))];
    out[`${pg}@${rate}x`] = { frames: f.length, p50: +q(.5).toFixed(1), p95: +q(.95).toFixed(1), max: +f[f.length - 1].toFixed(1), height: r.h };
    console.log(process.argv[2] || 'run', pg, rate + 'x', JSON.stringify(out[`${pg}@${rate}x`]));
    await ctx.close();
  }
} finally { await browser.close(); await vite.close(); mock.kill('SIGTERM'); }
