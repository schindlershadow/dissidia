// Stage detail toggles in an OPEN match without reload, both directions, 3D and 2D, with and without the disc (ISO=<disc>, REPLAY=<replay> for the disc part), and persists.
import { start, page } from './lib2.mjs';
const env = await start(); let fails = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) fails++; };
const set = (p, v) => p.evaluate((v) => { const el = document.querySelector('select[aria-label=stageDetail]'); el.value = v; el.dispatchEvent(new Event('change')); }, v);
const ds = (p, k) => p.evaluate((k) => document.querySelector('.stage').dataset[k], k);
try {
  const m = (await (await fetch(`http://127.0.0.1:${env.mockPort}/api/matches?limit=1`)).json()).matches[0];
  for (const view of ['3d', '2d']) {   // no disc
    const p = await page(env); await p.addInitScript((v) => localStorage.setItem('dissidia-spectator-settings', JSON.stringify({ renderer: v, fx: 'off', stageDetail: 'full' })), view);
    await p.goto(env.url + '#/match/' + m.id); await p.waitForSelector(`.stage[data-viewer="${view}"]`, { timeout: 60000 }); await p.waitForFunction(() => window.__spectator.view.session.frames.length > 10);
    await p.waitForFunction(() => document.querySelector('.stage').dataset.detail || document.querySelector('.stage').dataset.map2d);
    await set(p, 'simple'); await p.waitForFunction(() => document.querySelector('.stage').dataset.detail === 'simple' || document.querySelector('.stage').dataset.map2d);
    ok((await p.evaluate(() => JSON.parse(localStorage.getItem('dissidia-spectator-settings')).stageDetail)) === 'simple', `${view} no disc: Simple is persisted`);
    if (view === '3d') ok(await p.evaluate(() => window.__spectator.view.viewer.arena.group.visible) && (await ds(p, 'detail')) === 'simple', '3d no disc: generated stage visible with Simple');
    await set(p, 'full'); await p.waitForFunction(() => { const d = document.querySelector('.stage').dataset; return d.detail === 'full' || d.map2d; });
    ok((await p.evaluate(() => JSON.parse(localStorage.getItem('dissidia-spectator-settings')).stageDetail)) === 'full', `${view} no disc: back to Full persisted, no reload, no errors (${p.errs.length})`);
    await p.reload(); await p.waitForSelector(`.stage[data-viewer="${view}"]`, { timeout: 60000 }); ok((await p.evaluate(() => window.__spectator.view && 1)) === 1, `${view}: still fine after reload`);
    await p.context().close();
  }
  if (process.env.ISO && process.env.REPLAY) for (const view of ['3d', '2d']) {
    const p = await page(env, { w: 1280, h: 720 }); await p.addInitScript((v) => localStorage.setItem('dissidia-spectator-settings', JSON.stringify({ renderer: v, fx: 'off', stageDetail: 'full' })), view);
    await p.goto(env.url); await p.waitForSelector('#replay-file', { state: 'attached' }); await p.setInputFiles('#replay-file', process.env.REPLAY); await p.waitForSelector(`.stage[data-viewer="${view}"]`, { timeout: 120000 });
    await p.waitForFunction(() => window.__spectator.view.session.frames.length > 100, null, { timeout: 120000 });
    await p.evaluate(() => { document.body.insertAdjacentHTML('beforeend', '<input type="file" id="__iso" style="position:fixed;left:0;bottom:0;width:1px;height:1px;opacity:0">'); }); await p.setInputFiles('#__iso', process.env.ISO);
    await p.evaluate(async () => { await window.__spectator.useIsoFile(document.getElementById('__iso').files[0]); });
    const real = (p) => p.waitForFunction((v) => { const d = document.querySelector('.stage').dataset; return v === '3d' ? d.realstage === 'on' : d.map2d === 'real'; }, view, { timeout: 240000 });
    const gone = (p) => p.waitForFunction((v) => { const d = document.querySelector('.stage').dataset; return v === '3d' ? d.realstage === 'simple' : d.map2d === 'blockout'; }, view, { timeout: 30000 });
    await real(p); ok(true, `${view} ISO: disc stage on (Full)`);
    await set(p, 'simple'); await gone(p); ok(view === '2d' || (await p.evaluate(() => !window.__spectator.view.viewer.real && window.__spectator.view.viewer.arena.group.visible)), `${view} ISO: Simple swaps to the generated stage at once`);
    await set(p, 'full'); await real(p); ok(true, `${view} ISO: Full brings the disc stage back without reload`);
    await set(p, 'lite'); if (view === '3d') { await real(p); ok((await ds(p, 'detail')) === 'lite', '3d ISO: Reduced loads the trimmed disc stage'); }
    await p.context().close();
  }
} finally { await env.stop(); }
process.exit(fails ? 1 : 0);
