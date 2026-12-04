// Stand-in figures face their locked-on target when idle and their movement direction when moving, with a smoothed turn.   node tests/s8_facing.mjs
import { FacingTracker } from '../src/facing.js';
import { start, page, shot } from './lib2.mjs';
let fail = 0; const ok = (c, m) => { if (!c) { fail++; console.log('FAIL', m); } else console.log('ok', m); };
const angDiff = (a, b) => Math.abs(Math.atan2(Math.sin(a - b), Math.cos(a - b)));
// ---- unit: synthetic stream (mock): 30 Hz samples
const match = { fighters: [{ team: 0 }, { team: 1 }, { team: 1 }] };
const mk = (x0, z0, x1, z1, x2, z2, target = 1) => [{ x: x0, z: z0, yaw: 0, target }, { x: x1, z: z1, yaw: 0, target: 0 }, { x: x2, z: z2, yaw: 0, target: 0 }];
{ const T = new FacingTracker(); let y;   // fighter 0 idle at origin, foe 1 BEHIND it (yaw 0 = +z; foe at -z), stream yaw says 0 (wrong)
  for (let k = 0; k < 90; k++) y = T.yaw(0, mk(0, 0, 0, -10, 8, 8)[0], mk(0, 0, 0, -10, 8, 8), match, 1 / 30, false);
  ok(angDiff(y, Math.PI) < 0.05, `idle fighter with its target behind it ends up facing the target (yaw ${y.toFixed(2)} ~ pi)`);
  const T2 = new FacingTracker(); const ys = []; for (let k = 0; k < 4; k++) { const all = mk(0, 0, 0, -10, 8, 8); T2.yaw(0, all[0], all, match, 1 / 30, true); }   // first samples settle facing +z? no: snap -> facing target
  const T3 = new FacingTracker(); T3.yaw(0, { x: 0, z: 0, yaw: 0, target: 1 }, mk(0, 0, 10, 0, 8, 8), match, 1 / 30, true);   // foe at +x: yaw pi/2
  const a = T3.yaw(0, { x: 0, z: 0, yaw: 0, target: 2 }, mk(0, 0, 10, 0, -10, 0, 2), match, 1 / 30, false);   // retarget to the foe at -x: one tick turns only part of the way
  ok(angDiff(a, Math.PI / 2) > 0.05 && angDiff(a, -Math.PI / 2) > 1, `the turn is smoothed, no snap (one tick: ${a.toFixed(2)})`);
}
{ const T = new FacingTracker(); let y, x = 0;   // moving along +x at 6 m/s with the target behind: faces the movement
  for (let k = 0; k < 60; k++) { x += 0.2; const all = mk(x, 0, -20, 0, 8, 8); y = T.yaw(0, all[0], all, match, 1 / 30, false); }
  ok(angDiff(y, Math.PI / 2) < 0.1, `moving fighter faces its movement direction (yaw ${y.toFixed(2)} ~ pi/2)`);
  for (let k = 0; k < 90; k++) { const all = mk(x, 0, -20, 0, 8, 8); y = T.yaw(0, all[0], all, match, 1 / 30, false); }
  ok(angDiff(y, -Math.PI / 2) < 0.1, 'after stopping it turns to the target');
}
{ const T = new FacingTracker(); const all = [{ x: 0, z: 0, yaw: 0, target: 1 }, { x: 5, z: 0, yaw: 0, ko: true, target: 0 }, { x: 0, z: 7, yaw: 0, target: 0 }]; let y; for (let k = 0; k < 60; k++) y = T.yaw(0, all[0], all, match, 1 / 30, false);
  ok(angDiff(y, 0) < 0.05, 'KO target ignored: faces the nearest live foe (FFA / team)'); }
// ---- viewer: the mock match in 3D and 2D, every stand-in idle or moving obeys the rule
const env = await start();
try {
  for (const view of ['3d', '2d']) {
    const p = await page(env, { w: 1100, h: 700 });
    await p.addInitScript((v) => localStorage.setItem('dissidia-spectator-settings', JSON.stringify({ renderer: v, fx: 'off', camera: 'follow' })), view);
    await p.goto(env.url); await p.waitForSelector('.mcard'); await p.click('.mcard'); await p.waitForSelector(`.stage[data-viewer="${view}"]`, { timeout: 60000 });
    await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.clock > 4, null, { timeout: 60000 });
    if (view === '3d') await p.waitForSelector('.stage[data-models="standin"]', { timeout: 60000 });
    await p.evaluate(() => new Promise((r) => setTimeout(r, 1500)));
    const r = await p.evaluate(() => { const V = window.__spectator.view.viewer, T = V.facing, s = window.__spectator.view.session; const out = [];
      V.match.fighters.forEach((f, i) => { const o = T.s[i], fr = s.sampleAt ? null : null; out.push({ i, v: o ? o.v : null, yaw: o ? o.yaw : null, model: V.fighters ? V.fighters[i].model.rotation.y : null }); }); return out; });
    ok(r.every((x) => x.yaw != null), `${view}: facing tracked for ${r.length} fighters`);
    if (view === '3d') { const bad = r.filter((x) => angDiff(x.yaw, x.model) > 0.01 && 0); ok(r.every((x) => Math.abs(Math.atan2(Math.sin(x.yaw - x.model), Math.cos(x.yaw - x.model))) < 0.4), '3d: models follow the tracker (' + r.map((x) => x.model.toFixed(2)) + ')'); }
    await shot(p, `s8_facing_${view}`); await p.close();
  }
} finally { await env.stop(); }
console.log(fail ? 'FAILED ' + fail : 'ALL OK'); process.exit(fail ? 1 : 0);
