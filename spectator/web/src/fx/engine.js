// Event effects: DOM/SVG/CSS overlays plus one particle canvas. Viewer-agnostic: it only needs viewer.project(slot) -> {x, y} in stage pixels.
// Levels: 'full', 'calm' (prefers-reduced-motion: fades only, no particles / shake / slow-mo / spinning rays), 'off'.
import { h, fmtNum, fmtClock } from '../ui/dom.js';
import { charName, fighterColor, modeName } from '../protocol.js';
import { chasePlausible } from './chase.js';
import { playerLabel, faceIcon } from '../ui/common.js';
import { playerTag, winLettering } from '../art.js';
import { ExBurstOverlay } from './exburst.js';
import { knobs } from '../quality.js';
import { spawnPop, layoutPops } from './dmgpop.js';
import { playMultiKo, updateMultiKo } from './multiko_fx.js';
const MOVE_WINDOW = 8;   // seconds a move name stays attached to the attacker's hits

export const SUMMONS = ['Ifrit', 'Shiva', 'Ramuh', 'Titan', 'Odin', 'Bahamut', 'Leviathan', 'Alexander'];
const SUMMON_COL = ['#ff7a3c', '#7fd8ff', '#ffe45c', '#c4a06a', '#9a8cff', '#6a7cff', '#3aa0ff', '#ffd9a0'];
const BANNER_PRI = { mko: 6, ko: 5, exBurst: 4, brvBreak: 3, tagIn: 2, end: 9 };

const cardSvg = (i) => {
  const n = 5 + (i % 4), pts = [];
  for (let k = 0; k < n * 2; k++) { const r = k % 2 ? 22 : 46, a = (k / (n * 2)) * Math.PI * 2 - Math.PI / 2; pts.push((50 + Math.cos(a) * r).toFixed(1) + ',' + (50 + Math.sin(a) * r).toFixed(1)); }
  return `<svg viewBox="0 0 100 100" aria-hidden="true"><polygon points="${pts.join(' ')}" fill="rgba(255,255,255,.14)" stroke="#fff6c8" stroke-width="1.6"/><circle cx="50" cy="50" r="12" fill="#fff" opacity=".85"/><circle cx="50" cy="50" r="30" fill="none" stroke="#fff6c8" stroke-width=".8" stroke-dasharray="3 4"/></svg>`;
};

export class Fx {
  constructor(stage, { match, viewer, hud, session, level = 'full' }) {
    this.stage = stage; this.match = match; this.viewer = viewer; this.hud = hud; this.session = session; this.level = level;
    this.top = h('div', { class: 'fx-top', 'aria-hidden': 'true' });
    this.canvas = h('canvas', { class: 'fx-canvas', 'aria-hidden': 'true' });
    this.vig = h('div', { class: 'fx-vignette' }); this.top.append(this.vig);
    stage.append(this.canvas, this.top);
    this.ctx = this.canvas.getContext('2d'); this.parts = []; this.banner = { until: 0, pri: 0 };
    this.live = new Set(); this.cine = new ExBurstOverlay(this);
    this.setLevel(level);
    this._ro = new ResizeObserver(() => this.resize()); this._ro.observe(stage); this.resize();
  }
  setLevel(l) { this.level = l; this.stage.classList.toggle('calm', l === 'calm'); }
  resize() { const r = this.stage.getBoundingClientRect(), d = Math.min(devicePixelRatio || 1, knobs().dpr); this.w = r.width; this.h = r.height; this.canvas.width = r.width * d; this.canvas.height = r.height * d; this.ctx.setTransform(d, 0, 0, d, 0, 0); }
  pos(slot) { if (slot == null || slot < 0) return { x: this.w / 2, y: this.h / 2 }; const p = this.viewer && this.viewer.project ? this.viewer.project(slot) : null; return p || { x: this.w / 2, y: this.h / 2 }; }
  fighter(slot) { return this.match.fighters[slot]; }
  add(el, ms) { this.top.append(el); this.live.add(el); setTimeout(() => { el.remove(); this.live.delete(el); }, ms); if (this.live.size > 28) { const o = this.live.values().next().value; o.remove(); this.live.delete(o); } return el; }
  at(cls, p, ms, style) { return this.add(h('div', { class: cls, style: { left: p.x + 'px', top: p.y + 'px', ...style } }), ms); }

  trigger(e) {
    if (this.level === 'off' || e.k === '_seek') return;
    const fn = this['on_' + e.k]; if (fn) fn.call(this, e);
  }
  clear() { this.streaks = []; (this._tm || []).forEach(clearTimeout); this._tm = new Set(); this._koNext = 0; this.mk = null; if (this.viewer && this.viewer.koShot) this.viewer.koShot(null); this.cine.reset(); this.live.forEach((el) => el.remove()); this.live.clear(); this.parts.length = 0; this.vig.className = 'fx-vignette'; this.banner = { until: 0, pri: 0 }; const r = this.stage.querySelector('.result'); if (r) r.remove(); }

  /** run fn after ms (tracked: clear() / a seek cancels it) */
  _later(fn, ms) { if (!ms) { fn(); return; } const tm = this._tm || (this._tm = new Set()), id = setTimeout(() => { tm.delete(id); fn(); }, ms); tm.add(id); }

  showBanner(cls, text, sub, ms = 1600, ev) {
    const pri = BANNER_PRI[ev] || 1, now = performance.now();
    if (now < this.banner.until && pri < this.banner.pri) return;
    this.top.querySelectorAll('.fx-banner').forEach((b) => b.remove());
    this.banner = { until: now + ms * 0.6, pri };
    this.add(h('div', { class: 'fx-banner ' + cls, style: { '--dur': ms + 'ms' } }, h('b', null, text), sub ? h('small', null, sub) : null), ms);
  }
  slow(f, ms) { if (this.level === 'full' && this.session) this.session.slowmo(f, ms); }
  shake() { if (this.level !== 'full') return; this.stage.classList.remove('fx-shake'); void this.stage.offsetWidth; this.stage.classList.add('fx-shake'); setTimeout(() => this.stage.classList.remove('fx-shake'), 320); }
  burst(p, n, o) {
    if (this.level !== 'full') return;
    n = Math.max(1, Math.round(n * knobs().particles));   // phones / Low: fewer particles
    for (let i = 0; i < n; i++) {
      const a = Math.random() * Math.PI * 2, sp = (o.speed || 300) * (0.3 + Math.random() * 0.9);
      this.parts.push({ x: p.x, y: p.y, vx: Math.cos(a) * sp, vy: Math.sin(a) * sp - (o.up || 0), life: 0, max: (o.life || 0.9) * (0.6 + Math.random() * 0.6), size: (o.size || 8) * (0.5 + Math.random()), col: o.col[i % o.col.length], type: o.type || 'spark', rot: Math.random() * 6, vr: (Math.random() - 0.5) * 12, g: o.g ?? 500 });
    }
    if (this.parts.length > 500) this.parts.splice(0, this.parts.length - 500);
  }
  update(dt) {
    this._fr = (this._fr || 0) + 1; this.placeMoves(); if (this.mk) updateMultiKo(this); if (this._fr % knobs().popEvery === 0) layoutPops(this); this.cine.update(this.session && this.session.frames.length ? this.session.sample() : null);
    const c = this.ctx; const str = this.streaks && this.streaks.length;
    if (!this.parts.length && !str && !this._dirty) return;
    c.clearRect(0, 0, this.w, this.h); this._dirty = this.parts.length > 0 || !!str;
    if (str) this.drawStreaks(c, dt);
    c.globalCompositeOperation = 'lighter';
    for (let i = this.parts.length - 1; i >= 0; i--) {
      const p = this.parts[i]; p.life += dt; if (p.life >= p.max) { this.parts.splice(i, 1); continue; }
      p.vy += p.g * dt; p.x += p.vx * dt; p.y += p.vy * dt; p.rot += p.vr * dt;
      const a = 1 - p.life / p.max; c.globalAlpha = Math.min(1, a * 1.4); c.fillStyle = p.col; c.strokeStyle = '#fff';
      c.save(); c.translate(p.x, p.y); c.rotate(p.rot);
      if (p.type === 'shard') { c.beginPath(); c.moveTo(0, -p.size); c.lineTo(p.size * .6, p.size * .5); c.lineTo(-p.size * .5, p.size * .7); c.closePath(); c.fill(); c.lineWidth = 1; c.stroke(); }
      else { c.fillRect(-p.size * .15, -p.size, p.size * .3, p.size * 2); }
      c.restore();
    }
    c.globalAlpha = 1; c.globalCompositeOperation = 'source-over';
  }

  /** Chase speed lines: thin streaks trailing behind each of the two fighters, along the line between them, re-projected every frame so they follow the fast movement. */
  drawStreaks(c, dt) {
    c.save(); c.globalCompositeOperation = 'lighter'; c.lineCap = 'round';
    for (let i = this.streaks.length - 1; i >= 0; i--) {
      const s = this.streaks[i]; s.t += dt; if (s.t > s.max) { this.streaks.splice(i, 1); continue; }
      const A = this.pos(s.a), B = this.pos(s.b), dx = B.x - A.x, dy = B.y - A.y, len = Math.hypot(dx, dy) || 1, ux = dx / len, uy = dy / len, nx = -uy, ny = ux, fade = Math.min(1, (s.max - s.t) / .5, s.t / .08 + .2);
      for (const P of [A, B]) for (let k = -4; k <= 4; k++) {
        const off = k * 9 + Math.sin(s.t * 40 + k * 7) * 3, l0 = 16 + ((k * 37 + 100) % 23), tail = l0 * (1.5 + Math.sin(s.t * 30 + k) * .4), sx = P.x + nx * off, sy = P.y + ny * off;
        c.strokeStyle = `rgba(190,230,255,${(.55 - Math.abs(k) * .05) * fade})`; c.lineWidth = 1.6;
        c.beginPath(); c.moveTo(sx - ux * 6, sy - uy * 6); c.lineTo(sx - ux * tail, sy - uy * tail); c.stroke();   // trailing behind each fighter, along the line between them
      }
    }
    c.restore();
  }

  /* ---------------------------------------------------------------- events */
  /** Attack feedback that does not depend on any model: a crescent slash for melee, a streak with a travelling bolt for ranged hits, from the attacker toward the target. */
  attackTrail(e) {
    if (e.src == null || e.src < 0 || e.src === e.dst) return;
    const a = this.pos(e.src), b = this.pos(e.dst), hp = e.kind === 'hp', col = hp ? '#ffd27a' : '#9fd0ff';
    let world = 3;
    const smp = this.session && this.session.sample && this.session.sample();
    if (smp && smp.fighters[e.src] && smp.fighters[e.dst]) { const A = smp.fighters[e.src], B = smp.fighters[e.dst]; world = Math.hypot(A.x - B.x, A.z - B.z); }
    const ranged = world > 6.5, dx = b.x - a.x, dy = b.y - a.y, len = Math.hypot(dx, dy) || 1, nx = -dy / len, ny = dx / len;
    const ns = 'http://www.w3.org/2000/svg', svg = document.createElementNS(ns, 'svg'); svg.setAttribute('class', 'fx-trail ' + (ranged ? 'ranged' : 'melee') + (hp ? ' hp' : '')); svg.setAttribute('width', this.w); svg.setAttribute('height', this.h);
    svg.style.setProperty('--c', col); svg.style.setProperty('--len', Math.round(len * 1.4) + 'px');
    const path = document.createElementNS(ns, 'path'); path.setAttribute('pathLength', '100');
    if (ranged) { path.setAttribute('d', `M${a.x},${a.y - 20} L${b.x},${b.y - 20}`); }
    else { const bow = Math.min(60, len * .45) * (e.src % 2 ? 1 : -1), c1x = (a.x + b.x) / 2 + nx * bow, c1y = (a.y + b.y) / 2 + ny * bow - 25; path.setAttribute('d', `M${a.x + dx * .15},${a.y + dy * .15 - 30} Q${c1x},${c1y} ${b.x + dx * .12},${b.y + dy * .12 - 5}`); }
    svg.append(path);
    if (ranged) { const dot = document.createElementNS(ns, 'circle'); dot.setAttribute('r', hp ? 7 : 5); dot.setAttribute('cx', 0); dot.setAttribute('cy', 0); dot.style.setProperty('--dx', dx + 'px'); dot.style.setProperty('--dy', dy + 'px'); dot.setAttribute('transform', `translate(${a.x},${a.y - 20})`); dot.style.offsetPath = `path('M0,0 L${dx},${dy}')`; svg.append(dot); }
    this.add(svg, 520);
  }
  on_hit(e) {
    this.attackTrail(e);
    const p = this.pos(e.dst), hp = e.kind === 'hp', col = hp ? '#ffb347' : '#6fb4ff';
    this.at('fx-flash' + (hp ? '' : ' brv'), p, 450);
    if (hp) { this.at('fx-slash', p, 400, { '--rot': (-30 + Math.random() * 60) + 'deg' }); this.add(h('div', { class: 'fx-edge' }), 520); this.shake(); this.burst(p, 18, { col: ['#fff', '#ffd27a', '#ff9a3c'], speed: 420, size: 7, life: .6, g: 300 }); }
    else this.burst(p, 7, { col: ['#fff', '#a8d4ff'], speed: 260, size: 5, life: .4, g: 200 });
    { const mv = hp ? (this.lastMove && this.lastMove[e.src]) : null, bm = this.lastBrvMove && this.lastBrvMove[e.src], okm = (m) => m && e.t - m.t <= (hp ? MOVE_WINDOW : 3) && e.t >= m.t;   // a BRV move name only labels hits of the next 3 s
      spawnPop(this, e, okm(mv) ? mv.name : okm(bm) && (hp ? bm.type === 1 : bm.type !== 1) ? bm.name : ''); }   // damage popup over the victim (fx/dmgpop.js)
    this.hud && this.hud.flash(e.dst, 'hit');
    { const cs = this.session && this.session.sample && this.session.sample(); if (cs && cs.cine && e.src === cs.cine.a) this.cine.flash(); }   // EX Burst hits flash the cinematic
    if (this.viewer.hitSpark) this.viewer.hitSpark(e.dst, hp);
  }
  on_brvBreak(e) {
    const p = this.pos(e.dst), f = this.fighter(e.dst);
    this.burst(p, 46, { col: ['#fff', '#9fd0ff', '#5b8cff', '#d8eaff'], speed: 520, size: 12, life: 1.3, type: 'shard', up: 160, g: 700 });
    this.at('fx-ring', p, 850, { '--c': '#7fc3ff' }); this.at('fx-flash brv', p, 450);
    const s = this.session && this.session.sample && this.session.sample();
    if (!(s && s.cine)) this.showBanner('break', 'BREAK', f ? charName(f.charId) : '', 1400, 'brvBreak');   // (never over an EX Burst scene)
    this.shake();
    if (this.viewer.shatter) this.viewer.shatter(e.dst);
  }
  on_ko(e) {
    const f = this.fighter(e.dst), final = this.isFinal(e.dst), p = this.pos(e.dst);
    // every KO shows for its own fighter (also several in one tick): burst, flash, shake, HUD card
    this.burst(p, 30, { col: ['#fff', '#ff8a8a', '#ffd0d0'], speed: 480, size: 7, life: 1, g: 250 }); this.shake(); this.at('fx-flash', p, 450);
    this.hud && this.hud.flash(e.dst, 'hit');
    if (e.member) return;                                  // an earlier KO of the same attacker and tick: the last one presents the whole group
    if (e.multi) { playMultiKo(this, e); return; }         // double / triple ... KO (fx/multiko_fx.js)
    this.slow(final ? 0.18 : 0.3, final ? 2300 : 1300);
    this.vig.className = 'fx-vignette on gray'; clearTimeout(this._vt); this._vt = setTimeout(() => { this.vig.className = 'fx-vignette'; }, final ? 2600 : 1500);
    // simultaneous KOs by different attackers (or an unknown one): the banners come one after the other so both are readable
    const now = performance.now(), wait = Math.max(0, (this._koNext || 0) - now); this._koNext = now + wait + 1000;
    this._later(() => this.showBanner('ko', final ? 'FINISH' : 'K.O.', f ? charName(f.charId) + ' falls' : '', final ? 2400 : 1500, 'ko'), wait);
  }
  isFinal(dst) {
    const m = this.match, f = m.fighters[dst]; if (!f) return false;
    const s = this.session.sample(); if (!s) return false;
    const mates = m.fighters.map((x, i) => [x, i]).filter(([x, i]) => x.team === f.team && i !== dst);
    if (mates.some(([, i]) => !s.fighters[i].ko)) return false;
    const teamsAlive = new Set(m.fighters.filter((x, i) => i !== dst && !s.fighters[i].ko).map((x) => x.team));
    teamsAlive.delete(f.team); return teamsAlive.size <= 1;
  }
  on_exOn(e) {
    const p = this.pos(e.src); this.at('fx-ring', p, 850, { '--c': '#ffd86a' });
    this.burst(p, 24, { col: ['#fff6c8', '#ffd86a', '#ffb02e'], speed: 220, size: 6, life: 1.2, up: 260, g: -120 });
    this.word(e.src, 'EX MODE');
    this.hud && this.hud.flash(e.src, 'hit');
  }
  on_exBurst(e) {   // the cinematic itself is state based (fx/exburst.js, driven by the stream's burst window); this adds the opening flash and ring
    this.top.querySelectorAll('.fx-banner').forEach((b) => b.remove()); this.banner = { until: performance.now() + 1400, pri: 4 };
    this.cine.flash(); this.at('fx-ring', this.pos(e.src), 850, { '--c': '#ffd86a' });
  }
  on_summon(e) {
    const i = (e.summon || 0) % SUMMONS.length, f = this.fighter(e.src), left = !f || f.team === 0;
    this.add(h('div', { class: 'fx-card ' + (left ? 'l' : 'r'), style: { '--sc': SUMMON_COL[i] } }, h('div', { class: 'cf' }, h('div', { class: 'ci' }, h('span', { class: 'cs' }, 'SUMMON'), h('span', { html: cardSvg(i) }), h('span', { class: 'cn' }, SUMMONS[i])))), 2650);
  }
  on_assist(e) {
    const f = this.fighter(e.src), left = !f || f.team === 0;
    this.add(h('div', { class: 'fx-assist ' + (left ? 'l' : 'r') }, h('div', null, h('b', null, 'ASSIST'), h('small', null, f ? charName(f.charId) : ''))), 1950);
  }
  /** HP attack name plate (the game's own banner: navy plate, white serif name, top centre). One at a time; no name, no banner. */
  /** the attack the fighter just started (BRV_MOVE event, name from the player's own game data): remembered for the next hits' popups and log rows */
  on_brvMove(e) { const name = (e.name || '').trim(); if (name) (this.lastBrvMove || (this.lastBrvMove = {}))[e.src] = { name, t: e.t, type: e.type | 0 }; }
  on_hpMove(e) {
    const name = (e.name || '').trim(); if (!name) return;
    (this.lastMove || (this.lastMove = {}))[e.src] = { name, t: e.t };
    { const cs = this.session && this.session.sample && this.session.sample(); if (cs && cs.cine && e.src === cs.cine.a) return; }   // during an EX Burst the cinematic shows the title
    this.top.querySelectorAll('.fx-move').forEach((b) => { b.remove(); this.live.delete(b); });
    const f = this.fighter(e.src);
    // retail's banner style, above the player who used the move (above the name tag), following the fighter; hidden when the fighter is off screen
    const el = h('div', { class: 'fx-move', 'data-src': e.src, style: { '--tc': f ? fighterColor(this.match, f) : '#9bb8ff', '--dur': '2200ms' }, role: 'presentation' }, h('b', null, name));
    (this.moves || (this.moves = new Map())).set(el, e.src); this.add(el, 2250); setTimeout(() => this.moves.delete(el), 2300); this.placeMoves();
  }
  /** a short event word (EX MODE, CHASE ...) over a fighter's name tag; it follows the fighter like the move names */
  word(slot, text) {
    const f = this.fighter(slot), el = this.add(h('div', { class: 'fx-tag', style: { '--tc': f ? fighterColor(this.match, f) : '#9bb8ff' } }, text), 1450);
    (this.moves || (this.moves = new Map())).set(el, slot); setTimeout(() => this.moves.delete(el), 1500); this.placeMoves();
  }
  /** keeps the move names and event words over their fighters' name tags, stacked upwards (called every frame) */
  placeMoves() {
    if (!this.moves) return;
    const used = {};
    for (const [el, slot] of this.moves) { const a = this.viewer && this.viewer.tagAnchor ? this.viewer.tagAnchor(slot) : null; if (!a) { el.style.visibility = 'hidden'; continue; }
      const hw = (el.offsetWidth || 0) / 2 + 4; el.style.visibility = ''; el.style.left = Math.round(Math.max(hw, Math.min(this.w - hw, a.x))) + 'px'; el.style.top = Math.round(a.y - 4 - (used[slot] || 0)) + 'px'; used[slot] = (used[slot] || 0) + el.offsetHeight + 4; }
  }
  on_tagIn(e) {
    const f = this.fighter(e.src), out = e.dst >= 0 ? this.fighter(e.dst) : null, was = e.charFrom && f && e.charFrom !== f.charId ? e.charFrom : 0;   // (charFrom: the character that stood in the slot before, newer streams)
    this.showBanner('tag', 'TAG IN', f ? (out ? `${charName(out.charId)}  →  ${charName(f.charId)}` : was ? `${charName(was)}  →  ${charName(f.charId)}` : charName(f.charId)) : '', 1500, 'tagIn');
    this.at('fx-ring', this.pos(e.src), 850, { '--c': '#6be2a4' });
  }
  on_wallRush(e) {
    const p = this.pos(e.dst);
    this.add(h('div', { class: 'fx-lines rush', style: { '--cx': p.x + 'px', '--cy': p.y + 'px', '--dur': '900ms' } }), 950);
    this.word(e.dst, 'WALL RUSH'); this.shake();
  }
  on_chase(e) {
    if (!chasePlausible(this.session, this.match, e, this._chaseMemo || (this._chaseMemo = {}))) return;
    if (this.level === 'full') {   // speed lines that follow BOTH fighters (drawn in update): with a stream that sends chase ends (newer clients) they last until the chase_end event (20 s at most), else 1.6 s
      const list = this.streaks || (this.streaks = []), mine = list.find((s) => s.a === e.src && s.b === e.dst && s.open);
      if (!mine) list.push({ a: e.src, b: e.dst, t: 0, max: this.session && this.session.chaseEnds ? 20 : 1.6, open: !!(this.session && this.session.chaseEnds) });
    }
    this.word(e.src, 'CHASE');
  }
  /** the chase is over: its speed lines fade out */
  on_chaseEnd(e) { for (const s of this.streaks || []) if (s.a === e.src && s.b === e.dst && s.open) { s.open = false; s.max = s.t + 0.5; } }
  on_exCore(e) {
    const p = this.pos(e.src), plate = this.hud && this.hud.plates[e.src] && this.hud.plates[e.src].el.querySelector('.rp-ex');
    const sr = this.stage.getBoundingClientRect(), pr = plate ? plate.getBoundingClientRect() : null;
    const dx = pr ? pr.left + pr.width / 2 - sr.left - p.x : 0, dy = pr ? pr.top + pr.height / 2 - sr.top - p.y : -100;
    this.at('fx-core', p, 950, { '--dx': dx + 'px', '--dy': dy + 'px' }); this.at('fx-ring', p, 850, { '--c': '#ffd86a' });
    this.burst(p, 12, { col: ['#fff6c8', '#ffd86a'], speed: 160, size: 5, life: .8, g: -60 });
    setTimeout(() => this.hud && this.hud.flash(e.src, 'hit'), 800);
  }
  on_end(e) { /* the page shows the result screen after the clock reaches the end */ }

  /* ---------------------------------------------------------------- result screen */
  showResult(result, { onReplay, onBack } = {}) {
    if (this.stage.querySelector('.result')) return;
    const m = this.match, win = result ? result.winner : -1, team = m.teams[win];
    const names = m.fighters.filter((f) => f.team === win).map((f) => charName(f.charId)).join(' & ');
    const rows = m.fighters.map((f, i) => {
      const st = (result && result.stats && result.stats.find((x) => x.slot === i)) || {};
      return h('tr', { class: f.team === win ? 'win' : '' }, h('td', { style: { color: fighterColor(m, f) } }, faceIcon(f.charId, f.costume), charName(f.charId), f.human && f.player ? [' ', playerTag(f)] : null), h('td', { class: 'num' }, st.kills ?? '-'), h('td', { class: 'num' }, st.breaks ?? '-'), h('td', { class: 'num' }, st.damage != null ? fmtNum(st.damage) : '-'), h('td', { class: 'num' }, st.hp != null ? fmtNum(st.hp) : '-'));
    });
    const el = h('div', { class: 'result', role: 'dialog', 'aria-label': 'Match result' }, h('div', { class: 'result-in' },
      h('div', { class: 'sub' }, `${modeName(m.mode)}${result && result.reason === 'time' ? ' · time up' : ''}`),
      h('h2', null, win >= 0 ? winLettering() : 'DRAW'), h('div', { class: 'sub', style: { color: team ? team.color : 'var(--crystal)' } }, names),
      h('div', { class: 'plate' }, h('div', { class: 'plate-in', style: { padding: '8px 14px' } }, h('table', { class: 'data' },
        h('thead', null, h('tr', null, h('th', null, 'Fighter'), ['KOs', 'Breaks', 'Damage', 'HP left'].map((t) => h('th', { style: { textAlign: 'right' } }, t)))), h('tbody', null, rows)))),
      h('div', { class: 'acts' }, onReplay ? h('button', { class: 'btn primary', onclick: () => { el.remove(); onReplay(); } }, 'Watch replay') : null, h('a', { class: 'btn', href: '#/' }, 'Live matches'), h('a', { class: 'btn', href: '#/history' }, 'History'))));
    this.stage.append(el); el.querySelector('.btn').focus({ preventScroll: true });
    this.burst({ x: this.w / 2, y: this.h * 0.3 }, 60, { col: ['#fff6c8', '#ffd86a', '#9fd0ff'], speed: 380, size: 8, life: 2.2, type: 'shard', g: 160 });
  }
  dispose() { (this._tm || []).forEach(clearTimeout); this.cine.dispose(); clearTimeout(this._vt); this._ro.disconnect(); this.canvas.remove(); this.top.remove(); }
}
