// The spectator polish of December 2026: a player's own side and result in their battle list, the rating change, the lobby's loading error + Retry, the language of a caption.   node tests/s28_polish.mjs
import { start, page, shot } from './lib2.mjs';
import { langOf } from '../src/banter/lang.js';
import { charInitial, showRating } from '../src/protocol.js';
const env = await start(); let fails = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) fails++; };
try {
  ok(langOf('No es más que un sueño para ti') === 'es' && langOf('You will not be the one to stop me') === 'en' && langOf('Das ist nicht dein Kampf') === 'de' && langOf('光よ、われに力を') === 'ja', 'caption language: es, en, de, ja');
  ok(langOf('Zidane!') === '' && langOf('') === '', 'caption language: not sure gives no tag');
  ok(charInitial(1) === 'WL' && charInitial(6) === 'CD' && charInitial(13) === 'Cl' && charInitial(4) === 'Em', 'initials: Warrior of Light and Cloud of Darkness are their own');
  ok(showRating(-8.99) === '16.0' && showRating(-30) === '0.0', 'a rating is never shown below zero');
  // a player's page: their side first, the result from their side, the change of the rating
  let p = await page(env); const F = (pid, team, player) => ({ owner: pid, team, player, human: true, costume: 1 });
  const M = (id, winner, my_slot, d) => ({ id, mode: 0, stage: 1, started: Date.now() / 1000, duration: 60, fighters: [F(0, 0, 'Rival'), F(1, 1, 'OldName')], result: { winner, reason: 'ko' }, my_slot, rating_delta: d });
  await p.route('**/api/players/p1*', async (r) => { const all = await (await fetch(`http://127.0.0.1:${env.mockPort}/api/players`)).json(), one = await (await fetch(`http://127.0.0.1:${env.mockPort}/api/players/${encodeURIComponent(all.players[0].id)}`)).json();
    const base = one.recent[0], mk = (m) => ({ ...base, ...m, fighters: base.fighters.slice(0, 2).map((f, i) => ({ ...f, ...m.fighters[i] })) });
    r.fulfill({ json: { ...one, id: 'p1', name: 'Me', recent: [mk(M('a', 1, 1, 1.25)), mk(M('b', 0, 1, -0.75))], recent_total: 2 } }); });
  await p.goto(env.url + '#/player/p1'); await p.waitForSelector('.hrow.mine');
  const rows = await p.$$eval('.hrow.mine', (e) => e.map((x) => [x.querySelector('.h-res').textContent, x.querySelector('.side').textContent]));
  ok(/^Win\+1\.[23]$/.test(rows[0][0]) && /^Loss\u22120\.[78]$/.test(rows[1][0]), 'result and rating change from the player\'s side: ' + JSON.stringify(rows));
  ok(rows.every((r) => r[1].includes('under the name OldName')), 'their side comes first, with the name they used then');
  await p.context().close();
  // the lobby: a request that fails says so, Retry loads it
  p = await page(env); let down = true;
  await p.route(/\/api\/live(\?|$)/, (r) => r.fulfill({ json: { matches: [] } })); await p.routeWebSocket('**/ws/lobby*', (ws) => ws.send(JSON.stringify({ type: 'lobby', matches: [] }))); await p.route('**/api/matches?*', (r) => (down ? r.abort() : r.continue()));
  await p.goto(env.url);
  await p.waitForSelector('.idle-err button', { timeout: 15000 }); ok((await p.$eval('.idle-err', (e) => e.textContent)).includes('Could not load recent battles'), 'a failed request is named');
  ok(!!(await p.waitForSelector('.idle-player, .fr-none', { timeout: 8000 }).catch(() => null)), 'the players still show');
  await shot(p, 's28_lobby_error'); down = false; await p.click('.idle-err button'); ok(!!(await p.waitForSelector('.idle .hrow', { timeout: 8000 }).catch(() => null)), 'Retry loads the battles');
  await p.context().close();
} finally { await env.stop(); }
process.exit(fails ? 1 : 0);
