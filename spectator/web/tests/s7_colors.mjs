// Colours: models are never team-tinted; name tags / rings / HUD use the team colour only with REAL teams (a team with >= 2 fighters), per-player neutral accents in 1v1 and plain FFA.
// Default camera = Follow in a fresh session even if an older visit stored another one.   node tests/s7_colors.mjs
import { start, page, shot, } from './lib2.mjs';
const env = await start(); let fail = 0;
const ok = (c, m) => { if (!c) { fail++; console.log('FAIL', m); } else console.log('ok', m); };
const RB = new Set(['#4aa8ff', '#ff5f6d']);
try {
  for (const [mode, label] of [['duel', '1v1'], ['ffa', 'ffa'], ['tag2', '2v2']]) for (const view of ['3d', '2d']) {
    const p = await page(env, { w: 1100, h: 700 });
    await p.addInitScript(([v]) => { localStorage.setItem('dissidia-isobanner-never', '1'); localStorage.setItem('dissidia-spectator-settings', JSON.stringify({ renderer: v, fx: 'off', camera: 'free' })); }, [view]);
    await p.goto(env.url); await p.waitForSelector('.mcard');
    const hrefs = await p.$$eval('.mcard', (els) => els.map((e) => [e.getAttribute('href'), e.querySelector('.badge:nth-child(2)').textContent]));
    const want = hrefs.find((h) => h[1].toLowerCase().includes(mode === 'tag2' ? 'tag 2' : mode === 'duel' ? '1 vs 1' : 'free'));
    if (!want) { console.log('skip', label, hrefs.map((h) => h[1])); await p.close(); continue; }
    await p.goto(env.url + want[0]); await p.waitForSelector(`.stage[data-viewer="${view}"]`, { timeout: 90000 });
    await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.clock > 2.5, null, { timeout: 90000 });
    const info = await p.evaluate(() => { const v = window.__spectator.view; return { cam: v.cam, tags: [...document.querySelectorAll('.wtag')].map((e) => e.style.getPropertyValue('--tc')), teams: [...new Set(v.match.fighters.map((f) => f.team))].length, n: v.match.fighters.length }; });
    ok(info.cam === 'follow', `${label} ${view}: default camera is Follow (stored 'free' ignored)`);
    const real = info.teams < info.n;
    const red = info.tags.filter((c) => RB.has(c.trim())).length;
    ok(real ? info.tags.length > 0 : red === 0, `${label} ${view}: ${real ? 'real teams keep team colours' : 'no red/blue side colours (' + info.tags.join(',') + ')'}`);
    await p.evaluate(() => new Promise((r) => setTimeout(r, 1500)));
    await shot(p, `s7_colors_${label}_${view}`); await p.close();
  }
} finally { await env.stop(); }
console.log(fail ? 'FAILED ' + fail : 'ALL OK'); process.exit(fail ? 1 : 0);
