// Sound events reach the audio player (refs #179, "no music or voices on match 6"): REAL spectator server (temp DB, app built from src/) + the fake publisher with --audio (SE / VOICE / BGM).
//  LIVE (ws) : every published sound event arrives at MatchAudio (stats.snd counts), the bgm of the very first frame included.
//  REPLAY    : the stored match gives the same counts; no ISO needed (the counters sit before the ISO check), and with no disc the bundled music starts.
//  ISO=<disc.iso> (gated): the disc's own music / effects / voices start for a stored real match (SERVER=http://127.0.0.1:8866/watch MATCH=6 or the fake match).   node tests/s14_audio_flow.mjs
import { spawn, execFileSync } from 'node:child_process';
import { chromium } from 'playwright-core';
import fs from 'node:fs'; import os from 'node:os'; import path from 'node:path';
import { fileURLToPath } from 'node:url';
const here = path.dirname(fileURLToPath(import.meta.url)), web = path.resolve(here, '..'), tools = path.resolve(web, '../../psprecomp/tools');
let fails = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) fails++; };
const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 's14_')), http = 20000 + Math.floor(Math.random() * 10000), udp = 30000 + Math.floor(Math.random() * 10000), base = `http://127.0.0.1:${http}/watch`;
execFileSync('npx', ['vite', 'build', '--outDir', tmp + '/web', '--emptyOutDir'], { cwd: web, env: { ...process.env, SPECTATOR_BASE: '/watch/' }, stdio: 'ignore' });
fs.writeFileSync(tmp + '/c.json', JSON.stringify({ http_port: http, udp_host: '127.0.0.1', udp_port: udp, base_path: '/watch', db_path: tmp + '/t.db', static_dir: tmp + '/web', delay_ms: 150, idle_timeout_s: 3,
  min_store_frames: 30, cookie_secure: false, register_per_ip_hour: 1000, weblogin_per_pub_hour: 1000, min_rated_matches: 1 }));
const srv = spawn('python3', ['-I', path.join(tools, 'spectate_server/spectate_server.py'), 'serve', '--config', tmp + '/c.json'], { stdio: ['ignore', 'ignore', 'pipe'] });
const kids = [srv]; let browser;
const finish = async (code) => { try { if (browser) await browser.close(); } catch (e) { /* closed */ } for (const k of kids) k.kill('SIGTERM'); fs.rmSync(tmp, { recursive: true, force: true }); process.exit(code); };
try {
  await new Promise((res, rej) => { srv.stderr.on('data', (d) => { if (String(d).includes('listening')) res(); }); srv.on('exit', (c) => rej(new Error('server exited ' + c))); });
  const SECS = 14;
  const pub = spawn('python3', ['-I', path.join(tools, 'spectate_fake_pub.py'), '--server', `127.0.0.1:${udp}`, '--http', base, '--mode', '1v1', '--seconds', String(SECS), '--speed', '1', '--audio', '--seed', '21'], { stdio: 'ignore' }); kids.push(pub);
  const pubDone = new Promise((res) => pub.on('exit', res));
  browser = await chromium.launch({ executablePath: process.env.CHROME || '/usr/bin/google-chrome', headless: true, args: ['--no-sandbox', '--autoplay-policy=no-user-gesture-required'] });
  const ctx = await browser.newContext({ viewport: { width: 1000, height: 700 } }); await ctx.addInitScript(() => { localStorage.setItem('dissidia-isobanner-never', '1'); localStorage.setItem('dissidia-spectator-settings', JSON.stringify({ renderer: '2d', fx: 'off' })); });
  const p = await ctx.newPage(); const errs = []; p.on('pageerror', (e) => errs.push(e.message));
  await p.goto(base + '/#/');
  const id = await p.evaluate(async (b) => { for (let i = 0; i < 100; i++) { const j = await (await fetch(b + '/api/live')).json(); if (j.matches && j.matches.length) return j.matches[0].id; await new Promise((r) => setTimeout(r, 200)); } return null; }, base);
  ok(!!id, 'the publisher\'s match is live: ' + id);
  await p.goto(base + '/#/live/' + id); await p.waitForSelector('.stage[data-viewer]', { timeout: 30000 }); await p.mouse.click(5, 5);
  await pubDone; await p.waitForFunction(() => window.__spectator.view.session.endSeen, null, { timeout: 30000 });
  const live = await p.evaluate(() => { const s = window.__spectator.view.session, c = { se: 0, voice: 0, bgm: 0 }; for (const e of s.eventLog) if (e.k === 'snd') c[e.kind]++; const d = { se: 0, voice: 0, bgm: 0 }; for (const e of s.eventLog) if (e.k === 'snd' && e.t <= s.clock) d[e.kind]++; return { log: c, due: d, played: window.__spectatorAudio.snd, first: s.eventLog.find((e) => e.k === 'snd' && e.kind === 'bgm') }; });
  console.log('live', JSON.stringify(live));
  const want = { se: Math.floor((SECS * 30 + 2) / 6), voice: Math.ceil(SECS * 30 / 45) }; void want;
  ok(live.log.se > 40 && live.log.voice > 5 && live.log.bgm >= 3, 'LIVE: session got ' + JSON.stringify(live.log) + ' sound events (se, voice, bgm incl. the first frame)');
  ok(live.first && live.first.on && live.first.cue === 98, 'LIVE: the bgm of the first frame is there (track ' + (live.first && live.first.cue) + ')');
  ok(live.played && ['se', 'voice', 'bgm'].every((k) => live.played[k] === live.due[k]), 'LIVE: every sound event the clock passed reached the audio player ' + JSON.stringify(live.played));
  // REPLAY of the stored match (the server stores it once the match ended)
  const sid = await p.evaluate(async (b) => { for (let i = 0; i < 100; i++) { const j = await (await fetch(b + '/api/matches')).json(); if (j.matches && j.matches.length) return j.matches[0].id; await new Promise((r) => setTimeout(r, 200)); } return null; }, base);
  ok(!!sid, 'stored as match ' + sid);
  const p2 = await ctx.newPage(); p2.on('pageerror', (e) => errs.push(e.message));
  await p2.goto(base + '/#/match/' + sid); await p2.waitForSelector('.stage[data-viewer]', { timeout: 30000 });
  await p2.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.frames.length > 60, null, { timeout: 30000 }); await p2.mouse.click(5, 5);
  await p2.waitForFunction(() => window.__spectator.view.session.ended || window.__spectator.view.session.clock >= window.__spectator.view.session.duration - 0.2, null, { timeout: 60000 });
  const rep = await p2.evaluate(() => { const s = window.__spectator.view.session, c = { se: 0, voice: 0, bgm: 0 }; for (const e of s.eventLog) if (e.k === 'snd') c[e.kind]++; const d = { se: 0, voice: 0, bgm: 0 }; for (const e of s.eventLog) if (e.k === 'snd' && e.t <= s.clock) d[e.kind]++; return { log: c, due: d, played: window.__spectatorAudio.snd, music: window.__spectatorAudio.music }; });
  console.log('replay', JSON.stringify(rep));
  ok(rep.log.se > 40 && rep.log.voice > 5 && rep.log.bgm >= 3, 'REPLAY: stored match has ' + JSON.stringify(rep.log));
  ok(rep.played && ['se', 'voice', 'bgm'].every((k) => rep.played[k] === rep.due[k]), 'REPLAY: every sound event the clock passed reached the audio player ' + JSON.stringify(rep.played));
  // the music picker (no disc): a bundled track of choice, none, back to the match's own; remembered
  const p4 = await ctx.newPage(); p4.on('pageerror', (e) => errs.push(e.message));
  await p4.goto(base + '/#/match/' + sid); await p4.waitForSelector('#music-pick'); await p4.mouse.click(5, 5);
  const amb = () => p4.evaluate(() => { const a = window.__spectator.view.audio.ambient; return a ? a.id : null; });
  await p4.waitForFunction(() => window.__spectator.view.audio.ambient, null, { timeout: 15000 });
  await p4.selectOption('#music-pick', 'cc:rock'); await p4.waitForTimeout(500); ok(await amb() === 'rock', 'picker: the chosen bundled track plays');
  await p4.selectOption('#music-pick', 'off'); await p4.waitForTimeout(500); ok(await amb() === null, 'picker: No music stops it');
  await p4.reload(); await p4.waitForSelector('#music-pick'); ok(await p4.inputValue('#music-pick') === 'off', 'picker: the choice is remembered');
  await p4.selectOption('#music-pick', 'auto');
  // leaving a paused match: the frozen sounds are dropped before the audio context runs again
  await p4.mouse.click(5, 5); await p4.waitForTimeout(1500);
  await p4.evaluate(() => window.__spectator.view.session.setPaused ? window.__spectator.view.session.setPaused(true) : (window.__spectator.view.session.paused = true));
  await p4.waitForTimeout(600); const before = await p4.evaluate(() => window.__spectatorAudio.flushes || 0);
  await p4.evaluate(() => { location.hash = '#/players'; }); await p4.waitForTimeout(600);
  ok(await p4.evaluate(() => window.__spectatorAudio.flushes || 0) === before + 1, 'leaving a paused match drops the frozen sounds');
  await p4.close();
  if (process.env.ISO) {   // gated: the disc's own sounds start (the fake match uses real cues of match 6: bgm 98, SE 21400096.., voices 21710000..)
    const p3 = await ctx.newPage(); p3.on('pageerror', (e) => errs.push(e.message));
    await p3.goto(base + '/#/match/' + sid); await p3.waitForSelector('.stage[data-viewer]', { timeout: 30000 });
    await p3.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.frames.length > 60, null, { timeout: 30000 }); await p3.mouse.click(5, 5);
    await p3.evaluate(() => { document.body.insertAdjacentHTML('beforeend', '<input type="file" id="__iso" style="position:fixed;left:0;bottom:0;width:1px;height:1px;opacity:0">'); });
    await p3.setInputFiles('#__iso', process.env.ISO); await p3.evaluate(async () => { await window.__spectator.useIsoFile(document.getElementById('__iso').files[0]); });
    await p3.waitForFunction(() => { const a = window.__spectatorAudio; return a.started.music > 0 && a.started.se > 3; }, null, { timeout: 120000 });
    const st = await p3.evaluate(() => ({ started: window.__spectatorAudio.started, music: window.__spectatorAudio.music }));
    ok(st.started.music > 0 && st.started.se > 3 && /^iso:/.test(st.music[0] || ''), 'ISO: disc music + effects started ' + JSON.stringify(st));
  }
  ok(!errs.length, 'no page errors ' + errs.join('|'));
} catch (e) { console.log('FAIL', e.stack || e); fails++; }
await finish(fails ? 1 : 0);
