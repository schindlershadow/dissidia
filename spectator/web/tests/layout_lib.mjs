// Shared by the layout tests: open a mock replay of a mode at a viewport (3D / 2D, fullscreen or not) and measure every overlay region.
import { start, page, shot } from './lib2.mjs';
export { start, page, shot };
export const SIZES = {
  'phone-portrait': { w: 390, h: 844, mobile: true }, 'phone-landscape': { w: 844, h: 390, mobile: true, fs: true }, 'phone-wide-landscape': { w: 915, h: 412, mobile: true, fs: true },
  'small-landscape': { w: 640, h: 360, mobile: true, fs: true }, tablet: { w: 820, h: 1180, mobile: true }, 'tablet-landscape': { w: 1180, h: 820, mobile: true, fs: true }, laptop: { w: 1200, h: 800 }, desktop: { w: 1440, h: 900 }, 'desktop-fs': { w: 1440, h: 900, fs: true },
};
export const MODES = { '1v1': 'duel', '2v2': 'tag2', '3v3': 'tag3', ffa4: 'ffa' };
/** open the first stored replay of a mock mode (2 players per team for tag2, 3 for tag3, 4 solo teams for ffa) */
export async function openReplay(env, size, mode, view, { file = null, iso = false } = {}) {
  const p = await page(env, { w: size.w, h: size.h, mobile: !!size.mobile });
  await p.addInitScript((v) => localStorage.setItem('dissidia-spectator-settings', JSON.stringify({ renderer: v, fx: 'off' })), view);
  await p.goto(env.url);
  if (file) {
    await p.waitForSelector('.mcard');
    await p.evaluate(async (rep) => { const mm = await import('/src/memory.js'), pr = await import('/src/protocol.js'); mm.memory.file = { ...pr.parseReplay(rep), name: 'x.json' }; location.hash = '#/file'; }, file);
  } else {
    const list = await (await fetch(`http://127.0.0.1:${env.mockPort}/api/matches?mode=${MODES[mode]}&limit=10`)).json();
    const m = list.matches.find((x) => !x.live && (mode !== 'ffa' || (x.players || []).length === 4)) || list.matches[0];
    await p.goto(env.url + '#/match/' + m.id);
  }
  await p.waitForSelector(`.stage[data-viewer="${view}"]`, { timeout: 90000 });
  await p.waitForFunction(() => window.__spectator.view && window.__spectator.view.session.frames.length > 50, null, { timeout: 90000 });
  return p;
}
export const settle = (p, n = 3) => p.evaluate((n) => new Promise((r) => { let i = 0; const f = () => (++i >= n ? r() : requestAnimationFrame(f)); requestAnimationFrame(f); }), n);
/** put the viewer in a showable state: fullscreen (pseudo) if wanted, controls shown, the stage-BRV plate forced on, a few frames in */
export async function prepare(p, { fs, t = 20 }) {
  await p.evaluate(({ fs, t }) => { const v = window.__spectator.view, s = v.session; s.paused = true; s.seek(Math.min(t, s.duration - 1));
    const hud = v.hud, up = hud.update.bind(hud); hud.update = (a, b) => { up(a, b); hud.sbrv.hidden = false; hud.sbrvNum.textContent = '12,345'; };   // the mock stream has no stage-BRV entity: force the plate on
    if (fs) { v.setFs(true, 'pseudo'); v.poke(); } }, { fs, t });
  await settle(p, 6); if (fs) await p.waitForTimeout(400);   // (the plates slide above the seek bar)
}
/** rects (stage-relative) of the HUD regions (cards, clock, stage BRV), plus the stage rect */
export const measure = (p) => p.evaluate(() => {
  const st = document.querySelector('.stage'), sr = st.getBoundingClientRect(), rel = (el) => { const r = el.getBoundingClientRect(); return { l: r.left - sr.left, t: r.top - sr.top, r: r.right - sr.left, b: r.bottom - sr.top }; };
  const shown = (el) => { const r = el.getBoundingClientRect(); if (r.width < 1 || r.height < 1) return false; for (let e = el; e && e !== document.body; e = e.parentElement) { const cs = getComputedStyle(e); if (cs.display === 'none' || cs.visibility === 'hidden' || +cs.opacity < 0.05) return false; } return true; };
  const out = { stage: { w: sr.width, h: sr.height, l: sr.left, t: sr.top }, items: [] }, add = (kind, el) => { if (shown(el)) out.items.push({ kind, ...rel(el), label: (el.textContent || '').slice(0, 20) }); };
  document.querySelectorAll('.rp').forEach((e) => add('card', e)); document.querySelectorAll('.hud-clock').forEach((e) => add('clock', e)); document.querySelectorAll('.hud-sbrv').forEach((e) => add('sbrv', e));
  if (!st.classList.contains('compact')) document.querySelectorAll('.fs-bar').forEach((e) => add('seekbar', e));
  if (!st.classList.contains('compact')) document.querySelectorAll('.cambar .btn').forEach((e) => add('button', e));   // (a small stage has them behind the menu button)
    out.vh = innerHeight; out.vw = innerWidth; out.fs = document.querySelector('.stage-frame').classList.contains('fs-on');
  return out;
});
const hit = (a, b) => a.l < b.r - 0.5 && a.r > b.l + 0.5 && a.t < b.b - 0.5 && a.b > b.t + 0.5;
/** pairs of regions that intersect + the fraction of the stage the HUD covers (band) */
export function analyse(m) {
  const bad = [], it = m.items;
  for (let i = 0; i < it.length; i++) for (let j = i + 1; j < it.length; j++) { const a = it[i], b = it[j]; if (hit(a, b)) bad.push(`${a.kind}(${a.label.trim()}) x ${b.kind}(${b.label.trim()})`); }
  const W = m.stage.w, H = m.stage.h, cols = 160, rows = 90; let covered = 0;
  for (let y = 0; y < rows; y++) for (let x = 0; x < cols; x++) { const c = { l: x / cols * W, r: (x + 1) / cols * W, t: y / rows * H, b: (y + 1) / rows * H }; if (it.some((r) => hit(c, r))) covered++; }
  const outside = it.filter((r) => r.l < -1 || r.t < -1 || r.r > W + 1 || r.b > H + 1).map((r) => r.kind + '(' + r.label.trim() + ')');
  const band = Math.max(0, ...it.map((r) => r.b)) / H;   // the lowest HUD edge as a fraction of the stage height (top-anchored layouts)
  return { bad, free: 1 - covered / (cols * rows), outside, band };
}
