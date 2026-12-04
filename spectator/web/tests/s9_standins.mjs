// Original per-character stand-in figures: every roster id builds (all costumes), cost numbers, lineup sheets (front + 3/4, idle and attack poses), alternate costumes.
//   node tests/s9_standins.mjs        sheets go to shots/standins_*.png
import { start, page, shot } from './lib2.mjs';
const env = await start(); let fail = 0;
const ok = (c, m) => { if (!c) { fail++; console.log('FAIL', m); } else console.log('ok', m); };
try {
  const p = await page(env, { w: 1500, h: 760 }); await p.goto(env.url + '#/players?demo=1'); await p.waitForSelector('.prow'); await p.waitForSelector('#podium[data-models="standin"]', { timeout: 60000 });
  const res = await p.evaluate(async () => {
    const S = await import('/src/view3d/standins.js'), P = await import('/src/protocol.js'), T = (await import('/src/view3d/three_export.js')).THREE;
    const ids = Object.keys(P.CHARS).map(Number), out = { ids, miss: ids.filter((i) => !S.STANDIN_IDS.includes(i)), cost: {}, bad: [], gen: null };
    for (const id of [...ids, 99]) for (const c of [0, 1, 2, 3]) {
      const si = await S.createStandIn(id, c); si.update({ x: 0, y: 0, z: 0, script: 1, ko: false }, 0.016); const bb = new T.Box3().setFromObject(si.object), z = bb.getSize(new T.Vector3());
      if (!isFinite(z.y) || z.y < 0.8 || z.y > 4) out.bad.push(id + ':' + c + ' h=' + z.y);
      if (c === 1) { const k = S.standInCost(id, 1); out.cost[id] = k; if (id === 99) out.gen = k; }
    }
    return out;
  });
  ok(res.miss.length === 0, 'every roster id has a stand-in row (' + res.ids.length + ' ids, missing ' + res.miss + ')');
  ok(res.bad.length === 0, 'every id x costume 0-3 builds with a sane height ' + res.bad.join(','));
  const costs = Object.values(res.cost), mx = Math.max(...costs.map((c) => c.tris)), mm = Math.max(...costs.map((c) => c.meshes));
  console.log('cost per figure: meshes avg', (costs.reduce((a, c) => a + c.meshes, 0) / costs.length).toFixed(1), 'max', mm, '| triangles avg', Math.round(costs.reduce((a, c) => a + c.tris, 0) / costs.length), 'max', mx);
  ok(mm <= 20 && mx <= 3500, 'light: <= 20 meshes and <= 3500 triangles per figure');
  // lineup renderer inside the page
  const sheet = async (ids, { costume = 1, view = 'front', pose = 'idle', name }) => {
    await p.evaluate(async ([ids, costume, view, pose]) => {
      const cols = ids.length; const S = await import('/src/view3d/standins.js'), P = await import('/src/protocol.js'), T = (await import('/src/view3d/three_export.js')).THREE;
      document.querySelectorAll('#__sheet').forEach((e) => e.remove());
      const cv = document.createElement('canvas'); cv.id = '__sheet'; cv.width = 1500; cv.height = 760; cv.style.cssText = 'position:fixed;left:0;top:0;z-index:99999;background:#12183a'; document.body.append(cv);
      const r = new T.WebGLRenderer({ canvas: cv, antialias: true }); r.setSize(1500, 760, false); r.setClearColor(0x1a2250);
      const sc = new T.Scene(); sc.add(new T.HemisphereLight(0xcfdcff, 0x202850, 1.9)); const k = new T.DirectionalLight(0xfff0d0, 2.6); k.position.set(3, 6, 6); sc.add(k); const rim = new T.DirectionalLight(0x8fd8ff, 1.2); rim.position.set(-4, 3, -5); sc.add(rim);
      const rows = 1, W = 2.3, floor = new T.Mesh(new T.PlaneGeometry(cols * W, rows * 3.2), new T.MeshBasicMaterial({ color: 0x2a3470 })); floor.rotation.x = -Math.PI / 2; floor.position.set(0, -0.01, 0); sc.add(floor);
      const fig = [];
      for (let i = 0; i < ids.length; i++) {
        const si = await S.createStandIn(ids[i], costume), col = i % cols, row = Math.floor(i / cols); si.object.position.set((col - (cols - 1) / 2) * W, 0, (row - (rows - 1) / 2) * 3.0);
        si.object.rotation.y = view === 'front' ? 0 : -0.6;
        const st = { x: 0, y: 0, z: 0, script: 1, ko: false };
        if (pose === 'attack') { st.script = 10005 + (i % 3); si.update({ ...st, script: 1 }, 0.016); si.update(st, 0.016); for (let n = 0; n < 8; n++) si.update(st, 0.016); }
        else if (pose === 'run') { for (let n = 0; n < 20; n++) { st.x += 0.12; si.update(st, 0.016); } }
        else { for (let n = 0; n < 30; n++) si.update(st, 0.016); }
        const lab = document.createElement('div'); lab.className = '__lab'; sc.add(si.object); fig.push({ si, id: ids[i] });
      }
      const cam = new T.PerspectiveCamera(30, 1500 / 760, 0.1, 100); cam.position.set(0, 2.3, (W * cols / 2) / 0.528 + 0.5); cam.lookAt(0, 1.15, 0); r.render(sc, cam);
      // labels (2D overlay)
      document.querySelectorAll('.__lab').forEach((e) => e.remove());
      fig.forEach((f, i) => { const v = new T.Vector3((f.si.object.position.x), 0, f.si.object.position.z + 0.9); v.project(cam); const d = document.createElement('div'); d.className = '__lab'; d.textContent = P.charName(f.id); d.style.cssText = `position:fixed;z-index:100000;color:#fff;font:600 13px sans-serif;transform:translateX(-50%);left:${(v.x * 0.5 + 0.5) * 1500}px;top:${(1 - (v.y * 0.5 + 0.5)) * 760}px;text-shadow:0 0 3px #000`; document.body.append(d); });
      window.__sheetState = { r, sc, cam, fig };
    }, [ids, costume, view, pose]);
    await shot(p, name, { clip: { x: 0, y: 0, width: 1500, height: 760 } });
  };
  const ids = res.ids, chunks = [0, 6, 12, 18, 24].map((i) => ids.slice(i, i + (i === 24 ? 7 : 6))), only = process.env.ONLY;
  for (const [vname, opt] of [['front', {}], ['3q', { view: '3q' }], ['attack', { pose: 'attack', view: '3q' }], ['run', { pose: 'run', view: '3q' }]]) {
    if (only && only !== vname) continue;
    for (let i = 0; i < chunks.length; i++) await sheet(chunks[i], { name: `standins_${vname}_${i + 1}`, ...opt });
  }
  if (!only) { await sheet(ids.slice(0, 6), { name: 'standins_costume2_1', costume: 2 }); await sheet(ids.slice(6, 12), { name: 'standins_costume3_2', costume: 3 }); }
  // ---- automated basic-correctness audit (src/view3d/standin_audit.js): run direction + foot sliding, strikes toward the target with the edge leading, weapon above the floor / clear of the body / on the grip
  const audit = await p.evaluate(async () => {
    const S = await import('/src/view3d/standins.js'), D = await import('/src/view3d/standin_data.js'), A = await import('/src/view3d/standin_audit.js'), T = (await import('/src/view3d/three_export.js')).THREE;
    const r = await A.runAudit(S.createStandIn, T, D.STANDINS); return { findings: r.findings, stats: { ...r.stats, run: r.stats.run } };
  });
  const byCheck = {}; for (const f of audit.findings) (byCheck[f.check] = byCheck[f.check] || []).push(f);
  console.log('audit:', audit.stats.chars, 'characters,', audit.stats.anims, 'animations,', audit.stats.frames, 'frames,', audit.findings.length, 'findings');
  for (const [k, v] of Object.entries(byCheck)) { console.log('  ' + k + ': ' + v.length); for (const f of v.slice(0, 6)) console.log('    ', f.char, f.name, f.anim, f.msg); }
  ok(audit.findings.length === 0, 'stand-in audit: no basic errors (run direction, strike direction, edge leading, floor, grip) in any character x animation');
  // audit summary image (table of characters x checks)
  await p.evaluate((a) => {
    document.querySelectorAll('#__audit').forEach((e) => e.remove()); const d = document.createElement('div'); d.id = '__audit'; d.style.cssText = 'position:fixed;left:0;top:0;width:1500px;height:760px;z-index:99999;background:#0f1530;color:#dfe6ff;font:13px monospace;padding:12px;box-sizing:border-box;overflow:hidden';
    const checks = ['run-dir', 'foot-slide', 'strike-dir', 'strike-reach', 'edge-leading', 'blade-twist', 'weapon-floor', 'weapon-body', 'offhand-grip', 'handedness', 'foot-floor'], by = {}; for (const f of a.findings) { by[f.char] = by[f.char] || {}; by[f.char][f.check] = (by[f.char][f.check] || 0) + 1; }
    const run = a.stats.run || {}; let h = '<b style="font-size:15px">Stand-in audit: ' + a.stats.chars + ' characters, ' + a.stats.anims + ' animations, ' + a.stats.frames + ' sampled frames, ' + a.findings.length + ' findings</b><table style="margin-top:8px;border-collapse:collapse"><tr><th align=left>id</th><th align=left>run slip</th>' + checks.map((c) => '<th style="padding:0 6px">' + c + '</th>').join('') + '</tr>';
    for (const id of Object.keys(run).map(Number)) { const row = by[id] || {}; h += '<tr><td>' + id + '</td><td>' + (run[id] ? Math.round(run[id].slipMedian * 100) + '%' : '') + '</td>' + checks.map((c) => '<td align=center style="padding:0 6px;color:' + (row[c] ? '#ff7a7a' : '#6fe0a0') + '">' + (row[c] || 'ok') + '</td>').join('') + '</tr>'; }
    d.innerHTML = h + '</table>'; document.body.append(d);
  }, audit);
  await shot(p, 'standins_audit_summary', { clip: { x: 0, y: 0, width: 1500, height: 760 } }); await p.evaluate(() => document.querySelectorAll('#__audit').forEach((e) => e.remove()));
  // ---- frame strips: side view (+Z, the target direction, to the right; a post marks the target), one image per animation
  const strip = async (id, anim, times, name, { run = false, cols = 6 } = {}) => {
    await p.evaluate(async ([id, anim, times, run, cols]) => {
      const S = await import('/src/view3d/standins.js'), P = await import('/src/protocol.js'), T = (await import('/src/view3d/three_export.js')).THREE;
      document.querySelectorAll('#__sheet').forEach((e) => e.remove());
      const W = 1500, H = 380, cw = W / cols, cv = document.createElement('canvas'); cv.id = '__sheet'; cv.width = W; cv.height = H; cv.style.cssText = 'position:fixed;left:0;top:0;z-index:99999'; document.body.append(cv);
      const r = new T.WebGLRenderer({ canvas: cv, antialias: true, preserveDrawingBuffer: true }); r.setSize(W, H, false); r.setScissorTest(true);
      const sc = new T.Scene(); sc.background = new T.Color(0x1a2250); sc.add(new T.HemisphereLight(0xcfdcff, 0x202850, 1.9)); const k = new T.DirectionalLight(0xfff0d0, 2.6); k.position.set(-3, 6, 3); sc.add(k);
      const floor = new T.Mesh(new T.PlaneGeometry(30, 6), new T.MeshBasicMaterial({ color: 0x2a3470 })); floor.rotation.x = -Math.PI / 2; floor.position.y = -0.005; sc.add(floor);
      const post = new T.Mesh(new T.CylinderGeometry(0.05, 0.05, 1.6, 8), new T.MeshBasicMaterial({ color: 0xff6a5a })); post.position.set(0, 0.8, 2.6); sc.add(post);
      const si = await S.createStandIn(id, 1); sc.add(si.object);
      const cam = new T.PerspectiveCamera(30, cw / H, 0.1, 100); const st = { x: 0, y: 0, z: 0, script: 1, ko: false };
      si.update(st, 1 / 60); if (anim && !run) si.play(anim); if (run) si.play('run');
      const DT = 1 / 60; let t = 0, z = 0, ci = 0; r.setClearColor(0x1a2250);
      for (let n = 0; n < 4; n++) si.update(st, DT);
      const t0 = si.act ? si.act.t : 0; const out = [];
      for (let step = 0; ci < times.length && step < 2000; step++) {
        if (run) { z += 5 * DT; st.z = z; if (step % 2 === 0) { /* keep the figure in frame: the camera follows */ } }
        si.update(st, DT); t += DT; const tt = run ? t : (si.act ? si.act.t - t0 + 0.067 : t);
        if (run ? t >= times[ci] : (si.act ? si.act.t : t) >= times[ci]) {
          si.object.position.z = 0; const cx = ci * cw; r.setViewport(cx, 0, cw, H); r.setScissor(cx, 0, cw, H);
          const zc = run ? 0 : 0.7; cam.position.set(-7.2, 1.4, zc); cam.lookAt(0, 1.0, zc); cam.aspect = cw / H; cam.updateProjectionMatrix();
          post.position.z = run ? 99 : 2.6; si.object.updateMatrixWorld(true); r.render(sc, cam); ci++;
        }
      }
      r.setScissorTest(false);
    }, [id, anim, times, run, cols]);
    await shot(p, name, { clip: { x: 0, y: 0, width: 1500, height: 380 } });
  };
  const swing = [0.1, 0.3, 0.45, 0.52, 0.58, 0.75];
  await strip(13, 'brv:0', swing, 'standins_strip_cloud_brv0'); await strip(13, 'brv:1', swing, 'standins_strip_cloud_brv1'); await strip(13, 'brv:2', swing, 'standins_strip_cloud_brv2');
  await strip(31, null, [0.1, 0.19, 0.28, 0.37, 0.46, 0.55], 'standins_strip_lightning_run', { run: true });
  // ---- in a real (mock) match: 1v1, FFA, 2v2; draw calls / triangles of the whole frame
  for (const [mode, label] of [['duel', '1v1'], ['ffa', 'ffa'], ['tag2', '2v2']]) {
    const m = await page(env, { w: 1280, h: 720 });
    await m.addInitScript(() => localStorage.setItem('dissidia-spectator-settings', JSON.stringify({ renderer: '3d', fx: 'off', camera: 'follow' })));
    await m.goto(env.url); await m.waitForSelector('.mcard');
    const hrefs = await m.$$eval('.mcard', (els) => els.map((e) => [e.getAttribute('href'), e.querySelector('.badge:nth-child(2)').textContent]));
    const want = hrefs.find((h) => h[1].toLowerCase().includes(mode === 'tag2' ? 'tag 2' : mode === 'duel' ? '1 vs 1' : 'free'));
    if (!want) { console.log('skip', label); await m.close(); continue; }
    await m.goto(env.url + want[0]); await m.waitForSelector('.stage[data-viewer="3d"]', { timeout: 90000 });
    await m.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.clock > 6, null, { timeout: 90000 });
    await m.waitForSelector('.stage[data-models="standin"]', { timeout: 60000 });
    await m.waitForFunction(() => window.__spectator.view.viewer.fighters.every((f) => f.rig), null, { timeout: 60000 });
    const info = await m.evaluate(() => { const v = window.__spectator.view.viewer; v.draw(); const i = v.renderer.info.render; return { calls: i.calls, tris: i.triangles, names: v.fighters.map((f) => f.f.charId) }; });
    console.log(label, 'frame draw calls', info.calls, 'triangles', info.tris, 'chars', info.names.join(','));
    await shot(m, 'standins_match_' + label); ok(m.errs.length === 0, label + ': no page errors ' + m.errs.join('|')); await m.context().close();
  }
  // ---- the Players podium (demo data, costumes)
  const pd = await page(env, { w: 1280, h: 900 }); await pd.goto(env.url + '#/players?demo=1'); await pd.waitForSelector('#podium[data-models="standin"]', { timeout: 60000 });
  await pd.evaluate(() => new Promise((r) => setTimeout(r, 2500))); await shot(pd, 'standins_podium', { clip: { x: 0, y: 0, width: 1280, height: 620 } }); await pd.context().close();
  ok(p.errs.length === 0, 'no page errors ' + p.errs.join('|'));
} finally { await env.stop(); }
if (fail) { console.log(fail + ' FAILED'); process.exit(1); } console.log('all ok');
