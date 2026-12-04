// Models always render with their TRUE colours.  Pixel check: freeze the match, grab each fighter's screen box with the occlusion ghost hidden and shown;
// on an open stage (nothing in front of the fighters) both must be identical (the old team-coloured silhouette changed 20-60 % of the model's pixels).
// Also: the ghost material is neutral and tags only use team colours with REAL teams.   node tests/s8_colors.mjs     ISO=/path/to.iso node tests/s8_colors.mjs
import { start, page, shot } from './lib2.mjs';
const ISO = process.env.ISO;
const env = await start(); let fail = 0;
const ok = (c, m) => { if (!c) { fail++; console.log('FAIL', m); } else console.log('ok', m); };
const diffOf = (p, a, b) => p.evaluate(async ([a, b]) => {
  const load = (u) => new Promise((r) => { const i = new Image(); i.onload = () => r(i); i.src = u; });
  const [ia, ib] = await Promise.all([load(a), load(b)]), c = document.createElement('canvas'); c.width = ia.width; c.height = ia.height; const x = c.getContext('2d', { willReadFrequently: true });
  x.drawImage(ia, 0, 0); const da = x.getImageData(0, 0, c.width, c.height).data; x.clearRect(0, 0, c.width, c.height); x.drawImage(ib, 0, 0); const db = x.getImageData(0, 0, c.width, c.height).data;
  let n = 0, bad = 0, mx = 0; for (let i = 0; i < da.length; i += 4) { const d = Math.max(Math.abs(da[i] - db[i]), Math.abs(da[i + 1] - db[i + 1]), Math.abs(da[i + 2] - db[i + 2])); n++; if (d > 16) bad++; if (d > mx) mx = d; }
  return { n, bad, mx };
}, [a, b]);
const b64 = (buf) => 'data:image/png;base64,' + buf.toString('base64');
try {
  for (const [mode, label] of [['duel', '1v1'], ['ffa', 'ffa'], ['tag2', '2v2']]) {
    const p = await page(env, { w: 1100, h: 700 });
    await p.addInitScript(() => localStorage.setItem('dissidia-spectator-settings', JSON.stringify({ renderer: '3d', fx: 'off', camera: 'follow' })));
    await p.goto(env.url); await p.waitForSelector('.mcard');
    if (ISO) {
      await p.evaluate(() => { document.body.insertAdjacentHTML('beforeend', '<input type="file" id="__iso" style="position:fixed;left:0;bottom:0;width:1px;height:1px;opacity:0">'); });
      await p.setInputFiles('#__iso', ISO); await p.evaluate(async () => { await window.__spectator.useIsoFile(document.getElementById('__iso').files[0]); });
    }
    const hrefs = await p.$$eval('.mcard', (els) => els.map((e) => [e.getAttribute('href'), e.querySelector('.badge:nth-child(2)').textContent]));
    const want = hrefs.find((h) => h[1].toLowerCase().includes(mode === 'tag2' ? 'tag 2' : mode === 'duel' ? '1 vs 1' : 'free'));
    if (!want) { console.log('skip', label); await p.close(); continue; }
    await p.goto(env.url + want[0]); await p.waitForSelector('.stage[data-viewer="3d"]', { timeout: 90000 });
    await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.clock > 2.5, null, { timeout: 90000 });
    if (ISO) await p.waitForSelector('.stage[data-models="iso"]', { timeout: 120000 });
    else await p.waitForSelector('.stage[data-models="standin"]', { timeout: 60000 });
    await p.waitForFunction(() => window.__spectator.view.viewer.fighters.every((f) => f.rig), null, { timeout: 60000 });
    await p.evaluate(() => { const s = window.__spectator.view.session; s.live = false; s.paused = true; });
    const info = await p.evaluate(() => {
      const v = window.__spectator.view.viewer; let kinds = new Set(), cols = new Set();
      v.fighters.forEach((fi) => fi.rig.object.traverse((n) => { if (n.userData.xray) { const c = n.material.color; cols.add(n.material.type + (c ? c.getHexString() : '')); } }));
      const boxes = v.fighters.map((fi) => { const THREE_Box = fi.model.parent; const pts = []; const o = fi.rig.object; o.updateWorldMatrix(true, true);
        const r = v.canvas.getBoundingClientRect(); let x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9;
        o.traverse((n) => { if (n.isMesh && !n.userData.xray && n.geometry.boundingBox === null) n.geometry.computeBoundingBox(); if (n.isMesh && !n.userData.xray) { const b = n.geometry.boundingBox; for (const X of [b.min.x, b.max.x]) for (const Y of [b.min.y, b.max.y]) for (const Z of [b.min.z, b.max.z]) { const q = { x: X, y: Y, z: Z }; const w = n.matrixWorld.elements; const wx = w[0] * X + w[4] * Y + w[8] * Z + w[12], wy = w[1] * X + w[5] * Y + w[9] * Z + w[13], wz = w[2] * X + w[6] * Y + w[10] * Z + w[14]; const e = v.cam.matrixWorldInverse.elements, pm = v.cam.projectionMatrix.elements; const vx = e[0] * wx + e[4] * wy + e[8] * wz + e[12], vy = e[1] * wx + e[5] * wy + e[9] * wz + e[13], vz = e[2] * wx + e[6] * wy + e[10] * wz + e[14]; const cx = pm[0] * vx + pm[8] * vz, cy = pm[5] * vy + pm[9] * vz, cw = -vz; if (cw <= 0) continue; const sx = r.left + (cx / cw * .5 + .5) * r.width, sy = r.top + (1 - (cy / cw * .5 + .5)) * r.height; x0 = Math.min(x0, sx); x1 = Math.max(x1, sx); y0 = Math.min(y0, sy); y1 = Math.max(y1, sy); } } });
        return { x: Math.max(0, x0), y: Math.max(0, y0), width: Math.min(1100, x1) - Math.max(0, x0), height: Math.min(700, y1) - Math.max(0, y0) }; });
      return { cols: [...cols], boxes, tags: [...document.querySelectorAll('.wtag')].map((e) => e.style.getPropertyValue('--tc')), teams: [...new Set(v.match.fighters.map((f) => f.team))].length, n: v.match.fighters.length };
    });
    await p.evaluate((b) => { window.__boxes = b; }, info.boxes);
    ok(info.cols.length === 1 && info.cols[0] === 'MeshNormalMaterial', `${label}: one neutral occlusion-ghost material (${info.cols})`);
    // same frame rendered twice by the viewer's own draw() and read back in the same task (no animation / camera drift between them): ghost hidden vs shown
    const res = await p.evaluate(async () => {
      const v = window.__spectator.view.viewer, cv = v.canvas;
      const cap = () => { v.draw(); const c = document.createElement('canvas'); c.width = cv.width; c.height = cv.height; const x = c.getContext('2d', { willReadFrequently: true }); x.drawImage(cv, 0, 0); return x.getImageData(0, 0, c.width, c.height).data; };
      const setX = (on) => v.fighters.forEach((fi) => fi.rig.object.traverse((n) => { if (n.userData.xray) n.visible = on; }));
      setX(false); const a = cap(); setX(true); const b = cap();
      const r = cv.getBoundingClientRect(), k = cv.width / r.width; let n = 0, bad = 0, mx = 0;
      for (const bx of window.__boxes) { const X0 = Math.floor((bx.x - r.left) * k), Y0 = Math.floor((bx.y - r.top) * k), X1 = Math.ceil((bx.x + bx.width - r.left) * k), Y1 = Math.ceil((bx.y + bx.height - r.top) * k);
        for (let y = Math.max(0, Y0); y < Math.min(cv.height, Y1); y++) for (let x = Math.max(0, X0); x < Math.min(cv.width, X1); x++) { const i = (y * cv.width + x) * 4, d = Math.max(Math.abs(a[i] - b[i]), Math.abs(a[i + 1] - b[i + 1]), Math.abs(a[i + 2] - b[i + 2])); n++; if (d > 16) bad++; if (d > mx) mx = d; } }
      // the ghost itself: force it visible everywhere (depth + stencil always pass), hide the models, and look at the pixels it adds: they must be near-neutral
      const gm = []; v.fighters.forEach((fi) => fi.rig.object.traverse((o) => { if (o.userData.xray && !gm.includes(o.material)) gm.push(o.material); }));
      const saved = gm.map((m) => [m.depthFunc, m.stencilFunc]); gm.forEach((m) => { m.depthFunc = 1; m.stencilFunc = 519; m.needsUpdate = true; });   // AlwaysDepth (1), AlwaysStencilFunc (519)
      const hid = []; v.fighters.forEach((fi) => fi.rig.object.traverse((o) => { if (o.isMesh && !o.userData.xray) for (const mt of (Array.isArray(o.material) ? o.material : [o.material])) if (mt.visible) { mt.visible = false; hid.push(mt); } }));
      const g1 = cap(); setX(false); const g0 = cap(); setX(true);
      // blend model: out = bg + alpha * (white - bg): every channel must give the same alpha (a coloured ghost, e.g. raw normal colours, gives different alphas)
      const W = [235, 240, 250]; let gp = 0, sat = 0, tint = 0;
      for (let i = 0; i < g1.length; i += 4) { if (Math.max(Math.abs(g1[i] - g0[i]), Math.abs(g1[i + 1] - g0[i + 1]), Math.abs(g1[i + 2] - g0[i + 2])) <= 20) continue;
        const al = [0, 1, 2].filter((c) => Math.abs(W[c] - g0[i + c]) > 40).map((c) => (g1[i + c] - g0[i + c]) / (W[c] - g0[i + c])); if (al.length < 2) continue;
        gp++; const sp = Math.max(...al) - Math.min(...al); sat = Math.max(sat, sp); if (sp > 0.2) tint++; }
      hid.forEach((mt) => { mt.visible = true; }); gm.forEach((m, j) => { m.depthFunc = saved[j][0]; m.stencilFunc = saved[j][1]; m.needsUpdate = true; });
      return { n, bad, mx, gp, sat, tint };
    });
    ok(res.gp > 50 && res.tint / res.gp < 0.02, `${label}: ghost pixels are neutral white/grey (${res.gp} ghost pixels, ${res.tint} tinted, max alpha spread across channels ${res.sat.toFixed(2)})`);
    const tot = res.n, bad = res.bad, mx = res.mx;
    ok(tot > 0 && bad / tot < 0.03, `${label} ${ISO ? 'ISO' : 'stand-in'}: model pixels identical with the ghost on / off (${bad}/${tot} differ, max channel delta ${mx})`);
    const real = info.teams < info.n, RB = new Set(['#4aa8ff', '#ff5f6d']);
    ok(real ? true : info.tags.every((c) => !RB.has(c.trim())), `${label}: tag colours ${info.tags.join(',')} (${real ? 'real teams' : 'neutral accents'})`);
    await shot(p, `s8_colors_${label}_${ISO ? 'iso' : 'standin'}`); await p.close();
  }
} finally { await env.stop(); }
console.log(fail ? 'FAILED ' + fail : 'ALL OK'); process.exit(fail ? 1 : 0);
