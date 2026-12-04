// The footer is anchored to the bottom of short pages: empty live page, History empty state, My matches; desktop and phone sizes. footer bottom == viewport height.
import { start, page } from './lib2.mjs';
const env = await start(); let fail = 0; const ok = (c, m) => { console.log(c ? 'PASS' : 'FAIL', m); if (!c) fail++; };
try {
  for (const [w, h, mobile] of [[1280, 800, false], [390, 844, true]]) for (const [name, hash, sel] of [['live (empty)', '#/?mode=none', null], ['history empty state', '#/history?player=zzzz-nobody', '#history-empty, .empty'], ['my matches', '#/me', null]]) {
    const p = await page(env, { w, h, mobile }); await p.goto(env.url + hash); await p.waitForSelector('footer.foot'); if (sel) await p.waitForSelector(sel, { timeout: 15000 }).catch(() => {});
    await p.evaluate(() => new Promise((r) => setTimeout(r, 400)));
    const r = await p.evaluate(() => ({ b: document.querySelector('footer.foot').getBoundingClientRect().bottom, vh: innerHeight, sh: document.scrollingElement.scrollHeight }));
    ok(Math.abs(r.b - r.vh) <= 1 || (r.sh > r.vh && Math.abs(r.b - r.sh) <= 1), `${name} at ${w}x${h}: footer bottom ${Math.round(r.b)} vs viewport ${r.vh} (page ${r.sh})`); await p.context().close();
  }
} finally { await env.stop(); }
process.exit(fail ? 1 : 0);
