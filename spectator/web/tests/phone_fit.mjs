// On phones the whole match player is inside the visible viewport (portrait + landscape, live and replay), after load and after a rotation; rotating to landscape goes fullscreen.
import { start, page, shot } from './lib2.mjs';
const env = await start(); let fails = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) fails++; };
const rect = (p) => p.evaluate(() => { const r = document.querySelector('.stage-frame').getBoundingClientRect(), hh = document.querySelector('header.top').getBoundingClientRect().bottom, fs = document.querySelector('.stage-frame').classList.contains('fs-on');
  return { t: r.top, b: r.bottom, l: r.left, r: r.right, w: innerWidth, h: (window.visualViewport || { height: innerHeight }).height, hh, fs }; });
const inside = (r) => (r.fs ? r.t >= -1 : r.t >= r.hh - 2) && r.b <= r.h + 1 && r.l >= -1 && r.r <= r.w + 1;
try {
  const m = (await (await fetch(`http://127.0.0.1:${env.mockPort}/api/matches?limit=1`)).json()).matches[0];
  for (const [name, w, h] of [['portrait', 390, 844], ['small-portrait', 360, 640], ['landscape', 844, 390], ['small-landscape', 640, 360]]) {
    for (const view of ['3d', '2d']) {
      const p = await page(env, { w, h, mobile: true }); await p.addInitScript((v) => localStorage.setItem('dissidia-spectator-settings', JSON.stringify({ renderer: v, fx: 'off' })), view);
      await p.goto(env.url + '#/match/' + m.id); await p.waitForSelector(`.stage[data-viewer="${view}"]`, { timeout: 60000 });
      await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.frames.length > 10, null, { timeout: 60000 });
      await p.evaluate(() => new Promise((r) => requestAnimationFrame(() => requestAnimationFrame(r))));
      const r = await rect(p); ok(inside(r), `${name} ${view}: whole player inside the viewport (top ${r.t.toFixed(0)} bottom ${r.b.toFixed(0)} of ${r.h.toFixed(0)}, header ${r.hh.toFixed(0)}, left ${r.l.toFixed(0)} right ${r.r.toFixed(0)} of ${r.w})`);
      if (name.endsWith('portrait')) { const c = await p.evaluate(() => Math.max(...['.seek', '.rbar .btn'].map((q) => document.querySelector(q).getBoundingClientRect().bottom))); ok(c <= r.h + 1, `${name} ${view}: the seek bar and play button are on screen (bottom ${c.toFixed(0)} of ${r.h.toFixed(0)})`); }
      if (view === '3d') await shot(p, `fit_${name}`);
      if (name === 'portrait' && view === '3d') {   // rotate to landscape: fullscreen and still fitting
        await p.setViewportSize({ width: h, height: w }); await p.evaluate(() => dispatchEvent(new Event('orientationchange'))); await p.waitForFunction(() => document.querySelector('.stage-frame').classList.contains('fs-on'), null, { timeout: 5000 }).catch(() => {});
        const r2 = await rect(p); ok(r2.fs && inside(r2), `rotation to landscape: fullscreen player fills the viewport (${JSON.stringify(r2)})`); await shot(p, 'fit_rotated_fs');
      }
      await p.context().close();
    }
  }
} finally { await env.stop(); }
process.exit(fails ? 1 : 0);
