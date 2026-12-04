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
