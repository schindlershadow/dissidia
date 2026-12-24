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

  // 0. HP move banner: one plate at a time, none without a name, reduced motion respected
  { const q = await page(env, { reduced: true }); await q.goto(env.url + '#/match/' + tag.id); await ready(q);
    await q.evaluate(() => { const v = window.__spectator.view; v.session.paused = true; v.fx.trigger({ k: 'hpMove', src: 0, name: 'Gungnir' }); v.fx.trigger({ k: 'hpMove', src: 1, name: 'Cross Slash' }); v.fx.trigger({ k: 'hpMove', src: 1, name: '' }); });
    ok((await q.$$('.fx-move')).length === 1 && (await q.textContent('.fx-move')) === 'Cross Slash', 'HP move banner: one at a time, the newest name, empty name shows nothing');
    ok((await q.$eval('.fx-move', (e) => getComputedStyle(e).animationName)) === 'moveCalm', 'HP move banner: reduced motion = fade only');
    await shot(q, 'hp_move_banner'); await q.context().close(); }
  // 0b. Screen Wake Lock: requested while a replay plays, released on pause, re-acquired on resume, released when leaving the page
  { const q = await page(env);
    await q.addInitScript(() => { window.__wl = { req: 0, rel: 0 }; Object.defineProperty(navigator, 'wakeLock', { value: { request: async () => { window.__wl.req++; const l = new EventTarget(); l.release = async () => { window.__wl.rel++; l.dispatchEvent(new Event('release')); }; return l; } } }); });
    await q.goto(env.url + '#/match/' + tag.id); await ready(q);
    await q.evaluate(() => { const v = window.__spectator.view; v.session.paused = false; v.syncPlay(); });
    await q.waitForFunction(() => window.__wl.req >= 1, null, { timeout: 15000 }); ok(true, 'wake lock requested when playback starts');
    await q.evaluate(() => { const v = window.__spectator.view; v.session.paused = true; v.syncPlay(); });
    await q.waitForFunction(() => window.__wl.rel >= 1, null, { timeout: 15000 }); ok(true, 'wake lock released on pause');
    await q.evaluate(() => { const v = window.__spectator.view; v.session.paused = false; v.syncPlay(); });
    await q.waitForFunction(() => window.__wl.req >= 2, null, { timeout: 15000 }); ok(true, 'wake lock re-acquired on resume');
    await q.evaluate(() => { location.hash = '#/history'; });
    await q.waitForFunction(() => window.__wl.rel >= 2, null, { timeout: 15000 }); ok(true, 'wake lock released when leaving the page');
    await q.context().close(); }
  // 0c. attack trails: a hit from an attacker draws a slash (melee) or a bolt streak (ranged) toward the target
  { const q = await page(env); await q.goto(env.url + '#/match/' + tag.id); await ready(q);
    await q.evaluate(() => { const v = window.__spectator.view; v.session.paused = true; v.fx.trigger({ k: 'hit', kind: 'brv', src: 0, dst: 1, amount: 100 }); });
    ok((await q.$$('.fx-trail path')).length === 1, 'attack trail drawn from the attacker toward the target');
    await q.context().close(); }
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
  const dl = p.waitForEvent('download'); await p.click('text="Save"'); const d = await dl;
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
  await p.click('button[aria-label=Settings]'); await p.click('.gear-tools #iso-btn'); await p.waitForSelector('#iso-help');
  ok((await p.$eval('#iso-help', (e) => e.textContent)).includes('Nothing is uploaded'), 'ISO popup explains privacy (phone)');
  ok(!!(await p.$('#iso-choose')) && !!(await p.$('#iso-notnow')), 'ISO popup has Choose file + Not now');
  await shot(p, '12_iso_popup_phone');
  await p.click('#iso-notnow'); ok(!(await p.$('#iso-help')), 'Not now closes the popup');
  if (!(await p.isVisible('.gear-tools #iso-btn'))) await p.click('button[aria-label=Settings]');
  await p.click('.gear-tools #iso-btn'); await p.waitForSelector('#iso-help'); ok(true, 'popup shows again on phones'); await p.context().close();
  p = await page(env); await p.goto(env.url); await p.waitForSelector('.mcard');
  await p.click('.tools #iso-btn'); await p.waitForSelector('#iso-help'); await shot(p, '12_iso_popup_desktop');
  await p.click('#iso-notnow');
  p.once('dialog', (d) => d.dismiss()); await p.click('.tools #iso-btn').catch(() => {}); ok(!(await p.$('#iso-help')), 'desktop: popup only on the first click');
  await p.context().close();
  // 6. a new match while on the History page: chime (WebAudio oscillators) + toast; matches live at load never alert; sound toggle remembered
  p = await page(env);
  await p.addInitScript(() => { window.__osc = 0; const o = AudioContext.prototype.createOscillator; AudioContext.prototype.createOscillator = function () { window.__osc++; return o.apply(this, arguments); }; });
  await p.goto(env.url + '#/history'); await p.waitForSelector('#bell', { state: 'attached' });
  await p.waitForFunction(() => window.__spectator.alerts && true); await wait(p, 1800);
  ok((await p.evaluate(() => window.__spectator.alerts.toasts)) === 0, 'no alert for matches already live at load');
  await p.mouse.click(700, 500);                       // the first gesture unlocks audio
  const started = await p.evaluate(async (u) => (await fetch(u + '/__test/start', { method: 'POST' })).json(), 'http://127.0.0.1:' + env.mockPort);
  await p.waitForSelector('.toast', { timeout: 8000 }); await wait(p, 300);
  ok((await p.$eval('.toast', (e) => e.textContent)).includes('New live match'), 'toast shown for a new match on the History page');
  ok((await p.evaluate(() => window.__osc)) >= 3 && (await p.evaluate(() => window.__spectator.alerts.chimes)) === 1, 'chime played (3 oscillators started)');
  ok((await p.$eval('.toast a', (a) => a.getAttribute('href'))) === '#/live/' + started.id, 'toast links to the new match');
  await shot(p, '13_new_match_toast');
  const ch0 = await p.evaluate(() => window.__spectator.alerts.chimes), ts0 = await p.evaluate(() => window.__spectator.alerts.toasts);
  if (!(await p.isVisible('#bell'))) await p.click('button[aria-label=Settings]'); await p.click('#bell'); ok((await p.evaluate(() => localStorage.getItem('dissidia-spectator-sound'))) === '0', 'bell toggles sound off and remembers it');
  await p.evaluate(async (u) => fetch(u + '/__test/start', { method: 'POST' }), 'http://127.0.0.1:' + env.mockPort); await p.waitForFunction((t) => window.__spectator.alerts.toasts > t, ts0, { timeout: 8000 }).catch(() => {});
  const cm = await p.evaluate(() => window.__spectator.alerts.chimes); ok(cm === ch0, 'no chime while muted (' + cm + ')'); ok((await p.evaluate(() => window.__spectator.alerts.toasts)) > ts0, 'toast still shown while muted');
  await p.context().close();
  // 7. end of match, refresh after the end, history empty / error states
  const MOCK = 'http://127.0.0.1:' + env.mockPort;
  const post = async (path) => (await fetch(MOCK + path, { method: 'POST' })).json();
  const playMatch = async (qs) => {
    const { id } = await post('/__test/start'); p = await page(env);
    await p.goto(env.url + '#/live/' + id); await p.waitForSelector('.stage[data-viewer]', { timeout: 60000 });
    await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.frames.length > 20, null, { timeout: 30000 });
    await post('/__test/finish?id=' + id + qs); return id;
  };
  const id1 = await playMatch('&store=1&result=1');
  await p.waitForSelector('#end-screen', { timeout: 60000 });
  ok(/VICTORY|DRAW/.test(await p.$eval('#end-screen', (e) => e.textContent)), 'end screen shows the winner banner');
  ok((await p.$$('#end-screen table tbody tr')).length >= 2, 'end screen has the per-fighter tally');
  const head = await p.$eval('#end-screen thead', (e) => e.textContent);
  ok(head.includes('BRV dealt') && head.includes('Time alive') && head.includes('Place'), 'tally columns');
  await p.waitForFunction(() => { const b = document.querySelector('#end-replay'); return b && b.tagName === 'A'; }, null, { timeout: 60000 });
  ok((await p.$eval('#end-replay', (a) => a.getAttribute('href'))) === '#/match/' + id1, 'Watch replay opens the stored match once it is saved');
  ok(!!(await p.$('#end-back')), 'Back to live battles button'); await shot(p, '15_end_screen_live');
  await p.reload(); await p.waitForSelector('#end-replay', { timeout: 15000 });
  ok((await p.$eval('h1', (e) => e.textContent)).includes('finished') && (await p.$eval('#end-replay', (a) => a.getAttribute('href'))) === '#/match/' + id1, 'refreshing a finished (stored) match shows "This match has finished" + Watch replay');
  await shot(p, '16_finished_page'); await p.context().close();
  await playMatch('&store=0&result=0');
  await p.waitForSelector('#end-screen', { timeout: 60000 });
  ok((await p.$eval('#end-screen', (e) => e.textContent)).includes('result was not received'), 'no RESULT: "the result was not received"');
  await shot(p, '17_end_no_result');
  await wait(p, 2500); await p.reload(); await p.waitForSelector('#ended-unsaved', { timeout: 15000 });
  ok((await p.$eval('#ended-unsaved', (e) => e.textContent)).includes("wasn't saved"), 'refreshing an unsaved match says it ended and was not saved'); await shot(p, '18_ended_unsaved'); await p.context().close();
  p = await page(env); await p.goto(env.url + '#/live/NOPE'); await p.waitForSelector('#not-found', { timeout: 20000 }); ok(true, 'unknown match id: Match not found (no endless spinner)');
  await p.context().close();
  p = await page(env); await p.route('**/api/live/**', (r) => r.abort()); await p.goto(env.url + '#/live/NOPE2'); await p.waitForSelector('#conn-error', { timeout: 25000 });
  ok(!!(await p.$('#retry')), 'connection failure: error state with Retry'); await shot(p, '19_conn_error'); await p.context().close();
  await post('/__test/history?mode=empty'); p = await page(env); await p.goto(env.url + '#/history'); await p.waitForSelector('#history-empty', { timeout: 15000 });
  ok((await p.$eval('#history-empty', (e) => e.textContent)).includes('No finished battles yet'), 'history {"total":0,"matches":[]} renders the empty state'); await shot(p, '20_history_empty');
  await post('/__test/history?mode=error'); await p.reload(); await p.waitForSelector('#history-error', { timeout: 15000 }); ok(true, 'history API failure: visible error state'); await shot(p, '21_history_error');
  await post('/__test/history?mode=normal'); await p.click('#retry'); await p.waitForSelector('.rows .mrow, .rows a', { timeout: 15000 });
  ok(!(await p.$('#history-error')), 'Retry loads the history again'); await p.context().close();
  console.log(fails ? `${fails} FAILED` : 'ALL PASSED');
} finally { await env.stop(); }
process.exit(fails ? 1 : 0);
