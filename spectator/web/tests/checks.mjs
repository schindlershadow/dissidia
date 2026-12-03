// Functional checks (assertions). Run: node tests/checks.mjs
import { start, page, shot } from './lib2.mjs';
import fs from 'node:fs';
import path from 'node:path';
import os from 'node:os';
let fails = 0;
const ok = (c, msg) => { console.log((c ? 'PASS ' : 'FAIL ') + msg); if (!c) fails++; };
const wait = (p, ms) => p.evaluate((m) => new Promise((r) => setTimeout(r, m)), ms);
const env = await start();
const api = async (q) => (await fetch(`http://127.0.0.1:${env.mockPort}${q}`)).json();
const ready = (p) => p.waitForFunction(() => window.__spectator.view && window.__spectator.view.viewer, null, { timeout: 90000 });
try {
  const party = (await api('/api/matches?mode=party&limit=1')).matches[0];
  const ffa = (await api('/api/matches?mode=ffa&limit=12')).matches.find((m) => new Set(m.fighters.map((f) => f.team)).size === 3);
  const tag = (await api('/api/matches?mode=tag2&limit=1')).matches[0];

  // 1. replay detail: seek, speed, markers, keyboard, save, reopen from the saved file (offline path)
  let p = await page(env); await p.goto(env.url + '#/match/' + tag.id); await ready(p);
  const dur = await p.evaluate(() => window.__spectator.view.session.duration);
  ok(dur > 20, `replay loaded, ${dur.toFixed(1)} s`);
  ok((await p.$$('.seek .mk')).length > 5, 'seek bar has event markers');
  await p.click('.seek .mk.ko');
  const t1 = await p.evaluate(() => window.__spectator.view.session.clock); ok(t1 > 1, 'marker click seeks (' + t1.toFixed(1) + ' s)');
  await p.focus('.seek'); await p.keyboard.press('ArrowLeft');
  const t2 = await p.evaluate(() => window.__spectator.view.session.clock); ok(t2 < t1, 'keyboard seek on the slider');
  await p.selectOption('.rbar select', '2'); ok((await p.evaluate(() => window.__spectator.view.session.speed)) === 2, 'speed 2x');
  await p.evaluate(() => { document.activeElement.blur(); }); await p.keyboard.press('Space');
  ok(await p.evaluate(() => window.__spectator.view.session.paused), 'space toggles play/pause');
  await p.keyboard.press('c'); ok((await p.evaluate(() => window.__spectator.view.cam)) === 'free', "'c' cycles the camera to free");
  await p.keyboard.press('2'); ok((await p.evaluate(() => window.__spectator.view.cam)) === 'fighter', 'digit key selects the per-fighter camera');
  const dl = p.waitForEvent('download'); await p.click('text=Save'); const d = await dl;
  const tmp = path.join(os.tmpdir(), 'dsp-replay-test.json'); await d.saveAs(tmp);
  ok(fs.statSync(tmp).size > 20000, 'replay saved (' + fs.statSync(tmp).size + ' bytes)');
  await p.context().close();
  p = await page(env); await p.goto(env.url); await p.waitForSelector('.mcard');
  await p.setInputFiles('#replay-file', tmp);
  await p.waitForFunction(() => location.hash === '#/file' && window.__spectator.view && window.__spectator.view.session.frames.length > 100, null, { timeout: 90000 });
  ok(true, 'a saved replay file opens from disk (offline path)');
  await p.context().close();

  // 2. party of 10 and a 3-team FFA, 3D
  for (const [m, name] of [[party, '10_party10_3d'], [ffa, '10_ffa_3teams_3d']]) {
    p = await page(env); await p.addInitScript(() => localStorage.setItem('dissidia-spectator-settings', JSON.stringify({ fx: 'off' })));
    await p.goto(env.url + '#/match/' + m.id); await ready(p);
    await p.evaluate(() => { const v = window.__spectator.view; v.session.paused = true; v.session.seek(30); }); await wait(p, 900);
    await shot(p, name); ok(p.errs.length === 0, name + ' no console errors ' + p.errs.join('|')); await p.context().close();
  }

  // 3. reduced motion => calm effects
  p = await page(env, { reduced: true }); await p.goto(env.url + '#/match/' + tag.id); await ready(p);
  ok((await p.evaluate(() => window.__spectator.view.fx.level)) === 'calm', 'prefers-reduced-motion => calm effects');
  await p.evaluate(() => { const v = window.__spectator.view; v.session.paused = true; v.session.seek(5); v.fx.trigger({ k: 'brvBreak', dst: 1, src: 0 }); v.fx.trigger({ k: 'ko', dst: 1, src: 0 }); });
  ok((await p.evaluate(() => window.__spectator.view.fx.parts.length)) === 0, 'no particles when calm');
  ok((await p.evaluate(() => window.__spectator.view.session.scaleTarget)) === 1, 'no slow-mo when calm');
  await wait(p, 400); await shot(p, '11_reduced_motion_break_ko'); await p.context().close();

  // 4. lobby updates live
  p = await page(env); await p.goto(env.url); await p.waitForSelector('.mcard');
  const c1 = await p.$eval('.mcard .mc-clock', (e) => e.textContent); await wait(p, 2200);
  const c2 = await p.$eval('.mcard .mc-clock', (e) => e.textContent); ok(c1 !== c2, `lobby cards update live (${c1} -> ${c2})`);
  ok((await p.$$('.mcard')).length >= 5, 'lobby shows the live matches');
  await p.context().close();
  // 5. Game ISO popup: phone size (always explains), "Not now" closes, desktop shows it once only
  p = await page(env, { w: 390, h: 760, mobile: true }); await p.goto(env.url); await p.waitForSelector('.mcard');
  await p.click('.tools .btn:first-child'); await p.waitForSelector('#iso-help');
  ok((await p.$eval('#iso-help', (e) => e.textContent)).includes('Nothing is uploaded'), 'ISO popup explains privacy (phone)');
  ok(!!(await p.$('#iso-choose')) && !!(await p.$('#iso-notnow')), 'ISO popup has Choose file + Not now');
  await shot(p, '12_iso_popup_phone');
  await p.click('#iso-notnow'); ok(!(await p.$('#iso-help')), 'Not now closes the popup');
  await p.click('.tools .btn:first-child'); await p.waitForSelector('#iso-help'); ok(true, 'popup shows again on phones'); await p.context().close();
  p = await page(env); await p.goto(env.url); await p.waitForSelector('.mcard');
  await p.click('.tools .btn:first-child'); await p.waitForSelector('#iso-help'); await shot(p, '12_iso_popup_desktop');
  await p.click('#iso-notnow');
  p.once('dialog', (d) => d.dismiss()); await p.click('.tools .btn:first-child').catch(() => {}); ok(!(await p.$('#iso-help')), 'desktop: popup only on the first click');
  await p.context().close();
  console.log(fails ? `${fails} FAILED` : 'ALL PASSED');
} finally { await env.stop(); }
process.exit(fails ? 1 : 0);
