// The victory scene in the page: keys and buttons, the free camera, a live match whose result comes late or never, the music, and (ISO=) a disc picked again.   node tests/s27_victory_scene.mjs
import fs from 'node:fs'; import os from 'node:os'; import path from 'node:path';
import { start } from './lib.mjs'; import { openReplay, wait } from './lib3.mjs';
const env = await start(); let bad = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) bad++; };
const api = async (q) => (await fetch(`http://127.0.0.1:${env.mockPort}${q}`)).json();
const id = (await api('/api/matches?limit=50')).matches.find((m) => m.fighters.length === 2).id, file = path.join(fs.mkdtempSync(path.join(os.tmpdir(), 's27_')), 'm.replay.json');
fs.writeFileSync(file, JSON.stringify(await api(`/api/matches/${id}/replay`)));
/** a decided 1v1 of our own at the end of the recording; the scene is on afterwards */
const scene = (p, o = {}) => p.evaluate(async (o) => {
  const v = window.__spectator.view, s = v.session, last = s.frames[s.frames.length - 1]; if (v.endEl) { v.endEl.remove(); v.endEl = null; }
  last.fighters.forEach((f, i) => { f.out = false; f.ko = i === 1; f.hp = i ? 0 : 500; }); s.decided = { t: last.t, end: last.t, ko: last.t, winner: v.match.fighters[0].team, by: 0 };
  v.mode = o.live ? 'live' : 'replay'; v.noResult = false; v.match.result = o.live ? null : { winner: v.match.fighters[0].team, stats: [] }; v.resultShown = false; s.paused = true; s.seek(last.t); s.ended = true; if (o.free) { v.viewer.controls.target.set(300, 0, 300); v.viewer.cam.position.set(310, 5, 310); }
  v.showEnd(); await new Promise((r) => setTimeout(r, 700)); return !!v.endVictory;
}, o);
const st = (p) => p.evaluate(() => { const v = window.__spectator.view, q = v.viewer, n = q.tmp.set(q.fighters[0].group.position.x, q.fighters[0].group.position.y + 1, q.fighters[0].group.position.z).project(q.cam); return { on: !!v.endVictory, end: !!document.querySelector('.stage .end, .stage [class*="end-"]'), t: v.session.clock, dur: v.session.duration, paused: v.session.paused, x: n.x, y: n.y, z: n.z, text: v.endEl ? v.endEl.textContent : '' }; });
try {
  const p = await openReplay(env, { replay: file, cam: 'follow' }); let q;
  ok(await scene(p), 'the scene starts'); await p.keyboard.press(' '); await wait(p, 300); q = await st(p); ok(!q.on && q.text && q.t > q.dur - 0.5 && q.paused, 'Space goes on to the result and does not start the replay again');
  ok(await scene(p), 'again'); await p.evaluate(() => document.querySelector('.cambar button').click()); await wait(p, 200); ok((await st(p)).on, 'a camera button leaves the scene on');
  await p.evaluate(() => window.__spectator.view.stage.querySelector('canvas.view').click()); await wait(p, 200); ok(!(await st(p)).on, 'a click on the picture ends it');
  // live, the result comes late or not at all
  await scene(p, { live: true }); await p.keyboard.press('Enter'); await wait(p, 200); const before = (await st(p)).text;
  await p.evaluate(() => { const v = window.__spectator.view; v.gotResult({ winner: v.match.fighters[0].team, stats: [] }, false); }); await wait(p, 200); const after = (await st(p)).text; ok(before && after && before !== after && await p.evaluate(() => document.querySelectorAll('.stage > .' + window.__spectator.view.endEl.className.split(' ')[0]).length) === 1, 'a result that comes after the end screen is put into it');
  await scene(p, { live: true }); await p.evaluate(() => window.__spectator.view.gotResult(null, true)); const off = await p.waitForFunction(() => !window.__spectator.view.endVictory, null, { timeout: 25000 }).then(() => true, () => false); ok(off, 'no result will come: the scene ends by itself');
  // music
  await scene(p, { live: true }); const m = await p.evaluate(async () => { const a = window.__spectator.view.audio; let n = 0; const b = a.startBgm; a.startBgm = () => { n++; }; a.musicSync(true); a.resync(); const r = { n, ambient: !!a.ambient, scene: a.scene }; a.startBgm = b; return r; }); ok(m.scene && !m.n && !m.ambient, 'no battle music starts during the scene'); await p.keyboard.press('Enter');
  // the free camera looks elsewhere: the scene has the game's shot, afterwards the viewer's own is back
  await p.evaluate(() => window.__spectator.view.setCam('free')); await scene(p, { free: true }); q = await st(p); ok(Math.abs(q.x) < .8 && Math.abs(q.y) < .9 && q.z < 1, `free camera: the winner is in the picture (${q.x.toFixed(2)}, ${q.y.toFixed(2)})`);
  await p.keyboard.press('Enter'); await wait(p, 300); const c = await p.evaluate(() => { const v = window.__spectator.view.viewer; return [v.cam.position.x, v.controls.target.x, v.controls.enabled]; }); ok(Math.abs(c[0] - 310) < 2 && Math.abs(c[1] - 300) < 2 && c[2], 'and gets its own place back: ' + c);
  // an intro close-up's picture shift does not stay on in a burst
  ok(await p.evaluate(() => { const v = window.__spectator.view.viewer; v.cam.setViewOffset(100, 100, 0, 20, 100, 100); try { v.burstCamera({ fighters: [] }, 0); } catch { /* (no burst is on: only the start of it matters) */ } return !v.cam.view.enabled; }), 'the picture shift of a close-up is taken back in a burst');
  if (process.env.ISO) {   // a stage that was read from a saved copy without the layout files, then the same disc is picked
    const { loadIso } = await import('./lib3.mjs'); await loadIso(p, process.env.ISO); const had = await p.evaluate(() => { const v = window.__spectator.view.viewer; v.real.layout = null; v.real.old = true; return !!v.real; });
    await loadIso(p, process.env.ISO); await p.waitForFunction(() => { const r = window.__spectator.view.viewer.real; return r && !r.old; }, null, { timeout: 60000 }).catch(() => {}); ok(had && await p.evaluate(() => { const r = window.__spectator.view.viewer.real; return !!r && !r.old && !!r.layout; }), 'the disc picked again: the stage is read again, with its layout');
  }
  ok(!(p.errs || []).length, 'no page errors ' + (p.errs || []).join(' | '));
} finally { await env.stop?.(); }
console.log(bad ? bad + ' FAILED' : 'ALL OK'); process.exit(bad ? 1 : 0);
