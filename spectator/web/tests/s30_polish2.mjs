// The polish pass of 24 December 2026: skip link, the way to upload, the disc dialog keeps the focus, and what a stored replay's end card adds
// (rating change, the pair's score, the next battle), each shown only when the data holds it.   node tests/s30_polish2.mjs
import { start, page, shot } from './lib2.mjs';
const env = await start(); let fails = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) fails++; };
const api = async (u) => (await fetch(`http://127.0.0.1:${env.mockPort}${u}`)).json();
const toEnd = async (p, id) => { await p.goto('about:blank'); await p.goto(env.url + '#/match/' + id); await p.waitForFunction(() => window.__spectator && window.__spectator.view && window.__spectator.view.session && window.__spectator.view.session.duration > 0, null, { timeout: 30000 });
  await p.evaluate(() => { const s = window.__spectator.view.session; s.seek(s.duration - 0.5); s.paused = false; }); await p.waitForSelector('#end-screen', { timeout: 60000 }); await p.waitForFunction(() => !document.querySelector('#end-after').hidden || window.__spectator.view.after == null, null, { timeout: 8000 }).catch(() => {}); };
const text = (p, s) => p.$eval(s, (e) => e.textContent).catch(() => null), href = (p, s) => p.$eval(s, (e) => e.getAttribute('href')).catch(() => null);
try {
  // skip link: stays on the page, focus lands in the content
  let p = await page(env); await p.route('**/api/me', (r) => r.fulfill({ status: 401, json: { error: 'no session' } })); await p.goto(env.url + '#/history'); await p.waitForSelector('.hrow'); await p.keyboard.press('Tab');
  ok(await p.evaluate(() => document.activeElement.classList.contains('skip')), 'the first Tab reaches "Skip to content"'); await p.keyboard.press('Enter');
  ok(await p.evaluate(() => location.hash === '#/history' && document.activeElement === document.querySelector('main') && !!document.querySelector('.hrow')), 'skip link: same page, focus in main');
  // upload: the link leads to sign-in with the reason, and a replay file can be opened from the same place
  ok(await href(p, '.ph-acts a') === '#/me?upload=1' && !!(await p.$('.ph-acts #open-file')), 'Battles: "Upload a replay" and "Open a replay file" in the page head');
  await p.click('.ph-acts a'); await p.waitForSelector('#me-why'); ok(/upload a Battle Replay/.test(await text(p, '#me-why')), 'signed out, the upload link says what signing in is for');
  await p.context().close();
  // the disc dialog keeps the focus
  p = await page(env); await p.goto(env.url); await p.waitForSelector('.tools #iso-btn'); await p.click('.tools #iso-btn'); await p.waitForSelector('#iso-help'); let inside = true;
  for (let i = 0; i < 8; i++) { await p.keyboard.press(i === 5 ? 'Shift+Tab' : 'Tab'); inside = inside && await p.evaluate(() => !!document.activeElement.closest('.modal-back, [role=dialog]')); }
  ok(inside, 'disc dialog: Tab and Shift+Tab stay inside'); await p.context().close();
  // end of a stored replay. The mock gives no rating change: nothing about the rating is written
  const pair = (await api('/api/rivals?limit=50')).rivals.find((r) => r.battles.length >= 2 && r.players.every((x) => x.rank)), [b0, b1] = pair.battles.slice(-2), [A, B] = pair.players;
  p = await page(env); await toEnd(p, b1.id);
  ok(!(await p.$('#end-rating')), 'no rating change in the data: none on the end card');
  ok(/level at|leads/.test(await text(p, '#end-rivalry') || '') && !(await p.$('#end-next')) && await href(p, '#end-prev') === '#/match/' + b0.id, 'latest battle of a pair: the score now, and their earlier battle: ' + await text(p, '#end-rivalry'));
  // the end mark belongs to no side: it sits on the row the last K.O. is not on, and both can be clicked
  const mk = await p.evaluate(() => { const at = (e) => { const r = e.getBoundingClientRect(); return document.elementFromPoint(r.left + r.width / 2, r.top + r.height / 2) === e; }, end = document.querySelector('.seek .mk.end'), kos = [...document.querySelectorAll('.seek .mk.ko')], ko = kos[kos.length - 1];
    return end && ko ? { rows: end.classList.contains('mk-low') !== ko.classList.contains('mk-low'), hit: at(end) && at(ko) } : null; });
  ok(mk && mk.rows && mk.hit, 'timeline: the end mark and the last K.O. are on different rows and both take a click ' + JSON.stringify(mk));
  await shot(p, 's30_end_latest'); await p.context().close();
  // with a rating change in each player's own list, in the seat they had; and a later battle of the pair (added here)
  p = await page(env);
  for (const [pl, d] of [[A, 1.25], [B, -0.75]]) await p.route(`**/api/players/${pl.id}*`, async (r) => { const one = await api('/api/players/' + pl.id);
    r.fulfill({ json: { ...one, recent: one.recent.map((m) => (m.id === b1.id ? { ...m, my_slot: m.players.find((x) => x.name === pl.name).pid, rating_delta: d } : m)) } }); });
  await p.route('**/api/rivals*', async (r) => { const all = await api('/api/rivals?limit=50');
    r.fulfill({ json: { ...all, rivals: all.rivals.map((x) => (x.battles.some((q) => q.id === b1.id) ? { ...x, total: x.total + 1, wins: [x.wins[0] + 1, x.wins[1]], battles: [...x.battles, { t: b1.t + 600, winner: 0, id: 'later' }] } : x)) } }); });
  await toEnd(p, b1.id); await p.waitForSelector('#end-rating', { timeout: 8000 }).catch(() => {});
  const rt = await text(p, '#end-rating') || ''; ok(/\+1\.[23]/.test(rt) && /\u22120\.[78]/.test(rt) && rt.includes(A.name) && rt.includes(B.name), 'rating change of both players: ' + rt);
  ok(/after this battle$/.test(await text(p, '#end-rivalry') || '') && await href(p, '#end-next') === '#/match/later' && !(await p.$('#end-prev')), 'not the latest: the score after it, and "Next battle" leads to their next one: ' + await text(p, '#end-rivalry'));
  ok(!p.errs.length, 'no errors ' + p.errs.join(' | ')); await shot(p, 's30_end_next'); await p.context().close();
  // a battle outside any pair (free for all or against the computer): the card adds nothing
  const inPair = new Set((await api('/api/rivals?limit=500')).rivals.flatMap((r) => r.battles.map((b) => b.id))), lone = (await api('/api/matches?limit=100')).matches.find((m) => !inPair.has(m.id));
  if (lone) { p = await page(env); await toEnd(p, lone.id); ok(await p.$eval('#end-after', (e) => e.hidden || !e.children.length) && !(await p.$('#end-next, #end-prev')), 'a battle outside any pair: nothing added'); await p.context().close(); }
} finally { await env.stop(); }
console.log(fails ? `${fails} FAILED` : 'all passed'); process.exit(fails ? 1 : 0);
