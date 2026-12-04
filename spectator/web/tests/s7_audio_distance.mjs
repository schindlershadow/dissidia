// Distance volume: nearer emitters are louder; the toggle (default on) switches it off; music / UI unaffected.   node tests/s7_audio_distance.mjs
import { start, page } from './lib2.mjs';
const env = await start(); let fail = 0;
const ok = (c, m) => { if (!c) { fail++; console.log('FAIL', m); } else console.log('ok', m); };
try {
  for (const view of ['3d', '2d']) {
    const p = await page(env, { w: 1100, h: 700 });
    await p.addInitScript((v) => { localStorage.setItem('dissidia-isobanner-never', '1'); localStorage.setItem('dissidia-spectator-settings', JSON.stringify({ renderer: v, fx: 'off' })); window.__gains = []; const cg = AudioContext.prototype.createGain;
      AudioContext.prototype.createGain = function () { const g = cg.call(this); let v0 = 1; Object.defineProperty(g.gain, 'value', { get: () => v0, set: (x) => { v0 = x; window.__gains.push(+x.toFixed(3)); } }); return g; }; }, view);
    await p.goto(env.url); await p.waitForSelector('.mcard');
    const href = await p.$eval('.mcard', (e) => e.getAttribute('href')); await p.goto(env.url + href.replace(/^\//, ''));
    await p.waitForSelector(`.stage[data-viewer="${view}"]`, { timeout: 90000 });
    await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.frames.length > 30, null, { timeout: 90000 });
    await p.click('.stage'); // a gesture unlocks audio
    const model = await p.evaluate(async () => {
      const eng = await import('/src/audio/engine.js'); const v = window.__spectator.view.viewer, n = window.__spectator.view.match.fighters.length;
      const d = [...Array(n).keys()].map((i) => v.distanceTo(i)).filter((x) => x != null); const g = d.map(eng.distanceGain);
      const mono = [0, 3, 7, 10, 20, 40, 100].map(eng.distanceGain);
      eng.setAudioPref({ distance: 0 }); const off = d.map(eng.distanceGain); eng.setAudioPref({ distance: 1 });
      return { d, g, mono, off, prefs: eng.audioPrefs() };
    });
    ok(model.mono.every((x, i) => i === 0 || x <= model.mono[i - 1]) && model.mono[0] === 1 && model.mono[model.mono.length - 1] < 0.3, `${view}: gain falls with distance: ${model.mono.join(' ')}`);
    ok(model.d.length > 1 && model.d.every((x) => x > 0), `${view}: emitter distances measured: ${model.d.map((x) => x.toFixed(1)).join(' ')}`);
    const order = model.d.map((d, i) => [d, model.g[i]]).sort((a, b) => a[0] - b[0]);
    ok(order.every((x, i) => i === 0 || x[1] <= order[i - 1][1]), `${view}: nearer = louder`);
    ok(model.off.every((x) => x === 1), `${view}: toggle off = no attenuation`);
    ok(model.prefs.distance === 1, 'on by default');
    // real playback: synthesised sounds of match events carry the distance gain
    await p.waitForFunction(() => window.__spectatorAudio && window.__spectatorAudio.dist && window.__spectatorAudio.dist.length > 3, null, { timeout: 60000 });
    const used = await p.evaluate(() => ({ dist: window.__spectatorAudio.dist.slice(), gains: window.__gains.slice(-200) }));
    ok(used.dist.every((x) => x >= 0.12 && x <= 1), `${view}: events used distance gains ${used.dist.slice(-6).join(' ')}`);
    ok(used.dist.some((g) => used.gains.includes(g)), `${view}: that gain reached the sound's gain node`);
    // the setting row exists
    await p.click('button[aria-label=Settings]'); ok(!!(await p.$('#opt-distance')) && await p.$eval('#opt-distance', (e) => e.checked), `${view}: Settings has "Distance volume", checked`);
    await p.close();
  }
} finally { await env.stop(); }
console.log(fail ? 'FAILED ' + fail : 'ALL OK'); process.exit(fail ? 1 : 0);
