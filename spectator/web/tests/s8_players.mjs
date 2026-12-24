// Players page: demo mode (client-side mock data, no server traffic), the "Simulate rank change" re-order animation (FLIP slide, gold rise trail, counting rank, podium swap),
// reduced motion, and screenshots (desktop + phone, stand-ins; with ISO=/path.iso also the real models).   node tests/s8_players.mjs     ISO=... node tests/s8_players.mjs
import { start, page, shot } from './lib2.mjs';
const ISO = process.env.ISO;
const env = await start(); let fail = 0;
const ok = (c, m) => { if (!c) { fail++; console.log('FAIL', m); } else console.log('ok', m); };
const loadIso = async (p) => { await p.evaluate(() => { document.body.insertAdjacentHTML('beforeend', '<input type="file" id="__iso" style="position:fixed;left:0;bottom:0;width:1px;height:1px;opacity:0">'); }); await p.setInputFiles('#__iso', ISO); await p.evaluate(async () => { await window.__spectator.useIsoFile(document.getElementById('__iso').files[0]); }); };
const ranks = (p) => p.$$eval('.prow', (e) => e.map((x) => x.querySelector('.pr-name').textContent));
try {
  // ---- no ISO
  const p = await page(env, { w: 1280, h: 900 }); const reqs = [];
  p.on('request', (r) => { if (r.url().includes('/api/')) reqs.push(r.method() + ' ' + new URL(r.url()).pathname); });
  await p.goto(env.url + '#/players?demo=1'); await p.waitForSelector('.prow');
  ok(await p.$$eval('.prow', (e) => e.length) === 25, 'demo: 25 players');
  ok((await p.$$eval('.prow', (e) => e.map((x) => +x.dataset.rank))).every((r, i) => r === i + 1), 'demo: ranks 1..25 in order');
  ok(await p.isVisible('#demo-bar') && await p.isVisible('#sim-rank'), 'demo bar + Simulate button visible');
  ok(await p.$$eval('.prow .pr-plays', (e) => e.every((x) => /Plays .+ · Costume \d/.test(x.textContent))), 'rows show most-played character and costume');
  await p.waitForSelector('#podium[data-mode="3d"]', { timeout: 30000 }); await p.waitForSelector('#podium[data-models="standin"]', { timeout: 60000 });
  ok(!reqs.some((r) => r.includes('/api/players')) && reqs.every((r) => r.startsWith('GET')), 'demo: no /api/players request, only GETs (' + reqs.join(',') + ')');
  await p.evaluate(() => new Promise((r) => setTimeout(r, 2500))); await shot(p, 's8_players_demo_desktop');
  const before = await ranks(p), podBefore = await p.$$eval('.pod-plate .pod-name', (e) => e.map((x) => x.textContent));
  await p.evaluate(() => window.scrollTo(0, document.querySelector('.filters').getBoundingClientRect().top + scrollY - 20));
  await p.click('#sim-rank');
  const mid = await p.evaluate(() => new Promise((res) => setTimeout(() => res({ anims: [...document.querySelectorAll('.prow')].filter((e) => e.getAnimations().length).length, trails: document.querySelectorAll('.pr-trail').length, up: document.querySelectorAll('.pr-up').length, swap: document.querySelectorAll('.pod-plate.swap').length, rose: [...document.querySelectorAll('.prow.rose .pr-rank')].map((e) => e.textContent) }), 250)));
  ok(mid.anims >= 4, `rows FLIP-animate to their new positions (${mid.anims} animating)`);
  ok(mid.trails >= 2 && mid.up >= 2, `climbers get the gold rise trail + chip (${mid.trails})`);
  ok(mid.swap >= 1, `podium plates swap with an animation (${mid.swap})`);
  const rankMid = await p.$$eval('.prow.rose .pr-rank', (e) => e.map((x) => x.textContent)); await shot(p, 's8_players_demo_rising');
  await p.waitForFunction(() => !document.querySelector('.pr-trail') && [...document.querySelectorAll('.prow')].every((e) => !e.getAnimations().length), null, { timeout: 8000 });
  const after = await ranks(p), podAfter = await p.$$eval('.pod-plate .pod-name', (e) => e.map((x) => x.textContent));
  ok(JSON.stringify(after) !== JSON.stringify(before) && (await p.$$eval('.prow', (e) => e.map((x) => +x.dataset.rank))).every((r, i) => r === i + 1), 'new order is a valid ranking and differs: ' + after.slice(0, 3));
  ok(JSON.stringify(podAfter) !== JSON.stringify(podBefore), `podium changed ${podBefore} -> ${podAfter}`);
  ok(await p.$$eval('.prow .pr-rank', (e) => e.every((x, i) => x.textContent === '#' + (i + 1))), 'rank numbers settled on the final ranks (counting finished)');
  ok(rankMid.length >= 2, 'rank numbers were counting during the animation: ' + rankMid);
  await p.click('#sim-reset'); await p.waitForFunction((b) => document.querySelector('.prow .pr-name').textContent === b[0], before);
  ok(p.errs.length === 0, 'no page errors ' + p.errs.join('|')); await p.context().close();
  // ---- reduced motion: same result, nothing animates
  const r = await page(env, { w: 1280, h: 900, reduced: true });
  await r.goto(env.url + '#/players?demo=1'); await r.waitForSelector('.prow'); const b2 = await ranks(r); await r.click('#sim-rank');
  await r.waitForFunction((b) => document.querySelector('.prow .pr-name').textContent !== b[0] || [...document.querySelectorAll('.prow .pr-name')].some((e, i) => e.textContent !== b[i]), b2);
  const rm = await r.evaluate(() => ({ trails: document.querySelectorAll('.pr-trail').length, anims: [...document.querySelectorAll('.prow')].filter((e) => e.getAnimations().length).length, swap: document.querySelectorAll('.pod-plate.swap').length }));
  ok(rm.trails === 0 && rm.anims === 0 && rm.swap === 0, 'reduced motion: order updates with no slide / trail / swap animation'); await r.context().close();
  // ---- phone
  const q = await page(env, { w: 390, h: 844, mobile: true });
  await q.goto(env.url + '#/players?demo=1'); await q.waitForSelector('.prow'); await q.waitForSelector('#podium[data-models]', { timeout: 60000 }); await q.evaluate(() => new Promise((rr) => setTimeout(rr, 2500)));
  await shot(q, 's8_players_demo_phone'); await q.context().close();
  // ---- ISO
  if (ISO) {
    const d = await page(env, { w: 1280, h: 900 }); await d.goto(env.url + '#/players?demo=1'); await d.waitForSelector('.prow'); await loadIso(d);
    await d.waitForSelector('#podium[data-models="iso"]', { timeout: 180000 }); await d.evaluate(() => new Promise((rr) => setTimeout(rr, 3000))); await shot(d, 's8_players_demo_desktop_iso');
    await d.click('#sim-rank'); await d.evaluate(() => new Promise((rr) => setTimeout(rr, 450))); await shot(d, 's8_players_demo_rising_iso');
    await d.waitForSelector('#podium[data-models="iso"]'); await d.evaluate(() => new Promise((rr) => setTimeout(rr, 2500))); await shot(d, 's8_players_demo_desktop_iso_after');
    await d.context().close();
    const m = await page(env, { w: 390, h: 844, mobile: true }); await m.goto(env.url + '#/players?demo=1'); await m.waitForSelector('.prow'); await loadIso(m);
    await m.waitForSelector('#podium[data-models="iso"]', { timeout: 180000 }); await m.evaluate(() => new Promise((rr) => setTimeout(rr, 3000))); await shot(m, 's8_players_demo_phone_iso'); await m.context().close();
  }
} finally { await env.stop(); }
console.log(fail ? 'FAILED ' + fail : 'ALL OK'); process.exit(fail ? 1 : 0);
