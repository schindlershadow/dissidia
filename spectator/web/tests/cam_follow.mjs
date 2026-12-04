// The per-fighter camera follows the fighter that replaced the followed one (tag-out / KO) instead of showing empty sky; 2D and 3D viewers.
import { start, page, shot } from './lib2.mjs';
const env = await start(); let fails = 0; const ok = (c, m) => { if (!c) { fails++; console.log('FAIL', m); } else console.log('ok  ', m); };
try {
  for (const r of ['2d', '3d']) {
    const p = await page(env, { w: 1100, h: 700 });
    await p.addInitScript((r) => { localStorage.setItem('dissidia-spectator-settings', JSON.stringify({ renderer: r, fx: 'off' })); sessionStorage.setItem('dissidia-spectator-settings-camera', 'fighter'); }, r);
    await p.goto(env.url); await p.waitForSelector('.mcard'); const hr = await p.$$eval('.mcard', (els) => els.map((e) => [e.getAttribute('href'), e.textContent])); const t = hr.find((x) => /tag 2/i.test(x[1])) || hr[0];
    await p.goto(env.url + t[0]); await p.waitForSelector(`.stage[data-viewer="${r}"]`, { timeout: 90000 });
    await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.clock > 2.5, null, { timeout: 90000 });
    const res = await p.evaluate(() => {
      const v = window.__spectator.view, vw = v.viewer, m = v.match; vw.focus = 0; const smp = v.session.sample(); const F = smp.fighters.map((f) => ({ ...f, out: false, ko: false }));
      const mate = m.fighters.findIndex((f, i) => i !== 0 && f.team === m.fighters[0].team); const base = vw.followIdx({ fighters: F });
      F[0].out = true; const swapped = vw.followIdx({ fighters: F }); F[mate].ko = true; const any = vw.followIdx({ fighters: F });
      return { mate, base, swapped, any, team0: m.fighters[any] && m.fighters[any].team, n: m.fighters.length };
    });
    ok(res.base === 0, r + ': follows the chosen fighter while it is on the field');
    ok(res.swapped === res.mate, r + ': follows its replacement (the partner) when it is tagged out');
    ok(res.any !== 0 && res.any !== res.mate, r + ': falls back to any living fighter');
    await p.evaluate(() => { const v = window.__spectator.view, s = v.session.sample(); s.fighters[0].out = true; v.session.paused = false; });
    await p.waitForTimeout(1200); await shot(p, `cam_follow_${r}`);
    ok(p.errs.length === 0, r + ' no page errors ' + p.errs.join('|'));
    await p.context().close();
  }
} finally { await env.stop(); }
process.exit(fails ? 1 : 0);
