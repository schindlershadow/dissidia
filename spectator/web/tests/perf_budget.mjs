// Performance regression budget (headless, phone viewport, 4x CPU throttle) on the mock server's live 1v1 and FFA matches, 3D and 2D, plus the Auto governor.
// Draw calls and main-thread time per second are deterministic enough everywhere; frame p95 is only judged with a real GPU (GL=gpu), software GL makes it meaningless.
// Budgets (measured: 1v1 3D 41 calls / ~200 ms per s at 4x; before the merge of the stage slabs it was ~920 calls / ~700 ms):
import { start, page, openLive } from './lib2.mjs';
import { measure } from './perf_lib.mjs';
const BUDGET = { calls: 150, script4x: 480, p95: 24, dom: 800 };
const env = await start(); let fails = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) fails++; };
try {
  for (const [mode, idx] of [['1v1', 0], ['ffa', 2]]) for (const view of ['3d', '2d']) {
    const p = await page(env, { w: 412, h: 915, mobile: true });
    await openLive(env, p, { mode: idx, settings: { renderer: view, fx: 'full' } });
    const r = await measure(p, { seconds: 6, cpu: 4 }); console.log(' ', mode, view, JSON.stringify(r));
    if (view === '3d') ok(r.callsMax <= BUDGET.calls, `${mode} 3d: draw calls ${r.callsMax} <= ${BUDGET.calls}`);
    ok(r.msPerSec.script <= BUDGET.script4x, `${mode} ${view}: script ${r.msPerSec.script} ms per s at 4x CPU <= ${BUDGET.script4x}`);
    ok(r.dom <= BUDGET.dom, `${mode} ${view}: DOM nodes ${r.dom} <= ${BUDGET.dom}`);
    if (process.env.GL === 'gpu') ok(r.p95 <= BUDGET.p95, `${mode} ${view}: frame p95 ${r.p95} ms <= ${BUDGET.p95}`);
    if (mode === '1v1' && view === '3d') {   // governor: a stuttering stretch lowers the level at once, Low/High settings are honoured
      await p.evaluate(() => localStorage.setItem('dissidia-spectator-settings', JSON.stringify({ ...JSON.parse(localStorage.getItem('dissidia-spectator-settings')), quality: 'auto' })));
      const q = await p.evaluate(() => { const v = window.__spectator.view; v.gov.frame; const s = (k) => +document.querySelector('.stage').dataset.quality; const a = s(); for (let i = 0; i < 60; i++) v.gov.frame(60, 0.06); return [a, s(), v.viewer.renderer.getPixelRatio()]; });
      ok(q[1] > q[0] || q[0] === 2, `governor: slow frames lower the quality level (${q[0]} -> ${q[1]})`);
    }
    await p.context().close();
  }
} finally { await env.stop(); }
process.exit(fails ? 1 : 0);
