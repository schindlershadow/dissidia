// Fullscreen + phone layout checks (iPhone- and Pixel-sized, portrait + landscape, native and pseudo fullscreen) with screenshots in $SHOTS.
import { start, shot } from './lib.mjs';
const env = await start();
let fails = 0; const ok = (c, m) => { if (!c) { fails++; console.log('FAIL', m); } else console.log('ok  ', m); };
const devices = { iphone: [390, 844], pixel: [412, 915] };
const api = async (p) => (await fetch(`http://127.0.0.1:${env.mockPort}${p}`)).json();
const tag = (await api('/api/matches?mode=tag2&limit=1')).matches[0];
async function open(w, h, { ios = false, mode }) {
  const ctx = await env.browser.newContext({ viewport: { width: w, height: h }, deviceScaleFactor: 2, isMobile: true, hasTouch: true });
  const p = await ctx.newPage(); p.errs = []; p.on('pageerror', (e) => p.errs.push(e.message));
  if (ios) await p.addInitScript(() => { Element.prototype.requestFullscreen = undefined; Element.prototype.webkitRequestFullscreen = undefined; });
  await p.addInitScript(() => localStorage.setItem('dissidia-spectator-settings', JSON.stringify({ fx: 'off' })));
  await p.addInitScript(() => { window.__locks = []; if (screen.orientation) screen.orientation.lock = (o) => { window.__locks.push(o); return Promise.resolve(); }; });
  await p.goto(env.url + '#/match/' + tag.id);
  await p.waitForSelector('.stage[data-viewer]', { timeout: 60000 });
  await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.frames.length > 10 && window.__spectator.view.viewer, null, { timeout: 60000 });
  await p.evaluate(() => { const v = window.__spectator.view; v.session.seek(25); v.session.paused = true; v.syncPlay(); });
  return p;
}
const rect = (p, sel) => p.$eval(sel, (e) => { const r = e.getBoundingClientRect(); return { x: r.x, y: r.y, w: r.width, h: r.height, r: r.right, b: r.bottom }; });
try {
  for (const [name, [dw, dh]] of Object.entries(devices)) for (const orient of ['portrait', 'landscape']) for (const fsMode of ['pseudo', 'native']) {
    const [w, h] = orient === 'portrait' ? [dw, dh] : [dh, dw]; const tagn = `${name}_${orient}_${fsMode}`;
    const p = await open(w, h, { ios: fsMode === 'pseudo' });
    // normal layout first
    await p.waitForTimeout(400);
    const cb0 = await rect(p, '.cambar'), st0 = await rect(p, '.stage');
    const kids0 = await p.$$eval('.cambar > *', (els) => els.filter((e) => getComputedStyle(e).display !== 'none').map((e) => e.getBoundingClientRect()).map((r) => ({ x: r.x, r: r.right })));
    ok(kids0.every((k) => k.x >= st0.x - 1 && k.r <= st0.x + st0.w + 1), `${tagn}: camera row inside the stage (normal)`);
    await shot(p, `fs_${tagn}_0_normal`);
    if (w < 700) { const open0 = await p.$('.cambar .menu-btn'); await open0.click(); await p.waitForTimeout(150); const kids = await p.$$eval('.cambar > *', (els) => els.filter((e) => getComputedStyle(e).display !== 'none').map((e) => { const r = e.getBoundingClientRect(); return { x: r.x, r: r.right }; })); ok(kids.length > 2 && kids.every((k) => k.x >= -1 && k.r <= w + 1), `${tagn}: opened camera menu stays on screen (${kids.length} items)`); await shot(p, `fs_${tagn}_1_menu`); await open0.click(); }
    await p.click('.fs-btn');
    await p.waitForFunction(() => document.querySelector('.stage-frame').classList.contains('fs-on'));
    await p.waitForTimeout(500);
    const fr = await rect(p, '.stage-frame'), st = await rect(p, '.stage'), cv = await p.$eval('canvas.view', (c) => ({ w: c.getBoundingClientRect().width, h: c.getBoundingClientRect().height, cw: c.width, ch: c.height }));
    const vp = await p.evaluate(() => ({ w: innerWidth, h: innerHeight }));
    ok(Math.abs(fr.w - vp.w) < 1.5 && Math.abs(fr.h - vp.h) < 1.5 && fr.x < 1 && fr.y < 1, `${tagn}: frame fills the viewport (${fr.w}x${fr.h} vs ${vp.w}x${vp.h})`);
    ok(Math.abs(st.w - vp.w) < 1.5 && Math.abs(st.h - vp.h) < 1.5, `${tagn}: stage fills the viewport`);
    ok(Math.abs(cv.w - vp.w) < 1.5 && Math.abs(cv.h - vp.h) < 1.5 && cv.cw >= vp.w, `${tagn}: canvas matches (${cv.cw}x${cv.ch} px)`);
    const aspect = await p.evaluate(() => window.__spectator.view.viewer.cam.aspect), fov = await p.evaluate(() => window.__spectator.view.viewer.cam.fov);
    ok(Math.abs(aspect - vp.w / vp.h) < 0.02, `${tagn}: camera aspect ${aspect.toFixed(2)} fov ${fov.toFixed(0)}`);
    if (vp.h > vp.w) ok(fov > 50, `${tagn}: portrait widens the vertical FOV`);
    const inFrame = await p.evaluate(() => { const f = document.querySelector('.stage-frame'); return !!f.querySelector('.cambar') && !!f.querySelector('.fs-bar') && !!f.querySelector('.fs-btn'); });
    ok(inFrame, `${tagn}: camera row, replay bar and exit button are inside the fullscreen element`);
    const bar = await rect(p, '.fs-bar'), cb = await rect(p, '.cambar'), fb = await rect(p, '.fs-btn');
    ok(bar.b <= vp.h && bar.x >= 0 && bar.r <= vp.w && cb.b <= vp.h && fb.r <= vp.w && fb.b <= vp.h, `${tagn}: overlay controls on screen`);
    ok((await p.evaluate(() => window.__locks.length)) === 0, `${tagn}: the orientation is not locked`);
    if (w < 700 || h < 430) {   // small HUD: both fighters' assist gauges are drawn inside their panel
      const as = await p.$$eval('.rp:not(.chip) .assist', (els) => els.map((e) => { const r = e.getBoundingClientRect(), o = e.closest('.rp').getBoundingClientRect(); return { d: getComputedStyle(e).display, w: r.width, h: r.height, in: r.left >= o.left - 1 && r.right <= o.right + 1 && r.bottom <= o.bottom + 1 }; }));
      ok(as.length >= 2 && as.every((a) => a.d !== 'none' && a.w > 20 && a.h >= 1 && a.in), `${tagn}: assist gauge on the small HUD ${JSON.stringify(as.slice(0, 2))}`);
    }
    await shot(p, `fs_${tagn}_2_fullscreen`);
    await p.waitForFunction(() => document.querySelector('.stage-frame').classList.contains('idle'), null, { timeout: 8000 });
    await p.waitForTimeout(450); const hidden = await p.$eval('.fs-bar', (e) => getComputedStyle(e).opacity); ok(hidden === '0', `${tagn}: controls auto-hide after ~3 s`);
    const fb2 = await p.$eval('.fs-btn', (e) => getComputedStyle(e).opacity); ok(+fb2 > 0, `${tagn}: exit button stays reachable while idle`);
    await shot(p, `fs_${tagn}_3_idle`);
    await p.mouse.move(w / 2, h / 2); await p.touchscreen.tap(w / 2, h / 3);
    await p.waitForFunction(() => !document.querySelector('.stage-frame').classList.contains('idle'));
    ok(true, `${tagn}: tap brings the controls back`);
    // HUD should leave the middle clear on phones
    if (w < 700 || h < 430) { const covered = await p.$$eval('.fplate', (els) => els.filter((e) => e.offsetParent).map((e) => e.getBoundingClientRect()).reduce((a, r) => a + r.width * r.height, 0)); ok(covered / (vp.w * vp.h) < 0.2, `${tagn}: compact plates cover ${(100 * covered / (vp.w * vp.h)).toFixed(0)}% of the view`); }
    // orientation change while fullscreen
    await p.setViewportSize({ width: h, height: w }); await p.waitForTimeout(500);
    const fr2 = await rect(p, '.stage-frame'); ok(Math.abs(fr2.w - h) < 1.5 && Math.abs(fr2.h - w) < 1.5, `${tagn}: follows an orientation change (${fr2.w}x${fr2.h})`);
    const as2 = await p.evaluate(() => window.__spectator.view.viewer.cam.aspect); ok(Math.abs(as2 - h / w) < 0.02, `${tagn}: camera aspect follows (${as2.toFixed(2)})`);
    await shot(p, `fs_${tagn}_4_rotated`); await p.setViewportSize({ width: w, height: h }); await p.waitForTimeout(300);
    await p.click('.fs-btn'); await p.waitForFunction(() => !document.querySelector('.stage-frame').classList.contains('fs-on')); await p.waitForTimeout(300);
    const back = await p.evaluate(() => ({ bar: !!document.querySelector('.match-wrap > .plate'), pos: getComputedStyle(document.querySelector('.stage-frame')).position, cam: !!document.querySelector('.stage > .cambar'), lock: document.documentElement.classList.contains('pfs-lock') }));
    ok(back.bar && back.pos !== 'fixed' && back.cam && !back.lock, `${tagn}: exiting restores the layout`);
    ok(p.errs.length === 0, `${tagn}: no page errors ${p.errs.join(';')}`);
    await p.context().close();
  }
} finally { await env.stop(); }
console.log(fails ? `${fails} FAILED` : 'all fullscreen checks passed'); process.exit(fails ? 1 : 0);
