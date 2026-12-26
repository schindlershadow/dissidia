// The replay timeline: every legend entry and marker is drawn alike (a marker kind's class name must not pick up another element's style, as "assist" did).
import { start, page } from './lib.mjs';
const env = await start(); let fails = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) fails++; };
try {
  const id = (await (await fetch(`http://127.0.0.1:${env.mockPort}/api/matches?limit=1`)).json()).matches[0].id;
  for (const [w, h] of [[1440, 900], [390, 800]]) {
    const p = await page(env, { w, h, mobile: w < 700 }); await p.goto(env.url + '#/match/' + encodeURIComponent(id)); await p.waitForSelector('.legend span');
    const items = await p.$$eval('.legend span', (els) => els.map((e) => { const r = e.getBoundingClientRect(), s = getComputedStyle(e); return { k: e.className, on: !e.hidden, used: !!document.querySelector('.seek .mk.' + e.dataset.k), text: e.textContent, w: r.width, h: r.height, cut: e.scrollWidth - e.clientWidth, clip: s.clipPath }; }));
    const bad = items.filter((i) => i.on && (!i.text || i.h < 12 || i.w < 30 || i.cut > 1 || i.clip !== 'none'));   // (only the kinds this battle has are listed)
    ok(items.length === 8 && items.some((i) => i.on) && items.every((i) => i.on === i.used) && !bad.length, `${w} px: the legend lists the ${items.filter((i) => i.on).length} marker kinds of this battle, each with its name ${JSON.stringify(bad)}`);
    // markers: the same box for every diamond kind (EX burst is a star and sized by its own rule)
    const sizes = await p.evaluate(() => { const bar = document.querySelector('.seek'); return ['ko', 'assist', 'summon', 'tagIn'].map((k) => { const m = document.createElement('button'); m.className = 'mk ' + k; bar.append(m); const s = getComputedStyle(m), out = [k, s.width, s.height, s.clipPath, s.display, s.overflow].join(' '); m.remove(); return out.slice(k.length); }); });
    ok(new Set(sizes).size === 1, `${w} px: an assist marker is drawn like the others (${[...new Set(sizes)].join(' | ')})`);
    await p.context().close();
  }
} finally { await env.stop(); }
console.log(fails ? fails + ' FAILED' : 'ALL PASSED'); process.exit(fails ? 1 : 0);
