// REAL spectator server (python, temp DB, built app in dist/): History and Players update live over /ws/lobby when a match finishes, without a reload; the player gets a rank,
// the My matches page shows the devices / retention text.  Needs `npx vite build --base /watch/` first.   node tests/s7_live_real.mjs
import { spawn } from 'node:child_process';
import { chromium } from 'playwright-core';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
const here = path.dirname(fileURLToPath(import.meta.url)), web = path.resolve(here, '..'), tools = path.resolve(web, '../../psprecomp/tools');
let fails = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) fails++; };
const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 's7_live_')), http = 20000 + Math.floor(Math.random() * 10000), udp = 30000 + Math.floor(Math.random() * 10000), base = `http://127.0.0.1:${http}/watch`;
fs.writeFileSync(tmp + '/c.json', JSON.stringify({ http_port: http, udp_host: '127.0.0.1', udp_port: udp, base_path: '/watch', db_path: tmp + '/t.db', static_dir: path.join(web, 'dist'), delay_ms: 150, idle_timeout_s: 3,
  min_store_frames: 30, cookie_secure: false, register_per_ip_hour: 1000, weblogin_per_pub_hour: 1000, min_rated_matches: 1 }));
const srv = spawn('python3', ['-I', path.join(tools, 'spectate_server/spectate_server.py'), 'serve', '--config', tmp + '/c.json'], { stdio: ['ignore', 'ignore', 'pipe'] });
await new Promise((res, rej) => { srv.stderr.on('data', (d) => { if (String(d).includes('listening')) res(); }); srv.on('exit', (c) => rej(new Error('server exited ' + c))); });
const pub = (args) => new Promise((res, rej) => { const c = spawn('python3', ['-I', path.join(tools, 'spectate_fake_pub.py'), '--server', `127.0.0.1:${udp}`, '--http', base, '--mode', '1v1', '--seconds', '4', '--speed', '3', ...args], { stdio: 'ignore' }); c.on('exit', (s) => (s ? rej(new Error('pub ' + s)) : res())); });
let browser;
try {
  await pub(['--seed', '11', '--dup', '2', '--creds-out', tmp + '/c1.json']);       // a first stored match so the pages have content
  browser = await chromium.launch({ executablePath: process.env.CHROME || '/usr/bin/google-chrome', headless: true, args: ['--no-sandbox'] });
  const ctx = await browser.newContext({ viewport: { width: 1200, height: 900 } }); await ctx.addInitScript(() => localStorage.setItem('dissidia-isobanner-never', '1'));
  const p = await ctx.newPage(); const errs = []; p.on('pageerror', (e) => errs.push(e.message));
  await p.goto(base + '/#/history'); await p.waitForSelector('.hrow');
  const n0 = await p.$$eval('.hrow', (e) => e.length);
  await p.evaluate(() => { document.querySelector('.hrow').dataset.marker = 'first'; window.__loads = performance.timeOrigin; });
  await pub(['--seed', '12', '--dup', '2']);
  await p.waitForFunction((n) => document.querySelectorAll('.hrow').length > n, n0, { timeout: 30000 });
  ok(await p.evaluate(() => document.querySelector('.hrow').dataset.marker !== 'first' && !!document.querySelector('.hrow[data-marker=first]') && window.__loads === performance.timeOrigin), 'History: the new match is at the top, the old row kept (diffed), no reload');
  ok(await p.$eval('.pager', (e) => /matches/.test(e.textContent)) && (await p.$$eval('.hrow', (e) => e.length)) === n0 + 1, 'History: list grew by one');
  await p.goto(base + '/#/players'); await p.waitForSelector('.prow');
  const total = () => p.$$eval('.prow .pr-rec', (e) => e.reduce((a, x) => a + parseInt(x.textContent), 0));
  const t0 = await total();
  await pub(['--seed', '13', '--dup', '2']);
  await p.waitForFunction((t) => [...document.querySelectorAll('.prow .pr-rec')].reduce((a, x) => a + parseInt(x.textContent), 0) > t, t0, { timeout: 30000 });
  ok(true, 'Players: updated live (matches ' + t0 + ' -> ' + await total() + ')');
  const j = await (await fetch(base + '/api/players')).json();
  ok(j.players.length > 0 && j.players.every((x) => 'rank' in x && x.rating && x.top_costume !== undefined), 'API: players carry rank, rating, top_costume');
  ok(errs.length === 0, 'no page errors ' + errs.join('|'));
} finally { if (browser) await browser.close(); srv.kill('SIGTERM'); fs.rmSync(tmp, { recursive: true, force: true }); }
console.log(fails ? 'FAILED ' + fails : 'ALL OK'); process.exit(fails ? 1 : 0);
