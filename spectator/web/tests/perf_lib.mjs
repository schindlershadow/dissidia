// Perf measurement shared by tests/perf_probe.mjs (report) and tests/perf_budget.mjs (regression test).
// measure(page, {seconds}) installs a requestAnimationFrame recorder in the page and, through CDP, reads main-thread time buckets (script / layout / style / paint)
// and the JS heap before and after; renderer.info (draw calls / triangles) comes from the 3D viewer's renderer.
export async function openReplay(p, file, { settings = {}, seekK = 0.3, viewer = '3d' } = {}) {
  await p.addInitScript((s) => localStorage.setItem('dissidia-spectator-settings', JSON.stringify(s)), { fx: 'full', renderer: viewer, ...settings });
  return async (envUrl) => {
    if (process.env.MATCH) await p.goto(envUrl + '#/match/' + process.env.MATCH);   // a stored match of the server behind the site (real phone: no local files)
    else { await p.goto(envUrl); await p.waitForSelector('#replay-file', { state: 'attached' }); await p.setInputFiles('#replay-file', file); }
    await p.waitForSelector('.stage[data-viewer="' + viewer + '"]', { timeout: 120000 });
    await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.frames.length > 100, null, { timeout: 120000 });
    await p.evaluate((k) => { const v = window.__spectator.view; v.session.seek(v.session.duration * k); v.session.paused = false; v.syncPlay(); }, seekK);
  };
}
export async function measure(p, { seconds = 8, cpu = 1, warm = 2 } = {}) {
  const cdp = await p.context().newCDPSession(p); await cdp.send('Performance.enable');
  if (cpu > 1) await cdp.send('Emulation.setCPUThrottlingRate', { rate: cpu });
  await p.evaluate((w) => new Promise((r) => setTimeout(r, w * 1000)), warm);   // let textures / first frames settle
  const m0 = Object.fromEntries((await cdp.send('Performance.getMetrics')).metrics.map((x) => [x.name, x.value]));
  await p.evaluate(() => {
    const R = window.__perf = { d: [], t0: performance.now(), calls: [], tris: [], long: 0, longMax: 0, stop: false };
    try { new PerformanceObserver((l) => { for (const e of l.getEntries()) { R.long++; R.longMax = Math.max(R.longMax, e.duration); } }).observe({ entryTypes: ['longtask'] }); } catch (e) { /* no long task api */ }
    let last = 0; const tick = (t) => {
      if (last) R.d.push(t - last); last = t;
      const v = window.__spectator.view && window.__spectator.view.viewer; if (v && v.renderer && R.d.length % 10 === 0) { R.calls.push(v.renderer.info.render.calls); R.tris.push(v.renderer.info.render.triangles); }
      if (!R.stop) requestAnimationFrame(tick);
    }; requestAnimationFrame(tick);
  });
  await p.evaluate((s) => new Promise((r) => setTimeout(r, s * 1000)), seconds);
  const r = await p.evaluate(() => { window.__perf.stop = true; const R = window.__perf; const v = window.__spectator.view.viewer, i = v && v.renderer ? v.renderer.info : null;
    return { d: R.d, secs: (performance.now() - R.t0) / 1000, calls: R.calls, tris: R.tris, long: R.long, longMax: R.longMax, geos: i ? i.memory.geometries : 0, texs: i ? i.memory.textures : 0, programs: i ? i.programs.length : 0, dpr: v && v.renderer ? v.renderer.getPixelRatio() : 0,
      dom: document.getElementsByTagName('*').length, q: window.__spectator.view.quality || null }; });
  const m1 = Object.fromEntries((await cdp.send('Performance.getMetrics')).metrics.map((x) => [x.name, x.value]));
  if (cpu > 1) await cdp.send('Emulation.setCPUThrottlingRate', { rate: 1 });
  const sorted = [...r.d].sort((a, b) => a - b), q = (k) => sorted[Math.min(sorted.length - 1, Math.floor(sorted.length * k))] || 0, med = (a) => [...a].sort((x, y) => x - y)[Math.floor(a.length / 2)] || 0;
  const per = (k) => +(((m1[k] - m0[k]) / r.secs) * 1000).toFixed(0);   // ms of main-thread time per second of wall clock
  return { fps: +(r.d.length / r.secs).toFixed(1), p50: +q(.5).toFixed(1), p95: +q(.95).toFixed(1), p99: +q(.99).toFixed(1), max: +(sorted[sorted.length - 1] || 0).toFixed(1), slow33: r.d.filter((x) => x > 33.4).length, frames: r.d.length,
    calls: med(r.calls), callsMax: Math.max(0, ...r.calls), tris: med(r.tris), longTasks: r.long, longMax: +r.longMax.toFixed(0), geos: r.geos, texs: r.texs, programs: r.programs, dpr: r.dpr, dom: r.dom, quality: r.q,
    msPerSec: { task: per('TaskDuration'), script: per('ScriptDuration'), layout: per('LayoutDuration'), style: per('RecalcStyleDuration') }, heapMB: +(m1.JSHeapUsedSize / 1048576).toFixed(1) };
}
