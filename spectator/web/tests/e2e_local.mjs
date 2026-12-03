// End-to-end screenshots against a LOCAL spectator server that real game copies publish to: E2E_URL=http://127.0.0.1:8830 SHOTS=dir node tests/e2e_local.mjs
import { chromium } from 'playwright-core';
import fs from 'node:fs';
const url = process.env.E2E_URL || 'http://127.0.0.1:8830', out = process.env.SHOTS || 'shots'; fs.mkdirSync(out, { recursive: true });
const browser = await chromium.launch({ executablePath: process.env.CHROME || '/usr/bin/google-chrome', headless: true, args: ['--no-sandbox', '--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist', '--enable-webgl'] });
try {
  const p = await (await browser.newContext({ viewport: { width: 1440, height: 900 } })).newPage(); const errs = [];
  p.on('pageerror', (e) => errs.push(e.message));
  await p.goto(url + '/'); await p.waitForSelector('.mcard', { timeout: 420000 });
  await p.screenshot({ path: out + '/e2e_1_lobby.png' });
  await p.click('.mcard'); await p.waitForSelector('.stage[data-viewer]', { timeout: 90000 });
  await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.clock > 8, null, { timeout: 90000 });
  await p.screenshot({ path: out + '/e2e_2_live.png' });
  console.log('live ok');
  const id = decodeURIComponent(p.url().split('/live/')[1]);
  await p.waitForSelector('#end-screen', { timeout: 420000 }).catch(() => {}); await p.screenshot({ path: out + '/e2e_2b_end.png' });
  await p.evaluate((i) => { window.__stored = false; const t = setInterval(async () => { try { if ((await (await fetch('/api/matches')).json()).matches.some((m) => m.id === i)) { window.__stored = true; clearInterval(t); } } catch (e) { /* retry */ } }, 1000); }, id);
  await p.waitForFunction(() => window.__stored, null, { timeout: 420000 });
  await p.goto(url + '/#/match/' + id); await p.waitForSelector('.stage[data-viewer]', { timeout: 90000 });
  await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.frames.length > 30, null, { timeout: 90000 });
  await p.evaluate(() => { const v = window.__spectator.view; v.session.paused = true; v.syncPlay(); v.session.seek(Math.min(20, v.session.frames.length / 30 / 2)); });
  await p.waitForTimeout(800); await p.screenshot({ path: out + '/e2e_3_replay.png' });
  console.log('replay ok', id, errs);
} finally { await browser.close(); }
