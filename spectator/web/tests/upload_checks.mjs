// "Upload a replay" on My matches, whole path: the built app (npx vite build --base /watch/), the real server, the real converter and the game in its sandbox.
// Run: WORK=<work folder with disc0, ms0, build/> SAVE=<replay of a whole fight> [CUT=<one saved before the end>] node tests/upload_checks.mjs      (Linux with bwrap; about 2 minutes for a 3 minute fight)
import { spawn, spawnSync } from 'node:child_process';
import { chromium } from 'playwright-core';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
const web = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..'), tools = path.resolve(web, '../../psprecomp/tools'), { WORK, SAVE, CUT } = process.env, SHOTS = process.env.SHOTS;
if (!WORK || !SAVE) { console.error('WORK and SAVE are needed'); process.exit(2); }
let fails = 0; const ok = (c, m) => { console.log((c ? 'ok   ' : 'FAIL ') + m); if (!c) fails++; };
const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'upload_checks_')), http = 20000 + Math.floor(Math.random() * 10000), base = `http://127.0.0.1:${http}/watch`;
fs.writeFileSync(tmp + '/c.json', JSON.stringify({ http_port: http, udp_host: '127.0.0.1', udp_port: http + 10000, base_path: '/watch', db_path: tmp + '/t.db', static_dir: web + '/dist', cookie_secure: false, replay_jobs_dir: tmp + '/jobs' }));
const py = (f, ...a) => spawn('python3', ['-I', path.join(tools, 'spectate_server', f), ...a], { stdio: ['ignore', 'pipe', 'pipe'] });
const srv = py('spectate_server.py', 'serve', '--config', tmp + '/c.json'); await new Promise((r) => srv.stderr.on('data', (d) => { if (String(d).includes('listening')) r(); }));
let wk, browser; const start = () => { wk = py('replay_worker.py', '--jobs', tmp + '/jobs', '--work', WORK); wk.stdout.on('data', (d) => process.stdout.write('  [converter] ' + d)); wk.stderr.on('data', (d) => process.stdout.write('  [converter] ' + d)); };
try {
  const post = async (p, headers = {}) => (await fetch(base + p, { method: 'POST', headers, body: '{}' })).json();
  const cr = await post('/api/register'), wl = await post('/api/weblogin', { 'X-Spectate-Publisher': cr.publisher_id, 'X-Spectate-Token': cr.token });
  // a memory stick with the save and other things, a .zip of it (deflated) and a damaged save
  fs.mkdirSync(tmp + '/stick/SAVEDATA/OTHER', { recursive: true }); fs.writeFileSync(tmp + '/stick/SAVEDATA/OTHER/DATA.BIN', 'x'); fs.cpSync(SAVE, tmp + '/stick/SAVEDATA/ULUS10566Replay00', { recursive: true });
  spawnSync('python3', ['-I', '-c', 'import shutil,sys; shutil.make_archive(sys.argv[1], "zip", sys.argv[2])', tmp + '/save', tmp + '/stick']);
  fs.cpSync(SAVE, tmp + '/bad', { recursive: true }); fs.rmSync(tmp + '/bad/WALK.BIN', { force: true }); const rb = fs.readFileSync(tmp + '/bad/REPLAY.BIN'); rb.fill(0x5a, 64); fs.writeFileSync(tmp + '/bad/REPLAY.BIN', rb);
  browser = await chromium.launch({ executablePath: process.env.CHROME || '/usr/bin/google-chrome', headless: true, args: ['--no-sandbox'] });
  const p = await (await browser.newContext({ viewport: { width: 1200, height: 900 } })).newPage(), errs = []; p.on('pageerror', (e) => errs.push(e.message));
  await p.goto(base + '/#/history'); await p.locator('#up-link').click(); await p.locator('#me-signin').waitFor(); ok(true, 'Battles > Upload a replay leads to the sign-in');
  await p.goto(wl.link); await p.locator('#me-signin-now').click(); await p.locator('#me-upload').waitFor(); ok(await p.locator('#up-pick-folder').isVisible(), 'signed in: the upload panel with its folder button');
  await p.setInputFiles('#up-files', { name: 'holiday.jpg', mimeType: 'image/jpeg', buffer: Buffer.from('x') }); await p.waitForFunction(() => /No Battle Replay save/.test(document.querySelector('#up-msg').textContent)); ok(true, 'something else is turned down on the page');
  await p.setInputFiles('#up-folder', tmp + '/stick'); await p.locator('#up-list li').first().waitFor();
  ok(await p.locator('#up-list li').count() === 1 && /Waiting/.test(await p.locator('#up-list').innerText()), 'a whole memory stick folder: its one replay is uploaded and waits');
  await p.setInputFiles('#up-files', tmp + '/save.zip'); await p.waitForFunction(() => document.querySelectorAll('#up-list li').length === 2); ok(true, 'the same save as a .zip');
  const files = fs.readdirSync(tmp + '/jobs/in').map((d) => fs.readdirSync(tmp + '/jobs/in/' + d).sort().map((f) => f + fs.readFileSync(`${tmp}/jobs/in/${d}/${f}`).toString('base64')).join()); ok(files.length === 2 && files[0] === files[1] && files[0].includes(fs.readFileSync(SAVE + '/REPLAY.BIN').toString('base64')), 'both arrived whole and equal');
  await p.setInputFiles('#up-files', [tmp + '/bad/REPLAY.BIN', tmp + '/bad/PARAM.SFO']); await p.waitForFunction(() => document.querySelectorAll('#up-list li').length === 3);
  if (SHOTS) await p.screenshot({ path: SHOTS + '/upload_waiting.png' });
  if (CUT) { await p.setInputFiles('#up-folder', CUT); await p.waitForFunction(() => document.querySelectorAll('#up-list li').length === 4); }
  start(); await p.locator('#up-list [data-state=converting]').waitFor({ timeout: 15000 }); ok(true, 'the page shows that it is being converted');
  await p.waitForFunction(() => { const l = [...document.querySelectorAll('#up-list li')]; return l.length >= 3 && l.every((x) => /done|failed/.test(x.dataset.state)); }, null, { timeout: 900000, polling: 1000 });
  const st = await p.locator('#up-list li').evaluateAll((l) => l.map((x) => x.dataset.state + ': ' + x.innerText.replace(/\s+/g, ' '))); console.log('  ' + st.join('\n  '));
  if (CUT) ok(/^failed.*does not play back/.test(st.shift()), 'a replay that stops before the fight does is refused');
  ok(/^failed/.test(st[0]) && /could not play|does not play back/.test(st[0]), 'the damaged save gets a reason'); ok(/^done.*already/.test(st[1]) && /^done.*Ready/.test(st[2]), 'the first is ready, the second is the same fight');
  ok(await p.locator('.me-row').count() === 1, 'it is in My matches by itself, once');
  if (SHOTS) await p.screenshot({ path: SHOTS + '/upload_done.png' });
  await p.locator('#up-list li[data-state=done]').last().locator('a').click(); await p.waitForURL(/#\/match\//); await p.waitForFunction(() => /Player 1/i.test(document.body.innerText)); ok(true, 'Watch opens the match: ' + await p.title());
  const m = (await (await fetch(base + '/api/matches')).json()); ok(m.total === 1 && m.matches[0].details.replay && !(await (await fetch(base + '/api/players')).json()).total, 'listed for everyone as a saved replay, nobody is ranked');
  if (process.env.OUT) fs.writeFileSync(process.env.OUT, Buffer.from(await (await fetch(`${base}/api/matches/${m.matches[0].id}/replay.bin`)).arrayBuffer()));
  await p.goto(base + '/#/me'); await p.locator('#me-upload').waitFor(); await p.context().clearCookies(); await p.setInputFiles('#up-folder', SAVE);
  await p.waitForFunction(() => /signed out/.test(document.querySelector('#up-msg').textContent)); ok(true, 'a sign-in that ran out is named as such');
  await p.goto((await post('/api/weblogin', { 'X-Spectate-Publisher': cr.publisher_id, 'X-Spectate-Token': cr.token })).link); await p.locator('#me-signin-now').click(); await p.locator('#me-upload').waitFor();
  await p.setViewportSize({ width: 390, height: 800 }); await p.goto(base + '/#/me'); await p.locator('#me-upload').waitFor(); ok(await p.evaluate(() => document.documentElement.scrollWidth <= innerWidth), 'fits a phone');
  if (SHOTS) await p.screenshot({ path: SHOTS + '/upload_phone.png' });
  ok(['in', 'out', 'run', 'work'].every((d) => !fs.readdirSync(tmp + '/jobs/' + d).length), 'no files are left behind'); ok(!errs.length, 'no page errors ' + errs.join('; '));
} catch (e) { ok(false, e.message.split('\n')[0] + ' | page says: ' + await browser?.contexts()[0]?.pages()[0]?.locator('#up-msg').textContent({ timeout: 1000 }).catch(() => '')); } finally { await browser?.close(); wk?.kill(); srv.kill(); fs.rmSync(tmp, { recursive: true, force: true }); }
console.log(fails ? fails + ' FAILED' : 'all passed'); process.exit(fails ? 1 : 0);
