// LOCAL ONLY (needs YOUR OWN ISO, read-only, in memory): contact sheets of every real model with ALL its parts drawn (before) next to the weapon set the viewer now draws at rest (after),
// optionally at a given script / motion time, so the rest weapons can be checked by eye. PNGs go to shots/ (git-ignored); never commit or ship them.
//   ISO=/path/to/Dissidia-012.iso node tests/iso_weapon_sheet.mjs      (ONLY=31,13  COSTUME=1  SCRIPT=10070 MT=20  EX=1  PER=8)
import { start, page, shot } from './lib2.mjs';
const ISO = process.env.ISO; if (!ISO) { console.error('Set ISO=...'); process.exit(2); }
const env = await start();
try {
  const p = await page(env, { w: 1600, h: 800 });
  await p.goto(env.url + '#/'); await p.waitForSelector('.mcard', { timeout: 30000 });
  await p.evaluate(() => { document.body.insertAdjacentHTML('beforeend', '<input type="file" id="__iso" style="position:fixed;left:0;bottom:0;width:1px;height:1px;opacity:0">'); });
  await p.setInputFiles('#__iso', ISO);
  await p.evaluate(async () => { await window.__spectator.useIsoFile(document.getElementById('__iso').files[0]); });
  const all = await p.evaluate(async () => Object.keys((await import('/src/protocol.js')).CHARS).map(Number));
  const ids = process.env.ONLY ? process.env.ONLY.split(',').map(Number) : all, per = +(process.env.PER || 8), costume = +(process.env.COSTUME || 1);
  const st = { script: +(process.env.SCRIPT || 1), motion: -1, mt: +(process.env.MT || 0), exMode: !!process.env.EX };
  if (process.env.PARTS) for (const id of ids) {   // one sheet per fighter: the body with each weapon part alone
    const info = await p.evaluate(async ([id, costume, st]) => {
      const R = await import('/src/iso/rigs.js'), T = (await import('/src/view3d/three_export.js')).THREE, Pr = await import('/src/protocol.js');
      document.querySelectorAll('#__sheet,.__lab').forEach((e) => e.remove()); if (!R.rigAvailable(id, costume)) return null;
      const rig = await R.createIsoRig(id, costume); rig.pose(st); const pm = rig.view.partMeshes, parts = rig.rest.parts, n = parts.length + 1, cols = Math.min(6, n), rows = Math.ceil(n / cols);
      const W = 1600, H = Math.max(300, 320 * rows), cw = W / cols, ch = H / rows, cv = document.createElement('canvas'); cv.id = '__sheet'; cv.width = W; cv.height = H; cv.style.cssText = 'position:fixed;left:0;top:0;z-index:99999'; document.body.append(cv);
      const r = new T.WebGLRenderer({ canvas: cv, antialias: true, preserveDrawingBuffer: true }); r.setPixelRatio(1); r.setSize(W, H, false); r.setClearColor(0x1a2250); r.setScissorTest(true);
      const sc = new T.Scene(); sc.add(new T.HemisphereLight(0xffffff, 0x404060, 2.2)); sc.add(rig.object);
      const restShown = parts.filter((q) => pm[q.pi].mesh.visible).map((q) => q.name);
      const bodyBox = new T.Box3().setFromObject(pm[0].mesh), c = bodyBox.getCenter(new T.Vector3()), hh = Math.max(bodyBox.getSize(new T.Vector3()).y * 0.62, 0.5);
      for (let k = 0; k < n; k++) {
        parts.forEach((q, j) => { pm[q.pi].mesh.visible = k === 0 ? restShown.includes(q.name) : j === k - 1; });
        const x = (k % cols) * cw, y = H - (Math.floor(k / cols) + 1) * ch; r.setViewport(x, y, cw, ch); r.setScissor(x, y, cw, ch);
        const cam = new T.OrthographicCamera(-hh * cw / ch, hh * cw / ch, hh, -hh, 0.1, 1000); cam.position.set(c.x + 40, c.y + 8, c.z + 70); cam.lookAt(c); r.render(sc, cam);
        const d = document.createElement('div'); d.className = '__lab'; d.textContent = k === 0 ? 'rest: ' + (restShown.join(',') || 'body') : parts[k - 1].name; d.style.cssText = `position:fixed;left:${x + 6}px;top:${H - y - ch + 4}px;color:#fff;font:15px monospace;z-index:100000;text-shadow:0 0 3px #000`; document.body.append(d);
      }
      return { H };
    }, [id, costume, st]);
    if (!info) continue; await p.setViewportSize({ width: 1600, height: info.H });
    await shot(p, `parts_${id}`, { clip: { x: 0, y: 0, width: 1600, height: info.H } });
  }
  else for (let i = 0; i < ids.length; i += per) {
    const chunk = ids.slice(i, i + per);
    const info = await p.evaluate(async ([chunk, costume, st]) => {
      const R = await import('/src/iso/rigs.js'), T = (await import('/src/view3d/three_export.js')).THREE, Pr = await import('/src/protocol.js');
      document.querySelectorAll('#__sheet,.__lab').forEach((e) => e.remove());
      const W = 1600, H = 800, cv = document.createElement('canvas'); cv.id = '__sheet'; cv.width = W; cv.height = H; cv.style.cssText = 'position:fixed;left:0;top:0;z-index:99999'; document.body.append(cv);
      const r = new T.WebGLRenderer({ canvas: cv, antialias: true, preserveDrawingBuffer: true }); r.setPixelRatio(1); r.setSize(W, H, false); r.setClearColor(0x1a2250); r.setScissorTest(true);
      const sc = new T.Scene(); sc.add(new T.HemisphereLight(0xffffff, 0x404060, 2.2));
      const cols = 4, rows = Math.ceil(chunk.length * 2 / cols / 1), cw = W / cols, ch = H / Math.ceil(chunk.length * 2 / cols), out = [];
      let cell = 0;
      for (const id of chunk) {
        let rig = null; try { if (R.rigAvailable(id, costume)) rig = await R.createIsoRig(id, costume); } catch (e) { /* none */ }
        const rec = { id, name: Pr.charName(id), parts: [], shown: [] };
        for (const mode of ['before', 'after']) {
          const x = (cell % cols) * cw, y = H - (Math.floor(cell / cols) + 1) * ch; cell++;
          r.setViewport(x, y, cw, ch); r.setScissor(x, y, cw, ch);
          const d = document.createElement('div'); d.className = '__lab'; d.style.cssText = `position:fixed;left:${x + 6}px;top:${H - y - ch + 4}px;color:#fff;font:14px monospace;z-index:100000;text-shadow:0 0 3px #000`;
          if (!rig) { d.textContent = rec.name + ' (no model)'; document.body.append(d); continue; }
          sc.add(rig.object); rig.pose(st);
          const pm = rig.view.partMeshes, names = rig.rest.parts.map((q) => q.name); rec.parts = names;
          if (mode === 'before') rig.rest.parts.forEach((q) => { pm[q.pi].mesh.visible = true; });
          else rec.shown = rig.rest.parts.filter((q) => pm[q.pi].mesh.visible).map((q) => q.name);
          rig.object.updateMatrixWorld(true); const box = new T.Box3(); pm.forEach((m) => { if (m && m.mesh.visible) box.union(new T.Box3().setFromObject(m.mesh)); });
          const bodyBox = new T.Box3().setFromObject(pm[0].mesh), c = bodyBox.getCenter(new T.Vector3()), hh = Math.max(bodyBox.getSize(new T.Vector3()).y * 0.62, 0.5);
          const cam = new T.OrthographicCamera(-hh * cw / ch, hh * cw / ch, hh, -hh, 0.1, 1000); cam.position.set(c.x + 40, c.y + 8, c.z + 70); cam.lookAt(c);
          r.render(sc, cam); sc.remove(rig.object);
          d.textContent = rec.name + ' ' + mode + (mode === 'after' ? ': ' + (rec.shown.join(',') || '(body only)') : ' (' + names.length + ' parts)'); document.body.append(d);
        }
        out.push(rec);
      }
      return out;
    }, [chunk, costume, st]);
    console.log(info.map((o) => `${o.id} ${o.name}: parts ${o.parts.length}, drawn at rest: ${o.shown.join(',') || '-'}`).join('\n'));
    await shot(p, `weapons_${st.script}_${st.mt}_c${costume}_${chunk.join('-')}`, { clip: { x: 0, y: 0, width: 1600, height: 800 } });
  }
  console.log(p.errs.slice(0, 5));
} finally { await env.stop(); }
