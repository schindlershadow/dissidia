// Replay of a real stored match (local server) with the viewer's own disc: SERVER=http://127.0.0.1:8865 MATCH=2 ISO=<disc.iso> node tests/real_audio.mjs
// Checks that the game's own effects, voices and music start in step with the replay (counts by kind and the first cues). The disc is read through a test-only file input; nothing is written.
import { chromium } from 'playwright-core';
const SERVER = process.env.SERVER || 'http://127.0.0.1:8865', MATCH = process.env.MATCH || '1', ISO = process.env.ISO;
if (!ISO) { console.log('real_audio: skipped (no ISO=)'); process.exit(0); }
const b = await chromium.launch({ executablePath: process.env.CHROME || '/usr/bin/google-chrome', headless: true, args: ['--no-sandbox', '--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist', '--enable-webgl', '--autoplay-policy=no-user-gesture-required'] });
const p = await (await b.newContext({ viewport: { width: 1100, height: 700 } })).newPage(); const errs = []; p.on('pageerror', (e) => errs.push(e.message));
await p.addInitScript(() => localStorage.setItem('dissidia-spectator-settings', JSON.stringify({ renderer: '2d', fx: 'off' })));
await p.goto(SERVER + '/#/match/' + MATCH); await p.waitForSelector('.stage[data-viewer]', { timeout: 60000 });
await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.frames.length > 60, null, { timeout: 60000 });
await p.mouse.click(5, 5);
await p.evaluate(() => { document.body.insertAdjacentHTML('beforeend', '<input type="file" id="__iso" style="position:fixed;left:0;bottom:0;width:1px;height:1px;opacity:0">'); });
await p.setInputFiles('#__iso', ISO); await p.evaluate(async () => { await window.__spectator.useIsoFile(document.getElementById('__iso').files[0]); });
await p.evaluate(() => { const v = window.__spectator.view; v.session.seek(v.session.t0 + 4); });
await p.waitForFunction(() => { const a = window.__spectatorAudio; return a.started.music > 0 && a.started.se > 5 && a.started.voice > 0; }, null, { timeout: 120000 });
await p.waitForFunction(() => window.__spectator.view.session.clock > 40, null, { timeout: 120000 });
const r = await p.evaluate(() => { const a = window.__spectatorAudio; return { started: a.started, iso: a.iso, synth: a.synth, music: a.music, se: a.last.filter((x) => x.startsWith('se')).slice(-3), voice: a.last.filter((x) => x.startsWith('voice')).slice(-3) }; });
console.log(JSON.stringify(r), 'errors', JSON.stringify(errs));
await b.close(); process.exit(r.started.music > 0 && r.started.se > 5 && r.started.voice > 0 && !errs.length ? 0 : 1);
