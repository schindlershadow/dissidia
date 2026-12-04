// Simple stage vs the real stage, one screenshot pair per stage id (oblique overview of the whole blockout; the disc render is local only, git-ignored under shots/).
//   REPLAYS="a.json b.json" (stored matches; a stage without one reuses the first replay with the stage id swapped, fighters are just markers)   ISO=<disc> (optional: also the real stage)   IDS=7,8   [GRID=1: only Simple]
//   node tests/stage_shots.mjs  -> shots/stagecmp_<id>_simple.png [, _full.png]
import fs from 'node:fs'; import os from 'node:os'; import path from 'node:path';
import { start, page, shot } from './lib2.mjs';
import { parseReplay } from '../src/protocol.js';
const reps = (process.env.REPLAYS || '').split(/\s+/).filter(Boolean); if (!reps.length) { console.error('Set REPLAYS="a.json ..."'); process.exit(2); }
const byStage = new Map(); for (const f of reps) byStage.set(parseReplay(JSON.parse(fs.readFileSync(f, 'utf8'))).match.stage, f);
const ids = process.env.IDS ? process.env.IDS.split(',').map(Number) : [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 15, 16, 17, 18, 19, 20, 21];
const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'stageshots-')), env = await start();
try {
  for (const id of ids) {
    let f = byStage.get(id); if (!f) { const j = JSON.parse(fs.readFileSync(reps[0], 'utf8')); j.match.stage = id; j.match.stage_id = id; f = path.join(tmp, `s${id}.json`); fs.writeFileSync(f, JSON.stringify(j)); }
    const bo = JSON.parse(fs.readFileSync(new URL(`../public/stages/${id}.json`, import.meta.url), 'utf8')), [x0, z0, x1, z1] = bo.bounds, cx = (x0 + x1) / 2, cz = (z0 + z1) / 2, R = Math.max(x1 - x0, z1 - z0) / 2 + 8;
    const ys = bo.levels.map((l) => l.y), lo = Math.min(...ys.filter((y) => y > bo.base - 45)), hi = Math.max(...ys), cy = (lo + hi) / 2 - bo.base, span = Math.max(R, (hi - lo) * .7);
    const p = await page(env, { w: 1280, h: 800 });
    await p.addInitScript(() => { localStorage.setItem('dissidia-spectator-settings', JSON.stringify({ renderer: '3d', fx: 'off', stageDetail: 'simple' })); sessionStorage.setItem('dissidia-spectator-settings-camera', 'free'); });
    await p.goto(env.url); await p.waitForSelector('#replay-file', { state: 'attached' }); await p.setInputFiles('#replay-file', f);
    await p.waitForSelector('.stage[data-viewer="3d"]', { timeout: 120000 }); await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.frames.length > 100, null, { timeout: 120000 });
    await p.waitForFunction(() => document.querySelector('.stage').dataset.detail === 'simple');
    const aim = async () => p.evaluate(([cx, cy, cz, span]) => { const v = window.__spectator.view; v.session.paused = true; v.syncPlay(); v.session.seek(v.session.duration * .3); const vw = v.viewer; vw.setCamera('free'); vw.cam.position.set(cx + span * .35, cy + span * 1.05, cz + span * 1.25); vw.controls.target.set(cx, cy, cz); vw.controls.update(); return new Promise((r) => setTimeout(r, 1500)); }, [cx, cy, cz, span]);
    await aim(); const calls = await p.evaluate(() => window.__spectator.view.viewer.renderer.info.render.calls); console.log('stage', id, 'simple draw calls', calls);
    await shot(p, `stagecmp_${id}_simple`);
    if (process.env.ISO && !process.env.GRID) {
      await p.evaluate(() => { document.body.insertAdjacentHTML('beforeend', '<input type="file" id="__iso" style="position:fixed;left:0;bottom:0;width:1px;height:1px;opacity:0">'); }); await p.setInputFiles('#__iso', process.env.ISO);
      await p.evaluate(async () => { await window.__spectator.useIsoFile(document.getElementById('__iso').files[0]); });
      await p.evaluate(() => { const el = document.querySelector('select[aria-label=stageDetail]'); el.value = 'full'; el.dispatchEvent(new Event('change')); });
      await p.waitForFunction(() => ['on', 'failed'].includes(document.querySelector('.stage').dataset.realstage), null, { timeout: 240000 });
      await aim(); await shot(p, `stagecmp_${id}_full`);
    }
    if (p.errs.length) console.log('errors', p.errs.slice(0, 3));
    await p.context().close();
  }
} finally { await env.stop(); fs.rmSync(tmp, { recursive: true, force: true }); }
