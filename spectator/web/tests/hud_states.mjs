// HUD panels: both sides in normal / broken / lethal / EX-full / low-HP states, desktop and phone, screenshots in $SHOTS. REPLAY=<file> uses a real replay, else the mock server.
import { start, page, shot } from './lib2.mjs';
const REPLAY = process.env.REPLAY;
const env = await start(); let fails = 0; const ok = (c, m) => { if (!c) { fails++; console.log('FAIL', m); } else console.log('ok  ', m); };
try {
  for (const [name, w, h, mobile] of [['desktop', 1280, 760, false], ['phone', 412, 880, true]]) {
    const p = await page(env, { w, h, mobile });
    await p.addInitScript(() => localStorage.setItem('dissidia-spectator-settings', JSON.stringify({ renderer: '2d', fx: 'off' })));
    if (REPLAY) { await p.goto(env.url); await p.waitForSelector('#replay-file', { state: 'attached' }); await p.setInputFiles('#replay-file', REPLAY); }
    else { await p.goto(env.url + '#/'); await p.waitForSelector('.mcard'); const hr = await p.$$eval('.mcard', (els) => els.map((e) => [e.getAttribute('href'), e.textContent])); const t = hr.find((x) => /1 vs 1|duel|1v1/i.test(x[1])) || hr[0]; await p.goto(env.url + t[0]); }
    await p.waitForSelector('.stage[data-viewer]', { timeout: 90000 });
    await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.frames.length > 60 && window.__spectator.view.session.clock > 1, null, { timeout: 90000 });
    const states = { normal: {}, broken: { broken: true, brv: 0 }, lethal: { brv: 9999 }, exfull: { ex: 1 }, low: { hp: 0.15 } };
    for (const [st, o] of Object.entries(states)) {
      const res = await p.evaluate((o) => {
        const v = window.__spectator.view; cancelAnimationFrame(v.raf); v.disposedLoop = true; v.session.paused = true;
        const smp = v.session.sample(); const fighters = smp.fighters.map((f, i) => ({ ...f, out: false, ko: false, broken: !!o.broken, brv: o.brv ?? 1200, hp: (o.hp ?? 0.8) * v.match.fighters[i].hpMax, ex: o.ex ?? 0.45, exMode: false, target: -1 }));
        // lethal: the first fighter of each team gets a foe with low HP
        if (o.brv === 9999) fighters.forEach((f, i) => { f.hp = i % 2 ? 4000 : 4000; });
        const s2 = { ...smp, fighters };
        for (let k = 0; k < 40; k++) v.hud.update(s2, 0.1);
        v.viewer.render(s2, 0.016);
        const pl = v.hud.plates.filter((p) => !p.el.classList.contains('gone')).map((p) => ({ cls: p.el.className, brv: p.brvNum.textContent, mirror: p.el.classList.contains('mirror'), tag: getComputedStyle(p.breakTag).display }));
        return pl;
      }, o);
      await p.waitForTimeout(100);
      if (st === 'broken') ok(res.every((r) => r.cls.includes('broken') && r.tag === 'block'), `${name}: BREAK label shown on every broken plate`);
      if (st === 'lethal') ok(res.some((r) => r.cls.includes('lethal')), `${name}: lethal BRV class`);
      if (st === 'normal') ok(res.every((r) => !r.cls.includes('broken') && r.tag === 'none'), `${name}: no BREAK label normally`);
      await shot(p, `hud_${name}_${st}`);
    }
    ok(p.errs.length === 0, name + ' no page errors ' + p.errs.join('|'));
    await p.context().close();
  }
} finally { await env.stop(); }
process.exit(fails ? 1 : 0);
