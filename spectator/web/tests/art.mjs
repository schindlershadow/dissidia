// Game pictures (src/art.js): stage pictures and fighter faces in the lists, friend-card player icons, select portraits behind the player pages, and the live page with nothing live.
// GitHub is not contacted: every picture request gets a 1x1 stand-in (or fails, for the fallback check).
import { start, page, shot } from './lib2.mjs';
const PNG = Buffer.from('iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNk+M9QDwADhgGAWjR9awAAAABJRU5ErkJggg==', 'base64');
const env = await start({ art: true }); let fails = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) fails++; };
const api = async (u) => (await fetch(`http://127.0.0.1:${env.mockPort}${u}`)).json();
async function open(hash, { broken = false, live = true, w = 1440, h = 900 } = {}) {
  const p = await page(env, { w, h, mobile: w < 700 }); p.asked = [];
  await p.route('https://raw.githubusercontent.com/**', (r) => { p.asked.push(r.request().url()); return broken ? r.fulfill({ status: 404 }) : r.fulfill({ status: 200, contentType: 'image/png', body: PNG }); });
  // give every human player of the mock a friend-card icon, as a game that sends one would
  await p.route('**/api/**', async (r) => {
    if (!live && /\/api\/live(\?|$)/.test(r.request().url())) return r.fulfill({ json: { matches: [] } });
    const res = await r.fetch(); let j; try { j = await res.json(); } catch { return r.fulfill({ response: res }); }
    const walk = (o) => { if (!o || typeof o !== 'object') return; if (Array.isArray(o.players)) o.players.forEach((x) => { if (x && typeof x === 'object') x.icon = 5; }); Object.values(o).forEach(walk); if (o.top_costume !== undefined) Object.assign(o, { icon: 5, msg: 'Sweet Meats', play_s: 840885 }); };
    walk(j); return r.fulfill({ response: res, json: j });
  });
  if (!live) await p.routeWebSocket(/\/ws\/lobby/, () => {});
  await p.goto(env.url + hash); return p;
}
try {
  let p = await open('#/history'); await p.waitForSelector('.hrow .stage-art');
  ok((await p.$$('.hrow .stage-art')).length > 0, 'history rows have the stage picture');
  ok((await p.$$('.hrow img.picon')).length > 0, "history rows show the players' icons");
  await p.waitForSelector('.hrow .ci-s[data-icon="hd"] img'); ok(true, 'fighter faces without a disc');
  ok(p.asked.every((u) => /\/(Niosa\/D012FFRT|schindlershadow\/dissidia-hd-textures)\/[0-9a-f]{40}\//.test(u)), 'pictures come only from the two packs, at pinned commits');
  await p.context().close();
  p = await open('#/history', { w: 390, h: 800 }); await p.waitForSelector('.hrow .stage-art');
  ok(await p.$eval('.hrow .ci-s img', (e) => e.getBoundingClientRect().width > 10), 'phone: the faces are shown in the list');
  await shot(p, 'art_history_phone'); await p.context().close();
  p = await open('#/history', { broken: true }); await p.waitForSelector('.hrow'); await p.waitForFunction(() => !document.querySelector('.hrow .stage-art, .hrow img.picon, .hrow .ci-s img'));
  ok(true, 'a picture that cannot be loaded leaves nothing behind'); await p.context().close();
  const pl = (await api('/api/players?limit=1')).players[0];
  p = await open('#/player/' + encodeURIComponent(pl.id || pl.name)); await p.waitForSelector('.bg-art img'); await p.waitForSelector('.pl-title img.picon');
  const card = await p.$eval('.pl-card', (e) => e.textContent);
  ok(card.includes('Sweet Meats') && card.includes('Play time 233 h 34 min'), 'player page: the friend card message and play time (' + card + ')');
  ok(await p.evaluate(() => { const m = document.querySelector('main'); return getComputedStyle(m).zIndex === '0' && getComputedStyle(m).position === 'relative'; }), 'the portraits are painted above the page background, below its content');
  ok(true, 'player page: portraits behind it and the player icon by the name'); await shot(p, 'art_player'); await p.context().close();
  p = await open('#/players'); await p.waitForSelector('.bg-art img'); await p.waitForSelector('.pr-name img.picon');
  ok(true, 'players page: portraits and icons'); await p.context().close();
  p = await open('#/', { live: false }); await p.waitForSelector('.idle .hrow'); await p.waitForSelector('.idle-pick');
  const mid = await p.$eval('.grid > .quiet', (e) => { const a = e.getBoundingClientRect(), b = e.parentElement.getBoundingClientRect(); return Math.abs((a.left + a.right) / 2 - (b.left + b.right) / 2); });
  ok(mid < 2, `the quiet tile is centred (off by ${mid.toFixed(1)} px)`);
  ok((await p.$$('.idle-player')).length > 0, 'nothing live: latest battles, top players and most picked fighters'); await shot(p, 'art_lobby_quiet', { fullPage: true });
  ok(p.errs.length === 0, 'no page errors ' + p.errs.join(';')); await p.context().close();
  p = await open('#/'); await p.waitForSelector('.mcard .stage-art'); ok(await p.$eval('.idle', (e) => e.hidden), 'live cards have the stage picture; no quiet panel while matches are live'); await p.context().close();
  // the series logos, versus strips, match intro, name tags and result lettering
  p = await open('#/history'); await p.waitForSelector('.hrow .series img'); ok(true, 'history: series logos'); await p.context().close();
  p = await open('#/'); await p.waitForSelector('.mcard .mc-vs .strip img'); ok(await p.$$eval('.bg-art img', (e) => e.length) === 3, 'live page: versus strips, and three random portraits behind it');
  const hrefs = await p.$$eval('.mcard', (els) => els.map((e) => e.getAttribute('href'))); await p.context().close();
  p = await open(hrefs[0], { w: 390, h: 800 }); await p.waitForSelector('.intro .intro-f');
  const fit = await p.$eval('.intro', (e) => { const a = e.getBoundingClientRect(); return [...e.querySelectorAll('.intro-f')].every((f) => { const b = f.getBoundingClientRect(); return b.left >= a.left - 1 && b.right <= a.right + 1 && b.top >= a.top - 1 && b.bottom <= a.bottom + 1; }); });
  ok(fit, 'match intro: every fighter fits on the stage'); await p.waitForSelector('.intro', { state: 'detached' }); ok(true, 'the intro goes away by itself');
  await p.context().close();
  const sm = (await api('/api/matches?limit=1')).matches[0];
  p = await open('#/match/' + encodeURIComponent(sm.id)); await p.waitForSelector('.wtag img.picon', { state: 'attached', timeout: 60000 }); ok(true, 'name tags over the fighters have the player icon');
  await p.waitForSelector('.rp .fp-names small img.picon', { state: 'attached' }); ok(true, 'and so does the HUD');
  await p.evaluate(() => window.__spectator.view.fx.showResult({ winner: 0, reason: 'ko', duration: 60, stats: [] }, {})); await p.waitForSelector('.result h2 .lt-win img'); ok(await p.$eval('.result h2', (e) => e.textContent) === 'VICTORY', 'result screen: WIN lettering, still read as VICTORY');
  ok(p.errs.length === 0, 'no page errors ' + p.errs.join(';')); await p.context().close();
  p = await open('#/players'); await p.waitForSelector('.pod-lt .lt-rank img'); ok(true, 'podium: rank lettering'); await p.context().close();
  // names and messages are typed by players: markup in them is shown as text, and long ones do not widen the page
  const EVIL = '<img src=x onerror="window.__xss=1"><script>window.__xss=2</script>', LONG = 'W'.repeat(200);
  for (const [label, hash, text, w] of [['history', '#/history', EVIL, 1440], ['players', '#/players', EVIL, 390], ['player', '#/player/' + encodeURIComponent(pl.id || pl.name), EVIL, 390], ['player, long words', '#/player/' + encodeURIComponent(pl.id || pl.name), LONG, 390], ['quiet lobby', '#/', EVIL, 390]]) {
    p = await page(env, { w, h: 800, mobile: w < 700 }); await p.route('https://raw.githubusercontent.com/**', (r) => r.fulfill({ status: 200, contentType: 'image/png', body: PNG }));
    await p.route('**/api/**', async (r) => {
      if (/\/api\/live(\?|$)/.test(r.request().url())) return r.fulfill({ json: { matches: [] } });
      const res = await r.fetch(); let j; try { j = await res.json(); } catch { return r.fulfill({ response: res }); }
      const walk = (o) => { if (!o || typeof o !== 'object') return; if (typeof o.name === 'string') o.name = text; if (typeof o.player === 'string' && o.player) o.player = text; if (o.top_costume !== undefined) o.msg = text; Object.values(o).forEach(walk); };
      walk(j); return r.fulfill({ response: res, json: j });
    });
    await p.routeWebSocket(/\/ws\/lobby/, () => {});
    await p.goto(env.url + hash); await p.waitForFunction((t) => document.body.textContent.includes(t), text);
    const r = await p.evaluate(() => ({ xss: window.__xss, injected: document.querySelectorAll('img[src="x"], #app script').length, wide: document.documentElement.scrollWidth - innerWidth }));
    ok(!r.xss && !r.injected, `${label}: markup in a name or message stays text`); ok(r.wide <= 1, `${label}: the page is not widened (${r.wide} px)`);
    await p.context().close();
  }
} finally { await env.stop(); }
console.log(fails ? fails + ' FAILED' : 'ALL PASSED'); process.exit(fails ? 1 : 0);
