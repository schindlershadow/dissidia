// Produces every screenshot the task asks for into $SHOTS (default ./shots). Run: node tests/shots_all.mjs [filter]
import { start, page, shot, openLive } from './lib2.mjs';
const only = process.argv[2] || '';
const want = (n) => !only || n.includes(only);
const wait = (p, ms) => p.evaluate((m) => new Promise((r) => setTimeout(r, m)), ms);
const env = await start();
const api = async (path) => (await fetch(`http://127.0.0.1:${env.mockPort}${path}`)).json();
async function replay(p, id, { w, settings = {} } = {}) {
  await p.addInitScript((s) => localStorage.setItem('dissidia-spectator-settings', JSON.stringify(s)), settings);
  await p.goto(env.url + '#/match/' + id);
  await p.waitForSelector('.stage[data-viewer]', { timeout: 30000 });
  await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.frames.length > 10 && window.__spectator.view.viewer, null, { timeout: 30000 });
  await p.evaluate(() => { const v = window.__spectator.view; v.session.paused = true; v.syncPlay(); });
}
const seek = (p, t) => p.evaluate((x) => window.__spectator.view.session.seek(x), t);
const trig = (p, e) => p.evaluate((ev) => window.__spectator.view.fx.trigger(ev), e);
try {
  const duel = (await api('/api/matches?mode=duel&limit=1')).matches[0], tag = (await api('/api/matches?mode=tag2&limit=1')).matches[0], ffa = (await api('/api/matches?mode=ffa&limit=1')).matches[0];
  let p = await page(env);
  if (want('lobby')) { await p.goto(env.url); await p.waitForSelector('.mcard .mc-clock'); await wait(p, 1200); await shot(p, '01_lobby'); }
  if (want('live')) {
    p = await page(env); await openLive(env, p, { mode: '1 vs 1', settings: { fx: 'off' } }); await shot(p, '02a_live3d_duel_standins'); await p.context().close();
    const p2 = await page(env); await openLive(env, p2, { mode: 'free for all', settings: { fx: 'off' } }); await shot(p2, '02b_live3d_ffa_standins'); await p2.context().close();
    const p3 = await page(env); await openLive(env, p3, { mode: 'tag 2', settings: { fx: 'off', renderer: '2d' } }); await shot(p3, '03a_live2d_tag'); await p3.context().close();
    const p4 = await page(env); await p4.addInitScript(() => { delete window.WebGLRenderingContext; delete window.WebGL2RenderingContext; const g = HTMLCanvasElement.prototype.getContext; HTMLCanvasElement.prototype.getContext = function (t, ...a) { return /webgl/.test(t) ? null : g.call(this, t, ...a); }; });
    await openLive(env, p4, { mode: 'free for all', settings: { fx: 'off' } }); console.log('no-webgl viewer:', await p4.getAttribute('.stage', 'data-viewer')); await shot(p4, '03b_2d_fallback_no_webgl');
    console.log(p.errs, p2.errs, p3.errs, p4.errs);
  }
  if (want('history')) { p = await page(env); await p.goto(env.url + '#/history'); await p.waitForSelector('.hrow'); await shot(p, '04_history'); await p.goto(env.url + '#/history?mode=tag2'); await p.waitForSelector('.hrow'); await shot(p, '04b_history_filtered_tag2'); await p.goto(env.url + '#/players'); await p.waitForSelector('.plate-in h2'); await shot(p, '07a_players'); const nm = await p.textContent('.plate-in h2'); await p.goto(env.url + '#/player/' + encodeURIComponent(nm)); await p.waitForSelector('.stat-grid'); await shot(p, '07b_player_page'); }
  if (want('replay')) {
    const q = await page(env); await replay(q, tag.id); await seek(q, 25); await wait(q, 700); await shot(q, '05_replay_player_3d', { fullPage: true });
    console.log(q.errs);
  }
  if (want('fx')) {
    const q = await page(env); await replay(q, duel.id); await seek(q, 6); await wait(q, 500);
    const F = async (name, ev, ms = 650, pre) => { await seek(q, 6); await trig(q, { k: '_seek' }); if (pre) await pre(); await trig(q, ev); await wait(q, ms); await q.evaluate(() => document.getAnimations().forEach((a) => a.pause())); await shot(q, '06_fx_' + name); await q.evaluate(() => document.getAnimations().forEach((a) => a.cancel())); };
    await F('hit_hp', { k: 'hit', kind: 'hp', dst: 1, src: 0, amount: 1834 }, 180);
    await F('hit_brv', { k: 'hit', kind: 'brv', dst: 1, src: 0, amount: 312 }, 160);
    await F('brv_break', { k: 'brvBreak', dst: 1, src: 0, amount: 600 }, 480);
    await F('ko', { k: 'ko', dst: 1, src: 0 }, 700);
    await F('ex_burst', { k: 'exBurst', src: 0, dst: 1 }, 900);
    await F('summon', { k: 'summon', src: 0, summon: 5 }, 900);
    await F('assist', { k: 'assist', src: 1, dst: 0 }, 700);
    await F('tag_in', { k: 'tagIn', src: 0, dst: -1 }, 700);
    await F('wall_rush', { k: 'wallRush', src: 0, dst: 1 }, 350);
    await F('chase', { k: 'chase', src: 0, dst: 1 }, 350);
    await F('ex_core', { k: 'exCore', src: 0 }, 420);
    await q.evaluate(() => { const v = window.__spectator.view; v.session.frames.forEach((f) => { f.fighters[0].exMode = true; f.fighters[0].ex = 1; }); });
    await F('ex_mode_aura', { k: 'exOn', src: 0 }, 500);
    await q.evaluate(() => { const v = window.__spectator.view; v.fx.clear(); v.fx.showResult(v.match.result, {}); });
    await wait(q, 1300); await shot(q, '06_fx_match_end_result');
    console.log(q.errs);
  }
  if (want('mobile')) {
    const m = await page(env, { w: 390, h: 844, mobile: true }); await m.goto(env.url); await m.waitForSelector('.mcard .mc-clock'); await wait(m, 800); await shot(m, '08a_mobile_lobby');
    await replay(m, duel.id); await seek(m, 8); await wait(m, 700); await shot(m, '08b_mobile_match', { fullPage: true });
  }
} finally { await env.stop(); }
