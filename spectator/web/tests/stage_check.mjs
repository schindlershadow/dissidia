// Real stage checks. Always: without an ISO the generated arena + blockout slabs stay. With ISO=<your disc image> (read-only, test-only file input) and REPLAY=<replay.json>: the stage loads with a progress bar,
// draw calls stay inside a budget on a phone-size viewport (full and simple), the blockout slabs / arena are hidden, fighters stand on the real floor, the "Stage detail" setting switches the look.
import { start, page } from './lib2.mjs';
const env = await start(); let fails = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) fails++; };
const ISO = process.env.ISO, REPLAY = process.env.REPLAY, MOCK = `http://127.0.0.1:${env.mockPort}`;
try {
  { // no ISO: arena and blockout stay
    const m = (await (await fetch(MOCK + '/api/matches?limit=1')).json()).matches[0], p = await page(env);
    await p.addInitScript(() => localStorage.setItem('dissidia-spectator-settings', JSON.stringify({ renderer: '3d', fx: 'off' })));
    await p.goto(env.url + '#/match/' + m.id); await p.waitForSelector('.stage[data-viewer="3d"]', { timeout: 60000 });
    await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.viewer && window.__spectator.view.session.frames.length > 10, null, { timeout: 60000 });
    const r = await p.evaluate(() => { const v = window.__spectator.view.viewer; return { st: document.querySelector('.stage').dataset.realstage, arena: v.arena.group.visible, real: !!v.real, bar: !!document.querySelector('.stage-load') }; });
    ok(r.st === 'off' && r.arena && !r.real && !r.bar, 'no ISO: generated arena kept, no stage load (' + JSON.stringify(r) + ')');
    await p.context().close();
  }
  if (ISO && REPLAY) {
    for (const detail of ['full', 'simple']) {
      const p = await page(env, { w: 390, h: 844, mobile: true });
      await p.addInitScript((s) => localStorage.setItem('dissidia-spectator-settings', JSON.stringify(s)), { fx: 'off', renderer: '3d', stageDetail: detail });
      await p.goto(env.url); await p.waitForSelector('#replay-file', { state: 'attached' }); await p.setInputFiles('#replay-file', REPLAY);
      await p.waitForSelector('.stage[data-viewer="3d"]', { timeout: 120000 });
      await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.frames.length > 100, null, { timeout: 120000 });
      await p.evaluate(() => { document.body.insertAdjacentHTML('beforeend', '<input type="file" id="__iso" style="position:fixed;left:0;bottom:0;width:1px;height:1px;opacity:0">'); });
      await p.setInputFiles('#__iso', ISO);
      await p.evaluate(async () => { await window.__spectator.useIsoFile(document.getElementById('__iso').files[0]); });
      await p.waitForFunction(() => document.querySelector('.stage').dataset.realstage === 'on' && document.querySelector('.stage').dataset.models === 'iso', null, { timeout: 180000 });
      const dur = await p.evaluate(() => { const v = window.__spectator.view; v.session.paused = true; v.syncPlay(); return v.session.duration; });
      let maxCalls = 0, stageCalls = 0, feet = [], n = 0;
      for (const k of [0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9]) {
        await p.evaluate((t) => window.__spectator.view.session.seek(t), dur * k); await p.evaluate(() => new Promise((r) => setTimeout(r, 500)));
        const r = await p.evaluate(() => {
          const v = window.__spectator.view.viewer, s = v.session.sample(), g = v.groundSample(s, 0.016), out = [];
          g.fighters.forEach((f, i) => { if (f.out || f.air || f.down || f.ko || !f.onLevel) return; const fl = v.real.floorBelow(f.x, f.z, f.y + v.bo.baseY); if (fl != null) out.push(+(f.y + v.bo.baseY - fl).toFixed(2)); });
          return { calls: v.renderer.info.render.calls, stage: v.real.calls, feet: out, platforms: v.platforms ? v.platforms.visible : null, arena: v.arena.group.visible };
        });
        maxCalls = Math.max(maxCalls, r.calls); stageCalls = r.stage; feet.push(...r.feet); n++;
        if (k === 0.1) ok(r.platforms === false && r.arena === false, `${detail}: blockout slabs and generated arena hidden once the real stage is on`);
      }
      const nums = feet.filter((d) => typeof d === 'number'), on = nums.filter((d) => Math.abs(d) <= 0.35).length, minFeet = Math.min(...nums, 0);
      console.log(`  ${detail}: stage draw calls ${stageCalls}, total max ${maxCalls} (phone viewport), samples over a level ${nums.length}, on the real floor (<= 0.35 m) ${on}, lowest feet-to-floor ${minFeet} (jumping fighters read high)`);
      ok(stageCalls <= 40 && maxCalls <= 220, `${detail}: draw-call budget on a phone viewport (stage <= 40, whole scene <= 220)`);
      ok(nums.length > 0 && minFeet >= -0.6 && on / nums.length >= 0.2, `${detail}: fighters stand ON the real floor (none sunk below it, >= 20% of samples within 0.35 m of it)`);
      await p.context().close();
    }
  } else console.log('SKIP real stage checks (set ISO and REPLAY)');
} finally { await env.stop(); }
process.exit(fails ? 1 : 0);
