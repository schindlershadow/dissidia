// Test harness: mock server + vite dev server + system Chrome through playwright-core. No sleeps/polling: everything waits on conditions.
import { spawn } from 'node:child_process';
import { createServer } from 'vite';
import { chromium } from 'playwright-core';
import path from 'node:path';
import fs from 'node:fs';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url)), root = path.resolve(here, '..');
export const SHOTS = process.env.SHOTS || path.join(root, 'shots');
fs.mkdirSync(SHOTS, { recursive: true });

export async function start({ mockPort = 21000 + Math.floor(Math.random() * 9000), art = false } = {}) {
  const mock = spawn('node', ['mock/server.mjs', String(mockPort)], { cwd: root, stdio: ['ignore', 'pipe', 'inherit'] });
  await new Promise((res, rej) => { mock.stdout.on('data', (d) => { if (String(d).includes('mock spectator server')) res(); }); mock.on('exit', (c) => rej(new Error('mock exited ' + c))); });
  process.env.SPECTATOR_BASE = '/';     // the mock tests run at the root; production is /watch/
  process.env.SPECTATOR_SERVER = `http://127.0.0.1:${mockPort}`;
  const vite = await createServer({ root, logLevel: 'error', server: { port: 0, host: '127.0.0.1' }, configFile: path.join(root, 'vite.config.js') });
  await vite.listen();
  const url = `http://127.0.0.1:${vite.httpServer.address().port}/`;
  const browser = await chromium.launch({ executablePath: process.env.CHROME || '/usr/bin/google-chrome', headless: true,
    args: ['--no-sandbox', ...(process.env.GL === 'gpu' ? ['--use-gl=angle', '--use-angle=gl-egl'] : ['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader']), '--ignore-gpu-blocklist', '--enable-webgl'] });   // GL=gpu: the machine's real GPU (perf probes)
  // the game pictures come from GitHub (src/art.js): off in the tests unless one asks (tests/art.mjs serves stand-ins)
  if (!art) { const nc = browser.newContext.bind(browser); browser.newContext = async (o) => { const ctx = await nc(o); await ctx.addInitScript(() => { try { localStorage.setItem('dissidia-art', 'off'); } catch (e) { /* ignore */ } }); return ctx; }; }
  return { url, browser, mockPort, async stop() { await browser.close(); await vite.close(); mock.kill('SIGTERM'); } };
}
export async function page(env, { w = 1440, h = 900, reduced = false, mobile = false, banner = false } = {}) {
  const ctx = await env.browser.newContext({ viewport: { width: w, height: h }, reducedMotion: reduced ? 'reduce' : 'no-preference', deviceScaleFactor: 1, ...(mobile ? { isMobile: true, hasTouch: true } : {}) });
  if (!banner) await ctx.addInitScript(() => { try { localStorage.setItem('dissidia-isobanner-never', '1'); } catch (e) { /* ignore */ } });   // the no-disc banner only in its own test
  const p = await ctx.newPage(); const errs = [];
  p.on('pageerror', (e) => errs.push('pageerror: ' + e.message)); p.on('console', (m) => { if (m.type() === 'error') errs.push('console: ' + m.text()); });
  p.errs = errs; return p;
}
export const shot = async (p, name, opts = {}) => { const f = path.join(SHOTS, name + '.png'); await p.screenshot({ path: f, ...opts }); console.log('shot', f); return f; };
