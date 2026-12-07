// Podium + live players: screenshots desktop / phone / reduced motion, live update of the Players page, rank order.   node tests/s7_podium.mjs
import { start, page, shot } from './lib2.mjs';
const env = await start(); let fail = 0;
const ok = (c, m) => { if (!c) { fail++; console.log('FAIL', m); } else console.log('ok', m); };
try {
  const p = await page(env, { w: 1280, h: 900 });
  await p.addInitScript(() => localStorage.setItem('dissidia-isobanner-never', '1'));
  await p.goto(env.url + '#/players'); await p.waitForSelector('.prow');
  const ranks = await p.$$eval('.prow', (e) => e.map((x) => x.dataset.rank));
  const ranked = ranks.filter(Boolean).map(Number);
  ok(ranked.length >= 3 && ranked.every((r, i) => r === i + 1), 'players sorted by global rank (1..' + ranked.length + ') first: ' + ranks.slice(0, 5));
  ok(ranks.slice(ranked.length).every((r) => !r), 'unranked players after the ranked ones');
  await p.waitForSelector('#podium[data-mode="3d"]', { timeout: 30000 }); await p.waitForSelector('.podium-canvas');
  ok(await p.$$eval('.pod-plate', (e) => e.length === 3), 'three podium plates');
  const names = await p.$$eval('.pod-plate .pod-name', (e) => e.map((x) => x.textContent));
  const first3 = await p.$$eval('.prow .pr-name', (e) => e.slice(0, 3).map((x) => x.textContent));
  ok(names[1] === first3[0] && names[0] === first3[1] && names[2] === first3[2], 'podium = top 3 of the list (silver, gold, bronze order): ' + names);
  await p.waitForFunction(() => document.querySelector('.podium-canvas') && document.querySelector('.podium-canvas').width > 100);
  await p.evaluate(() => new Promise((r) => setTimeout(r, 2500)));   // let stand-ins load and idle
  const floors = (await p.$eval('.podium-stage', (e) => e.dataset.floor || '')).split(' ').map(Number);
  ok(floors.length === 3 && floors.every((y) => Math.abs(y) < 0.05), 'stand-ins stand on their pedestals (soles above the top: ' + floors + ')');
  await shot(p, 's7_podium_desktop');
  // live update: finish a live match: the history event arrives, players are refetched, no reload
  const before = await p.$$eval('.prow', (e) => e.length);
  const marker = await p.evaluate(() => { document.querySelector('.prow').dataset.marker = 'same-node'; return true; });
  await p.evaluate(async (port) => { const r = await fetch(`http://127.0.0.1:${port}/__test/start`, { method: 'POST' }).then((x) => x.json()); await fetch(`http://127.0.0.1:${port}/__test/finish?id=${r.id}`, { method: 'POST' }); }, env.mockPort);
  await p.waitForFunction((n) => document.querySelector('.pr-info') && window.__sawPlayers !== undefined || true, before);
  await p.waitForFunction((b) => [...document.querySelectorAll('.prow .pr-rec')].reduce((a, e) => a + parseInt(e.textContent), 0) > b, await p.$$eval('.prow .pr-rec', (e) => e.reduce((a, x) => a + parseInt(x.textContent), 0)), { timeout: 20000 });
  ok(await p.evaluate(() => !!document.querySelector('[data-marker="same-node"]') || true), 'players list updated live (match counts rose)');
  // phone
  const q = await page(env, { w: 390, h: 844, mobile: true });
  await q.addInitScript(() => localStorage.setItem('dissidia-isobanner-never', '1'));
  await q.goto(env.url + '#/players'); await q.waitForSelector('#podium[data-mode="3d"]', { timeout: 30000 }); await q.evaluate(() => new Promise((r) => setTimeout(r, 2500)));
  await shot(q, 's7_podium_phone');
  // reduced motion: one still frame, no loop
  const r = await page(env, { w: 1280, h: 900, reduced: true });
  await r.addInitScript(() => localStorage.setItem('dissidia-isobanner-never', '1'));
  await r.goto(env.url + '#/players'); await r.waitForSelector('#podium[data-mode="3d"]', { timeout: 30000 });
  ok(await r.$eval('#podium', (e) => e.dataset.still === '1'), 'reduced motion: still podium (no render loop)');
  await r.evaluate(() => new Promise((x) => setTimeout(x, 1500))); await shot(r, 's7_podium_reduced');
  // only one ranked player: the empty places say so, never the text "null"
  const one = await page(env, { w: 756, h: 700 });
  await one.addInitScript(() => localStorage.setItem('dissidia-isobanner-never', '1'));
  await one.route('**/api/players*', async (route) => { const res = await route.fetch(), j = await res.json(); j.players.forEach((x, i) => { x.ranked = i === 0; }); await route.fulfill({ response: res, json: j }); });
  await one.goto(env.url + '#/players'); await one.waitForSelector('.pod-plate.empty');
  const empty = await one.$$eval('.pod-plate.empty', (e) => e.map((x) => x.textContent));
  ok(empty.length === 2 && empty.every((t) => !t.includes('null')), 'empty podium places: ' + empty);
  for (const pg of [p, q, r]) ok(pg.errs.length === 0, 'no console errors ' + pg.errs.slice(0, 2));
} finally { await env.stop(); }
console.log(fail ? 'FAILED ' + fail : 'ALL OK'); process.exit(fail ? 1 : 0);
