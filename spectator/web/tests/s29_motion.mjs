// The site's motion (December 2026): the duel plate's run and score count from one progress value, in the order the battles were won; reduced motion shows the end state at once;
// page changes can be interrupted and Back returns to the scroll place; a battle going live slides the page instead of jumping; a settling number never changes its real text.   node tests/s29_motion.mjs
import { start, page } from './lib2.mjs';
const env = await start(); let fails = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) fails++; };
// every frame: the plate's progress, how many diamonds have landed, the score that is drawn and the score that is in the text
// a corner of the plate is never empty: its initials or portrait show until the figures are drawn, and the two cross-fade (x = one sampled frame)
const filled = (x) => x.face.length === 2 && x.face.every((f) => f + (x.mode === '3d' ? x.cv : 0) >= 0.85);
const swapped = async (p, what) => { await p.evaluate(() => document.querySelector('.duel').scrollIntoView({ block: 'center' }));   // (off screen the figures are not drawn, and the initials stay)
  await p.waitForFunction(() => document.querySelector('.duel').dataset.mode === '3d', null, { timeout: 30000 }).catch(() => {}); await p.waitForTimeout(600);
  const s = await p.evaluate(() => window.__s), bad = s.filter((x) => !filled(x)), last = s[s.length - 1];
  ok(!bad.length, what + ': no frame with an empty corner, ' + s.length + ' frames' + (bad.length ? ', first bad ' + JSON.stringify({ face: bad[0].face, cv: bad[0].cv, mode: bad[0].mode }) : ''));
  ok(last.mode === '3d' && last.cv === 1 && last.face.every((f) => f === 0), what + ': ends on the drawn figures alone ' + JSON.stringify({ face: last.face, cv: last.cv, mode: last.mode }));
  ok(new Set(s.map((x) => x.h)).size === 1, what + ': the plate keeps its height through the swap (' + [...new Set(s.map((x) => x.h))].join(', ') + ' px)'); return s; };
const sampler = () => { window.__s = []; const f = () => { const d = document.querySelector('.duel'); if (d) { const b = [...d.querySelectorAll('.dl-score b')], l = d.querySelector('.runline');
  window.__s.push({ p: +l.style.getPropertyValue('--p'), on: d.querySelectorAll('.rl-b.on').length, v: b.map((x) => x.dataset.v ?? null), text: b.map((x) => x.textContent), marks: l.marks, enter: d.classList.contains('enter'),
    face: [...d.querySelectorAll('.dl-face')].map((e) => { const c = getComputedStyle(e); return c.visibility === 'hidden' || !(e.textContent.trim() || e.querySelector('canvas') || [...e.querySelectorAll('img')].some((i) => i.complete && i.naturalWidth)) ? 0 : +c.opacity; }), cv: +(d.querySelector('.dl-stage canvas') ? getComputedStyle(d.querySelector('.dl-stage canvas')).opacity : 0), mode: d.dataset.mode || '', h: d.offsetHeight, made: !!d.querySelector('.dl-stage canvas') }); } requestAnimationFrame(f); }; requestAnimationFrame(f); };
try {
  // ---- the pure part: the score after n battles, counted back from the true score
  let p = await page(env); await p.goto(env.url); await p.waitForSelector('.duel');
  const calc = await p.evaluate(async () => { const { scoreAt } = await import('/src/ui/rivals.js'); const m = [0, 0, 1, 0, -1, 1].map((w, i) => [i / 6, w]);
    return [[0, 1, 2, 3, 4, 5, 6].map((n) => scoreAt([3, 2], m, n).join('-')), scoreAt([12, 9], m.slice(3), 0).join('-'), scoreAt([12, 9], m.slice(3), 3).join('-')]; });
  ok(calc[0].join(' ') === '0-0 1-0 2-0 2-1 3-1 3-1 3-2', 'score order: one win at a time, a draw changes nothing, ends on the true score: ' + calc[0].join(' '));
  ok(calc[1] === '11-8' && calc[2] === '12-9', 'a long series starts from the score before the shown battles: ' + calc[1] + ' to ' + calc[2]);
  await p.context().close();

  // ---- the plate, motion allowed
  // (the first pair gets eight battles, 5 to 3, so that there is an order to follow)
  const eight = async (pg) => pg.route('**/api/rivals?*', async (r) => { const j = await (await r.fetch()).json(), w = [0, 0, 1, 0, 0, 0, 1, 1]; Object.assign(j.rivals[0], { wins: [5, 3], total: 8, battles: w.map((winner, i) => ({ ...j.rivals[0].battles[0], id: null, winner, t: 1e12 + i * 6e7 })) }); r.fulfill({ json: j }); });
  p = await page(env); await eight(p); await p.addInitScript(sampler); await p.goto(env.url); await p.waitForSelector('.duel.enter');
  await p.waitForFunction(() => { const s = window.__s; return s.length > 3 && s[s.length - 1].p === 1 && s[s.length - 1].v.every((x) => x === null); }, null, { timeout: 15000 });
  let s = await p.evaluate(() => window.__s); const truth = await p.$eval('.dl-score', (e) => e.getAttribute('aria-label').match(/\d+/g)), marks = s[0].marks;
  ok(s.every((x) => x.text.join() === truth.join()), 'the score in the text (screen readers, copy) is the true score on every frame: ' + truth.join('-'));
  ok(s.every((x) => x.on === marks.filter((m) => m[0] <= x.p + 1e-6).length), 'a diamond has landed exactly when the line has reached it (one progress value), ' + s.length + ' frames');
  const drawn = s.filter((x) => x.v[0] !== null), wins = truth.map(Number), want = (n) => [0, 1].map((k) => String(wins[k] - marks.slice(n).filter((m) => m[1] === k).length));
  const seen = [...new Set(drawn.map((x) => x.v.join('-')))];
  ok(drawn.every((x) => x.v.join() === want(x.on).join()) && seen[0] === '0-0' && seen.length > 2 && seen.every((v) => '0-0 1-0 2-0 2-1 3-1 4-1 5-1 5-2 5-3'.split(' ').includes(v)), 'the drawn score follows the battles in order: ' + seen.join(' ') + ' then the text ' + truth.join('-'));
  ok(s.every((x, i) => !i || x.p >= s[i - 1].p), 'the progress only goes forward');
  const sw = await swapped(p, 'figures after the run'); const i1 = sw.findIndex((x) => x.p === 1), im = sw.findIndex((x) => x.made);
  ok(i1 >= 0 && im > i1, 'the figures are set up only after the frame with the last diamond has been shown (frame ' + i1 + ', set-up seen in frame ' + im + ')');
  const fit = +(await p.$eval('.dl-stage', (e) => e.dataset.fit)); ok(fit >= 0.7 && fit <= 1, 'the pair shares one size factor, and no figure is a speck (0.7 to 1): ' + fit); ok(sw.some((x) => x.face[0] > 0.05 && x.face[0] < 0.95), 'the initials and the figures cross-fade');
  // leaving in the middle of the count and coming back: no error, and the count ends on the truth again
  await p.evaluate(() => { location.hash = '#/players'; }); await p.waitForSelector('.prow'); await p.evaluate(() => { window.__s.length = 0; location.hash = '#/'; });
  await p.waitForSelector('.duel.enter'); await p.waitForTimeout(150); await p.evaluate(() => { location.hash = '#/history'; }); await p.waitForSelector('.hrow');
  await p.evaluate(() => { location.hash = '#/'; }); await p.waitForFunction(() => { const b = document.querySelectorAll('.duel .dl-score b'); return b.length && [...b].every((x) => x.dataset.v === undefined) && document.querySelector('.runline').style.getPropertyValue('--p') === '1'; });
  ok(!p.errs.length, 'left in the middle of the count and came back: no errors ' + p.errs.join(' | '));

  // ---- page changes: quick clicks, Back to the scroll place
  for (const h of ['#/history', '#/players', '#/', '#/history', '#/players']) await p.evaluate((h) => { location.hash = h; }, h);
  await p.waitForSelector('.prow'); await p.waitForTimeout(400);
  const st = await p.evaluate(() => ({ anims: document.getElementById('main').getAnimations().filter((a) => a.playState === 'running').length, op: getComputedStyle(document.getElementById('main')).opacity, title: document.querySelector('main h1').textContent, old: document.querySelectorAll('main .hrow, main .duel').length }));
  ok(st.anims === 0 && st.op === '1' && st.title === 'Players' && st.old === 0, 'five quick page changes end on the last page, fully shown, nothing left running: ' + JSON.stringify(st));
  await p.evaluate(() => { location.hash = '#/history'; }); await p.waitForSelector('.hrow'); await p.setViewportSize({ width: 1440, height: 500 });
  await p.evaluate(() => scrollTo(0, 420)); await p.waitForTimeout(300); await p.evaluate(() => document.querySelectorAll('.hrow')[6].click()); await p.waitForFunction(() => location.hash.startsWith('#/match'));
  const top = await p.evaluate(() => scrollY); await p.goBack(); await p.waitForSelector('.hrow'); await p.waitForTimeout(300);
  const back = await p.evaluate(() => scrollY); ok(back > 380 && back < 460, 'Back returns to the scroll place (' + back + ' px, was 420); the new page had opened at ' + top);
  await p.goForward(); await p.goBack(); await p.waitForSelector('.hrow'); ok(!p.errs.length, 'Back, Forward, Back: no errors ' + p.errs.join(' | '));
  await p.context().close();

  // ---- no WebGL: the initials stay for good
  p = await page(env); await p.addInitScript(() => { const g = HTMLCanvasElement.prototype.getContext; HTMLCanvasElement.prototype.getContext = function (t, ...a) { return /webgl/.test(t) ? null : g.call(this, t, ...a); }; });
  await p.addInitScript(sampler); await p.goto(env.url); await p.waitForSelector('.duel'); await p.waitForFunction(() => document.querySelector('.runline').style.getPropertyValue('--p') === '1', null, { timeout: 15000 }); await p.waitForTimeout(1200);
  s = await p.evaluate(() => window.__s); ok(s.length > 3 && s.every((x) => x.mode === '' && x.face.join() === '1,1'), 'no WebGL: the initials stay, fully shown, on every frame (' + s.length + ' frames)');
  await p.context().close();

  // ---- phone: the score has its own row above the figures' canvas, so nothing drawn there can reach a digit; the figures stay inside the canvas over the whole turn
  p = await page(env, { w: 390, h: 844 }); await p.goto(env.url); await p.waitForSelector('.duel'); await p.evaluate(() => document.querySelector('.duel').scrollIntoView({ block: 'center' }));
  await p.waitForFunction(() => document.querySelector('.duel').dataset.mode === '3d', null, { timeout: 30000 }).catch(() => {});
  const ph = await p.evaluate(() => { const R = (e) => e.getBoundingClientRect(), st = R(document.querySelector('.dl-stage')); return { vw: innerWidth, stage: st.top, digits: Math.max(...[...document.querySelectorAll('.dl-score b')].map((e) => R(e).bottom)), fig: window.__spectator.duel.reach().map((x) => x && [x.l, x.r, x.t, x.w].map(Math.round)), fit: document.querySelector('.dl-stage').dataset.fit }; });
  ok(ph.vw <= 760 && ph.digits <= ph.stage, 'phone: the score ends above the figures\' canvas (digits end at ' + Math.round(ph.digits) + ', canvas starts at ' + Math.round(ph.stage) + ')');
  ok(ph.fig.length === 2 && ph.fig.every((f) => f && f[0] >= 0 && f[1] <= f[3] && f[2] >= 0) && ph.fig[0][1] <= ph.fig[1][0], 'phone: both figures stay inside the canvas and apart over the whole turn [left, right, top, width] ' + JSON.stringify(ph.fig) + ', size factor ' + ph.fit);
  await p.context().close();

  // ---- a disc becomes known, then goes away: the page on screen stays until the rebuilt one has its data (no placeholder in between)
  p = await page(env); await p.goto(env.url); await p.waitForSelector('.duel'); await p.waitForFunction(() => !document.querySelector('main .sk'));
  const rebuilt = (sel) => p.evaluate(async (sel) => { const vis = (q) => [...document.querySelectorAll(q)].filter((e) => e.getClientRects().length).length, fr = []; let run = true; const f = () => { fr.push([vis('main .sk'), vis(sel)]); if (run) requestAnimationFrame(f); }; requestAnimationFrame(f);
    const known = !!localStorage.getItem('dissidia-disc'); if (known) localStorage.removeItem('dissidia-disc'); else localStorage.setItem('dissidia-disc', '1'); window.__spectator.isoState.emit();
    const m = document.getElementById('main'), had = 'swap' in m.dataset; const t0 = performance.now(); while ('swap' in m.dataset && performance.now() - t0 < 5000) await new Promise((r) => requestAnimationFrame(r)); await new Promise((r) => setTimeout(r, 200)); run = false;
    return { had, ms: Math.round(performance.now() - t0 - 200), frames: fr.length, sk: fr.filter((x) => x[0]).length, none: fr.filter((x) => !x[1]).length, left: document.querySelectorAll('main [data-old]').length, now: vis(sel), on: !!localStorage.getItem('dissidia-disc') }; }, sel);
  for (const [hash, sel, n] of [['#/', '.duel', 1], ['#/players', '.prow', 0], ['#/history', '.hrow', 0]]) { await p.evaluate((h) => { location.hash = h; }, hash); await p.waitForSelector('main ' + sel); await p.waitForFunction(() => !document.querySelector('main .sk'));
    for (const what of ['known', 'removed']) { const r = await rebuilt(sel); ok(r.had && r.ms < 3000 && !r.sk && !r.none && !r.left && r.now > 0 && (!n || r.now === n) && r.on === (what === 'known'), hash + ', disc ' + what + ': rebuilt behind the page on screen, no placeholder and never empty ' + JSON.stringify(r)); } }
  ok(!p.errs.length, 'disc known and removed on three pages: no errors ' + p.errs.join(' | ')); await p.context().close();

  // ---- reduced motion: the end state at once
  p = await page(env, { reduced: true }); await p.addInitScript(sampler); await p.goto(env.url); await p.waitForSelector('.duel'); await p.waitForTimeout(300);
  s = await p.evaluate(() => window.__s); const dia = await p.$$eval('.rl-b', (e) => e.map((x) => getComputedStyle(x, '::before').opacity));
  ok(s.length > 3 && s.every((x) => !x.enter && x.v.every((v) => v === null)) && dia.every((o) => +o >= 0.5), 'reduced motion: no count, every diamond and the true score from the first frame');
  await swapped(p, 'reduced motion, figures');
  ok((await p.evaluate(() => document.getAnimations().filter((a) => a.playState === 'running' && a.effect.getComputedTiming().duration > 1).length)) === 0, 'reduced motion: nothing is animating on the front page');
  // a number that settles: its text never changes (reduced motion: no moving figure at all)
  const id = await p.evaluate(async () => (await (await fetch('/api/players?sort=rank&limit=1')).json()).players[0].id);
  await p.goto(env.url + '#/player/' + encodeURIComponent(id)); await p.waitForSelector('.pl-stats dd'); ok(!(await p.$('[data-v]')), 'reduced motion: the rating does not count');
  await p.context().close();
  p = await page(env); await p.addInitScript(() => { window.__r = []; const f = () => { const e = document.querySelector('.pl-stats dd'); if (e) window.__r.push([e.textContent, e.dataset.v ?? null]); requestAnimationFrame(f); }; requestAnimationFrame(f); });
  await p.goto(env.url + '#/player/' + encodeURIComponent(id)); await p.waitForSelector('.pl-stats dd'); await p.waitForFunction(() => window.__r.length > 2 && !document.querySelector('[data-v]'), null, { timeout: 5000 });
  const rt = await p.evaluate(() => window.__r), moved = [...new Set(rt.map((x) => x[1]).filter(Boolean))];
  ok(moved.length > 1 && new Set(rt.map((x) => x[0])).size === 1 && !(await p.$('[data-v]')), 'the rating settles (' + moved[0] + ' ... ' + moved[moved.length - 1] + ') while its text stays ' + rt[0][0] + ', and the moving figure is gone at the end');
  await p.context().close();

  // ---- a battle goes live while the front page is open, then ends
  p = await page(env); let gate = false, lastLobby = null, client = null;
  await p.addInitScript(() => { window.__f = []; const f = () => { const e = document.querySelector('.fr-top'); if (e) window.__f.push({ y: e.getBoundingClientRect().top, n: e.getAnimations().length, d: e.getAnimations().map((a) => a.effect.getTiming().duration), cards: document.querySelectorAll('.grid .mcard').length }); requestAnimationFrame(f); }; requestAnimationFrame(f); });
  await p.route('**/api/live', (r) => (gate ? r.continue() : r.fulfill({ json: { matches: [] } })));
  await p.routeWebSocket(/\/ws\/lobby/, (ws) => { client = ws; const srv = ws.connectToServer(); srv.onMessage((d) => { const m = JSON.parse(d); if (m.type !== 'lobby') return ws.send(d); lastLobby = m; ws.send(JSON.stringify(gate ? m : { ...m, matches: [] })); }); });
  await p.goto(env.url); await p.waitForSelector('.duel'); await p.waitForFunction(() => /No battle/.test(document.querySelector('.fr-live').textContent));
  const y0 = await p.$eval('.fr-top', (e) => e.getBoundingClientRect().top); gate = true; client.send(JSON.stringify(lastLobby)); await p.waitForSelector('.grid .mcard.in');
  await p.waitForFunction(() => !document.querySelector('.fr-top').getAnimations().length); const y1 = await p.$eval('.fr-top', (e) => e.getBoundingClientRect().top);
  const fr = (await p.evaluate(() => window.__f)).filter((x) => x.cards), a1 = fr[0];
  ok(a1.n === 1 && a1.y - y0 < (y1 - y0) * 0.6 && y1 - y0 > 100, 'the new card has its entrance and the plate slides down: on the first frame with the card it is ' + Math.round(a1.y - y0) + ' px on its way to ' + Math.round(y1 - y0));
  const n0 = await p.evaluate(() => window.__f.length);
  gate = false; client.send(JSON.stringify({ ...lastLobby, matches: [] })); await p.waitForFunction(() => !document.querySelector('.grid .mcard') && !document.querySelector('.fr-top').getAnimations().length, null, { timeout: 5000 });
  const y2 = await p.$eval('.fr-top', (e) => e.getBoundingClientRect().top); ok(Math.abs(y2 - y0) < 2 && /No battle/.test(await p.$eval('.fr-live', (e) => e.textContent)), 'when the battle ends its card fades and the plate returns');
  const out = (await p.evaluate(() => window.__f)).slice(n0).filter((x) => !x.cards && x.d.includes(220)); ok(out.length > 0 && out.every((x) => x.d.filter((d) => d === 220).length === 1), 'after the cards have faded the page closes up in one 220 ms move, also when several end together (' + out.length + ' frames, moves per frame ' + [...new Set(out.map((x) => x.d.filter((d) => d === 220).length))].join() + ')');
  ok(!p.errs.length, 'no errors ' + p.errs.join(' | ')); await p.context().close();

  // ---- the disc banner goes away: the page slides up, it does not jump
  p = await page(env, { banner: true }); await p.goto(env.url + '#/players'); await p.waitForSelector('#iso-banner:not([hidden])'); await p.waitForSelector('.prow');
  const m0 = await p.$eval('#main', (e) => e.getBoundingClientRect().top); await p.click('#iso-banner-no');
  const m1 = await p.evaluate(() => ({ y: document.getElementById('main').getBoundingClientRect().top, n: document.getElementById('main').getAnimations().length })); await p.waitForFunction(() => !document.getElementById('main').getAnimations().length);
  const m2 = await p.$eval('#main', (e) => e.getBoundingClientRect().top);
  ok(m1.n === 1 && m0 - m1.y < 25 && m0 - m2 > 30, 'Not now: the page starts where it was (' + Math.round(m0 - m1.y) + ' px moved) and slides up ' + Math.round(m0 - m2) + ' px');
  await p.context().close();
} finally { await env.stop(); }
console.log(fails ? `${fails} FAILED` : 'ALL PASS'); process.exit(fails ? 1 : 0);
