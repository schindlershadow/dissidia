// Real replay check: REPLAY=/path/to/replay.json (e.g. GET /watch/api/matches/<id>/replay) is opened through the "Open replay" input; screenshots at several times (all fighters visible, standing on the floor).
import { start, page, shot } from './lib2.mjs';
const REPLAY = process.env.REPLAY; if (!REPLAY) { console.error('Set REPLAY=/path/to/replay.json'); process.exit(2); }
const env = await start();
try {
  const p = await page(env, { w: 1280, h: 720 });
  await p.addInitScript(() => localStorage.setItem('dissidia-spectator-settings', JSON.stringify({ fx: 'off' })));
  await p.goto(env.url); await p.waitForSelector('#replay-file', { state: 'attached' });
  await p.setInputFiles('#replay-file', REPLAY);
  await p.waitForSelector('.stage[data-viewer]', { timeout: 120000 });
  await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.frames.length > 100, null, { timeout: 120000 });
  const dur = await p.evaluate(() => { const v = window.__spectator.view; v.session.paused = true; v.syncPlay(); return v.session.duration; });
  for (const k of [0.05, 0.2, 0.4, 0.6, 0.8]) {
    await p.evaluate((t) => window.__spectator.view.session.seek(t), dur * k); await p.evaluate(() => new Promise((r) => setTimeout(r, 1500)));
    await shot(p, `22_real_replay_${Math.round(k * 100)}`);
  }
  const bad = await p.evaluate(() => { const v = window.__spectator.view.viewer; return v && v.env ? v.env.map((e) => Math.round(e)) : null; });
  console.log('ground envelope per fighter (m):', bad, 'errors:', p.errs);
} finally { await env.stop(); }
