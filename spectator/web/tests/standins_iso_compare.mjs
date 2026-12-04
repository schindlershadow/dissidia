// LOCAL ONLY reference sheets: each real model from YOUR OWN ISO (read-only, in memory) next to its original stand-in, so the stand-in rows can be tuned by eye.
// The PNGs contain disc renders: they go to shots/ (git-ignored) and must never be committed or shipped.
//   ISO=/path/to/Dissidia-012.iso node tests/standins_iso_compare.mjs            (ONLY=13,14 for a subset; COSTUME=2; POSE=idle|attack; PER=4 pairs per sheet)
import { start, page, shot } from './lib2.mjs';
const ISO = process.env.ISO; if (!ISO) { console.error('Set ISO=...'); process.exit(2); }
const env = await start();
try {
  const p = await page(env, { w: 1600, h: 900 });
  await p.goto(env.url + '#/'); await p.waitForSelector('.mcard', { timeout: 30000 });
  await p.evaluate(() => { document.body.insertAdjacentHTML('beforeend', '<input type="file" id="__iso" style="position:fixed;left:0;bottom:0;width:1px;height:1px;opacity:0">'); });
  await p.setInputFiles('#__iso', ISO);
  await p.evaluate(async () => { await window.__spectator.useIsoFile(document.getElementById('__iso').files[0]); });
  const P = await p.evaluate(async () => Object.keys((await import('/src/protocol.js')).CHARS).map(Number));
  const ids = process.env.ONLY ? process.env.ONLY.split(',').map(Number) : P, per = +(process.env.PER || 4), costume = +(process.env.COSTUME || 1), pose = process.env.POSE || 'idle';
  for (let i = 0; i < ids.length; i += per) {
    const chunk = ids.slice(i, i + per);
    const info = await p.evaluate(async ([chunk, costume, pose]) => {
      const S = await import('/src/view3d/standins.js'), Pr = await import('/src/protocol.js'), T = (await import('/src/view3d/three_export.js')).THREE, R = await import('/src/iso/rigs.js');
      const { isoHas, isoGet } = await import('/src/iso/isofs.js'), G = await import('/src/iso/gmo.js');
      document.querySelectorAll('#__sheet,.__lab').forEach((e) => e.remove());
      const W = 1600, H = 900, cv = document.createElement('canvas'); cv.id = '__sheet'; cv.width = W; cv.height = H; cv.style.cssText = 'position:fixed;left:0;top:0;z-index:99999'; document.body.append(cv);
      const r = new T.WebGLRenderer({ canvas: cv, antialias: true }); r.setSize(W, H, false); r.setClearColor(0x1a2250);
      const sc = new T.Scene(); sc.add(new T.HemisphereLight(0xcfdcff, 0x202850, 1.9)); const k = new T.DirectionalLight(0xfff0d0, 2.6); k.position.set(3, 6, 6); sc.add(k); const rim = new T.DirectionalLight(0x8fd8ff, 1.2); rim.position.set(-4, 3, -5); sc.add(rim);
      const cols = chunk.length * 2, CW = 1.3, rowsY = [2.9, 0], out = [];
      const put = (obj, col, row, rotY) => { const o = new T.Group(); o.add(obj); o.position.set((col - (cols - 1) / 2) * CW, rowsY[row], 0); o.rotation.y = rotY; sc.add(o); return o; };
      for (let j = 0; j < chunk.length; j++) {
        const id = chunk[j], code = Pr.charCode(id) || (id === 33 ? 'sev120' : '');
        let rigs = [null, null], note = '';
        for (let row = 0; row < 2; row++) {
          try {
            let rig = null;
            if (R.rigAvailable(id, costume)) rig = await R.createIsoRig(id, costume);
            else for (const n of [`obj/p_${code}_a.gmo`, `obj/p_${code}_1p.gmo`]) if (isoHas(n)) { const g = G.parseGMO(await isoGet(n)); rig = new R.IsoRig({ gmo: g, map: new Map() }); note = n.split('/')[1]; break; }
            if (rig) { const st = { script: pose === 'attack' ? 10005 : 1, motion: -1, mt: pose === 'attack' ? 8 : 0 }; rig.pose(st); put(rig.object, j * 2, row, row ? -0.7 : 0); rigs[row] = rig; }
          } catch (e) { note = 'ERR ' + e.message; }
          const si = await S.createStandIn(id, costume), st = { x: 0, y: 0, z: 0, script: 1, ko: false };
          if (pose === 'attack') { si.update(st, 0.016); st.script = 10005; for (let n = 0; n < 12; n++) si.update(st, 0.016); } else for (let n = 0; n < 30; n++) si.update(st, 0.016);
          put(si.object, j * 2 + 1, row, row ? -0.7 : 0);
        }
        out.push({ id, name: Pr.charName(id), note, h: rigs[0] ? +rigs[0].height.toFixed(2) : null });
      }
      const hh = 3.0, cam = new T.OrthographicCamera(-hh * W / H, hh * W / H, hh, -hh, 0.1, 100); cam.position.set(0, 2.55, 20); cam.lookAt(0, 2.55, 0);
      r.render(sc, cam);
      out.forEach((o, j) => { const v = new T.Vector3(((j * 2 + 0.5) - (cols - 1) / 2) * CW, -0.25, 0).project(cam); const d = document.createElement('div'); d.className = '__lab'; d.textContent = o.name + ' (real | stand-in)'; d.style.cssText = `position:fixed;z-index:100000;color:#fff;font:600 14px sans-serif;transform:translateX(-50%);left:${(v.x * 0.5 + 0.5) * W}px;top:${(1 - (v.y * 0.5 + 0.5)) * H}px;text-shadow:0 0 3px #000`; document.body.append(d); });
      return out;
    }, [chunk, costume, pose]);
    console.log(JSON.stringify(info));
    await shot(p, `cmp_${pose}_c${costume}_${chunk.join('-')}`, { clip: { x: 0, y: 0, width: 1600, height: 900 } });
  }
  console.log(p.errs.slice(0, 5));
} finally { await env.stop(); }
