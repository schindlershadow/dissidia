// The match viewer widget: stage (3D or 2D) + HUD + effects + controls. Used by the live page, the replay page and local files.
import { buildEnd } from './endscreen.js';
import { sidesOf } from './common.js';
import { rivalStrip, battleContext } from './rivals.js';
import { stageArt } from '../art.js';
import { matchIntro } from './intro.js';
import { h, fmtClock, icon } from './dom.js';
import { Session } from '../session.js';
import { Hud } from './hud.js';
import { EventLog } from './eventlog.js';
import { DetailsPanel, hasDetails } from './details.js';
import { MatchAudio } from '../audio/player.js';
import { musicPicker } from '../audio/musicpick.js';
import { BanterLayer } from '../banter/ui.js';
import { Fx } from '../fx/engine.js';
import { Viewer2D } from '../view2d/index.js';
import { Governor, knobs } from '../quality.js';
import { settings, set, use3D, fxLevel, onSettings, webglOK, reducedMotion } from '../settings.js';
import { fighterColor, nameScope, charName, modeName, stageName, serialiseReplay } from '../protocol.js';
import { charIdAt } from '../chartrack.js';
import { VICTORY_CAM } from '../banter/lines.js';

const VICTORY_LEN = 400 / 30;   // the game's victory camera: 140 frames towards the winner, then a slow round of 260 (a few characters' are up to 60 longer)
const MARK_KINDS = ['ko', 'brvBreak', 'exBurst', 'exOn', 'summon', 'assist', 'tagIn', 'wallRush', 'exCore', 'end'];
const MARK_LABEL = { ko: 'K.O.', brvBreak: 'BRV break', exBurst: 'EX burst', exOn: 'EX mode', summon: 'Summon', assist: 'Assist', tagIn: 'Tag in', wallRush: 'Wall rush', exCore: 'EX core', end: 'Finish' };
// one colour per kind (scrub bar markers and legend share it; EX mode and EX burst must not look alike; EX burst is also a star, the others diamonds)
export const MARK_COLOR = { ko: '#ff6a6a', brvBreak: '#7fc3ff', exBurst: '#ffd86a', exOn: '#ff7ad9', summon: '#c58bff', assist: '#4fd1c5', tagIn: '#6be2a4', wallRush: '#ff9a4a', exCore: '#fff4cf', end: '#ffffff' };
const MARK_HINT = { ko: 'a fighter was knocked out', brvBreak: 'a fighter\'s BRV was broken', exBurst: 'EX Burst finisher (cinematic)', exOn: 'EX Mode switched on', summon: 'a summon was called', assist: 'an assist was called', tagIn: 'a fighter tagged in', wallRush: 'wall rush', exCore: 'EX core picked up', end: 'match finished' };
export { MARK_KINDS, MARK_LABEL };

const fighterLine = (match) => match.fighters.map((f) => charName(f.charId) + (f.human && f.player ? ` (${f.player})` : '')).join('  vs  ');

/** two sides of players: their names; a crowd or CPUs only: what kind of battle it is */
function headline(match) {
  const names = sidesOf(match).map((s) => s.fs.filter((f) => f.human && f.player));
  if (names.length !== 2 || names.some((n) => !n.length || n.length > 2)) return [modeName(match.mode)];
  return names.flatMap((fs, i) => [i ? h('span', { class: 'ag' }, ' against ') : null, h('span', { style: { color: fighterColor(match, fs[0]) } }, fs.map((f) => f.player).join(' and '))]).filter(Boolean);
}

export class MatchView {
  constructor(root, { match, session, mode, stored }) {
    this.unscope = nameScope(match);
    this.root = root; this.match = match; this.session = session; this.mode = mode;   // 'live' | 'replay'
    this.after = stored ? battleContext(match) : null;   // (stored = a battle from the site's list: asked now, so the end screen has it when it opens)
    const hl = headline(match), plain = hl.length === 1 && typeof hl[0] === 'string';
    this.cam = settings().camera; this.focus = 0; this.disposed = false; this.last = performance.now(); this.feedN = 0;
    this.stage = h('div', { class: 'stage', 'data-stage': match.stage });
    this.frame = h('div', { class: 'stage-frame' }, this.stage);
    this.statusEl = h('div', { class: 'notice' }, h('b', null, 'Connecting'), h('small', null, 'waiting for the first frames'));
    this.stage.append(this.statusEl);
    this.hud = new Hud(match); this.stage.append(this.hud.el);
    matchIntro(this.stage, this.frame, match);
    this.camBar = h('div', { class: 'cambar', role: 'toolbar', 'aria-label': 'Camera and view' }); this.stage.append(this.camBar);
    this.feed = h('div', { class: 'sr-only', 'aria-live': 'polite' });
    this.title = h('div', { class: 'page-head mt' }, h('div', { class: 'mt-head' }, stageArt(match.stage), h('div', null, mode === 'live' ? h('span', { class: 'badge live mt-live' }, h('i'), 'Live') : null, h('h1', null, ...hl),
      h('p', { class: 'sub-fighters' }, fighterLine(match)), h('p', { class: 'sub-where' }, [plain ? null : modeName(match.mode), stageName(match.stage), stored && match.startedAt ? new Date(match.startedAt).toLocaleDateString(undefined, { year: 'numeric', month: 'short', day: 'numeric' }) : null].filter(Boolean).join(', ')),
      match.mode === 'group' ? h('p', { class: 'sub-room' }, `Group Battle room of ${match.roomSize || '?'}`, match.watchers && match.watchers.length ? ` · watching: ${match.watchers.join(', ')}` : '') : null)));
    root.append(this.title, h('div', { class: 'match-wrap' }, this.frame, this.feed));
    if (mode === 'replay') this.buildReplayBar();
    this.log = new EventLog({ match, session, getMode: () => this.mode }); this.wrap = root.querySelector('.match-wrap');
    this.rail = h('div', { class: 'rail' }, mode === 'replay' && match.id != null ? rivalStrip(match) : null, this.log.el); this.wrap.append(this.rail);   // beside the picture on a wide screen, under it on others
    this.music = musicPicker(); this.wrap.append(this.music.el);   // under the match log
    this.details = hasDetails(match) ? new DetailsPanel(match) : null; if (this.details) this.wrap.append(this.details.el);   // rules + builds (ui/details.js)
    this.fx = null; this.viewer = null;
    this.gov = new Governor(() => this.applyQuality());
    this.unsubSettings = onSettings((st) => { if (this.fx) this.fx.setLevel(fxLevel()); if (st.quality !== this._q) { this._q = st.quality; this.applyQuality(); } });
    this.session.on((e) => { if (this.fx) { if (e.k === '_seek') this.fx.clear(); else this.fx.trigger(e); } if (this.viewer && this.viewer.event && e.k !== '_seek') this.viewer.event(e); this.announce(e); });
    this.audio = new MatchAudio({ session, match, mode, viewer: () => this.viewer, stage: () => this.stage });   // audio/: sounds in step with the session clock
    this.audio.note = (t) => this.music.note(t);
    this.banter = new BanterLayer(this);   // banter/: the intro (camera, nameplates, captions, voice) and tag-in lines
    this.buildCamBar();
    this.unChar = this.session.onChar((i, ch, jump) => { if (this.fighterSel && this.fighterSel.options[i]) this.fighterSel.options[i].textContent = charName(ch); if (this.viewer && this.viewer.charChanged) this.viewer.charChanged(i, ch, jump); });   // chartrack.js: a tag-in / replacement changed the slot's character
    this.mountViewer(use3D() ? '3d' : '2d');
    this.initFit(); this.initPhoneFit();
    this.keys = (e) => this.onKey(e); addEventListener('keydown', this.keys);
    document.addEventListener('visibilitychange', this._vis = () => this.syncWake());
    this.raf = requestAnimationFrame((t) => this.loop(t));
    if (window.__spectator) window.__spectator.view = this;   // test hook
  }
  announce(e) {
    if (!MARK_LABEL[e.k] || e.k === 'exCore' || e.k === 'end') return;
    const f = this.match.fighters[e.dst ?? e.src]; if (!f) return;
    this.feed.textContent = `${MARK_LABEL[e.k]}: ${charName(f.charId)}`;
  }
  applyQuality() { if (this.viewer && this.viewer.applyQuality) this.viewer.applyQuality(); if (this.fx) this.fx.resize(); this.stage.dataset.quality = String(knobs().level); }
  async mountViewer(kind) {
    const token = this._tok = (this._tok || 0) + 1;
    if (this.viewer) { this.viewer.dispose(); this.viewer = null; }
    this.stage.querySelector('.fallback-note')?.remove();
    let v = null;
    if (kind === '3d') {
      try { const mod = await import('../view3d/index.js'); if (token !== this._tok || this.disposed) return; v = await mod.create3D(this.stage, this.match, { camera: this.cam, session: this.session }); }
      catch (err) { console.warn('3D viewer unavailable, using 2D:', err); this.stage.append(h('div', { class: 'badge ghost fallback-note', style: { position: 'absolute', left: '14px', bottom: '12px', zIndex: 6 } }, '3D unavailable: showing the 2D map')); v = null; }
    }
    if (token !== this._tok || this.disposed) { if (v) v.dispose(); return; }
    if (!v) v = new Viewer2D(this.stage, this.match, { camera: this.cam === 'arena' ? 'follow' : this.cam });
    this.viewer = v; v.grow(); v.setCamera(this.cam, this.focus); v.onFree = () => { this.cam = 'free'; set({ camera: 'free' }); this.refreshCamBar(); };
    if (!this.fx) this.fx = new Fx(this.stage, { match: this.match, viewer: v, hud: this.hud, session: this.session, level: fxLevel() }); else this.fx.viewer = v;
    this.stage.dataset.viewer = v.kind; this.applyQuality();
    this.refreshCamBar();
  }
  /** the match got more fighters (Session.grow): plates, camera list and the viewer follow without a restart */
  grow() {
    const hud = new Hud(this.match); this.hud.el.replaceWith(hud.el); this.hud = hud; if (this.fx) this.fx.hud = hud;
    for (let i = this.fighterSel.options.length; i < this.match.fighters.length; i++) this.fighterSel.append(h('option', { value: i }, charName(this.match.fighters[i].charId)));
    this.title.querySelector('.sub-fighters').replaceChildren(fighterLine(this.match));
    if (this.viewer) this.viewer.grow();
  }
  buildCamBar() {
    const b = (label, fn, extra = {}) => h('button', { class: 'btn small', type: 'button', onclick: fn, ...extra }, label);
    this.viewBtn = b('3D', () => { const to = this.viewer && this.viewer.kind === '3d' ? '2d' : '3d'; set({ renderer: to }); this.mountViewer(to === '3d' && webglOK() ? '3d' : '2d'); }, { 'aria-label': 'Switch between 3D and 2D view' });
    this.camBtns = [['follow', 'Follow'], ['free', 'Free'], ['fighter', 'Fighter']].map(([k, l]) => b(l, () => this.setCam(k), { 'data-cam': k, 'aria-pressed': 'false' }));
    this.fighterSel = h('select', { 'aria-label': 'Fighter to follow', class: 'btn small', style: { appearance: 'none', minWidth: '100px' } }, this.match.fighters.map((f, i) => h('option', { value: i }, charName(f.charId))));
    this.fighterSel.addEventListener('change', () => { this.focus = +this.fighterSel.value; this.setCam('fighter'); });
    this.fsBtn = h('button', { class: 'btn small cam-keep fs-btn', type: 'button', 'aria-label': 'Fullscreen', onclick: () => this.toggleFs(), html: icon.full });
    this.menuBtn = h('button', { class: 'btn small cam-keep menu-btn', type: 'button', 'aria-label': 'Camera and view options', 'aria-expanded': 'false', onclick: () => { const o = this.camBar.classList.toggle('open'); this.menuBtn.setAttribute('aria-expanded', String(o)); this.poke(); }, html: icon.cam });
    this.camBar.append(this.menuBtn, this.viewBtn, ...this.camBtns, this.fighterSel, this.fsBtn);
    document.addEventListener('fullscreenchange', this._fs = () => { if (!document.fullscreenElement && this.fsMode === 'native') this.setFs(false); else if (document.fullscreenElement === this.frame) this.setFs(true, 'native'); });
    addEventListener('resize', this._rs = () => this.updateCompact()); addEventListener('orientationchange', this._rs);
    this._cro = new ResizeObserver(() => this.updateCompact()); this._cro.observe(this.stage); this.updateCompact();
    for (const ev of ['pointermove', 'pointerdown', 'keydown', 'touchstart']) this.frame.addEventListener(ev, () => this.poke(), { passive: true });
  }
  /** The stage gets the height that is really left in the window: what is above it (header, disc banner, title) and a replay's controls below it change, so they are measured (--player-top, match.css) */
  initFit() {
    this.fitTop = () => { if (this.disposed || this.fsOn) return; const top = this.frame.getBoundingClientRect().top + scrollY; this.wrap.style.setProperty('--player-top', Math.ceil(top + (this.bar ? this.bar.offsetHeight + 14 : 0) + 12) + 'px'); };
    this._fro = new ResizeObserver(this.fitTop);
    for (const e of [document.querySelector('header.top'), document.getElementById('iso-banner'), this.title, this.bar]) if (e) this._fro.observe(e);
    this.fitTop();
  }
  /** Phones: the whole player must be on screen. --fit-h (css) = the visible viewport minus the sticky header
   * (visualViewport: the moving browser bars), the frame is scrolled to the top of the page on mount / rotation, and
   * turning to landscape (or tapping play / fullscreen) goes fullscreen.
   * No orientation lock: fullscreen keeps however the phone is held. */
  initPhoneFit() {
    this.coarse = matchMedia('(pointer: coarse)').matches; if (!this.coarse) return;
    const root = document.documentElement, vv = window.visualViewport;
    this.fit = () => {
      if (this.disposed) return; const hdr = document.querySelector('header.top'), vh = (vv ? vv.height : innerHeight), hh = hdr ? hdr.getBoundingClientRect().height + (parseFloat(getComputedStyle(hdr).top) || 0) : 0;   // (its first row scrolls away: sticky at a negative top)
      root.style.setProperty('--fit-h', Math.max(160, Math.floor(vh - hh - 6)) + 'px'); root.style.setProperty('--hdr-h', Math.ceil(hh) + 'px');
    };
    this.fit(); if (vv) vv.addEventListener('resize', this.fit); addEventListener('resize', this.fit);
    this._rot = () => {
      this.fit(); const land = innerWidth > innerHeight;
      if (land && !this.fsOn && !this._fsDeclined && this.viewer) { if (navigator.userActivation && navigator.userActivation.isActive) this.toggleFs(); else this.setFs(true, 'pseudo'); }
      else if (!this.fsOn) requestAnimationFrame(() => this.scrollToPlayer());
    };
    addEventListener('orientationchange', this._rot); if (screen.orientation && screen.orientation.addEventListener) screen.orientation.addEventListener('change', this._rot);
    requestAnimationFrame(() => this.scrollToPlayer());
    this.frame.style.scrollMarginTop = 'var(--hdr-h, 0px)';
  }
  scrollToPlayer() { if (this.disposed || this.fsOn) return; const r = this.frame.getBoundingClientRect(), hh = parseFloat(getComputedStyle(document.documentElement).getPropertyValue('--hdr-h')) || 0; const c = this.bar && this.playBtn.getBoundingClientRect();   // (a replay: its buttons too)
    if (r.top < hh - 1 || Math.max(r.bottom, c ? c.bottom : 0) > (window.visualViewport ? visualViewport.height : innerHeight) + 1) this.frame.scrollIntoView({ block: 'start' }); }
  /** phones / short viewports: one-line HUD plates at the top, camera row collapsed behind a menu button */
  updateCompact() {
    const r = this.stage.getBoundingClientRect(); const c = r.width < 700 || r.height < 430;
    this.stage.classList.toggle('compact', c); this.stage.classList.toggle('portrait', r.height > r.width);
    if (!c) this.camBar.classList.remove('open');
    // the plates keep to a centred 16:9 area, a little in from its sides: on a wide player they would sit far from the fight
    if (r.width && r.height) { const box = Math.min(r.width, r.height * 16 / 9); this.stage.style.setProperty('--hud-in', Math.round((r.width - box) / 2 + box * .04) + 'px'); }
  }
  /** fullscreen overlay controls: shown on input, hidden after ~3 s */
  poke() {
    if (!this.fsOn) return; this.frame.classList.remove('idle'); clearTimeout(this._idle);
    this._idle = setTimeout(() => { if (!this.camBar.matches(':focus-within') && !this.camBar.classList.contains('open')) this.frame.classList.add('idle'); else this.poke(); }, 3000);
  }
  toggleFs() {
    if (this.fsOn) { if (this.fsMode === 'native' && document.fullscreenElement) { document.exitFullscreen().catch(() => this.setFs(false)); } else this.setFs(false); return; }
    const el = this.frame, rq = el.requestFullscreen || el.webkitRequestFullscreen;
    if (rq) { try { const r = rq.call(el); if (r && r.then) r.then(() => this.setFs(true, 'native'), () => this.setFs(true, 'pseudo')); else this.setFs(true, 'native'); } catch { this.setFs(true, 'pseudo'); } }
    else this.setFs(true, 'pseudo');   // iPhone Safari has no Fullscreen API: the frame is fixed to the viewport instead
  }
  setFs(on, mode) {
    if (on === !!this.fsOn && (!on || mode === this.fsMode)) return;
    this.fsOn = on; this.fsMode = on ? mode : null; if (this.coarse && !on) { this._fsDeclined = true; requestAnimationFrame(() => { this.fit(); this.scrollToPlayer(); }); }
    this.frame.classList.toggle('fs-on', on); this.frame.classList.toggle('pfs', on && mode === 'pseudo'); document.documentElement.classList.toggle('pfs-lock', on && mode === 'pseudo');
    if (on) { this.frame.append(this.camBar); if (this.bar) { this.bar.classList.add('fs-bar'); this.frame.append(this.bar); } this.poke(); }
    else { clearTimeout(this._idle); this.frame.classList.remove('idle'); this.stage.append(this.camBar); this.camBar.classList.remove('open'); if (this.bar) { this.bar.classList.remove('fs-bar'); this.root.querySelector('.match-wrap').insertBefore(this.bar, this.rail || null); } }
    this.fitTop(); this.updateCompact(); if (this.viewer && this.viewer.resize) this.viewer.resize();
    requestAnimationFrame(() => { this.updateCompact(); if (this.viewer && this.viewer.resize) this.viewer.resize(); });
  }
  refreshCamBar() {
    this.camBtns.forEach((bt) => bt.setAttribute('aria-pressed', String(bt.dataset.cam === this.cam)));
    this.viewBtn.textContent = this.viewer && this.viewer.kind === '3d' ? '2D map' : webglOK() ? '3D' : '3D n/a'; this.viewBtn.disabled = !webglOK();
    this.fighterSel.style.display = this.cam === 'fighter' ? '' : 'none';
  }
  setCam(k) { this.cam = k; set({ camera: k }); if (this.viewer) this.viewer.setCamera(k, this.focus); this.refreshCamBar(); }
  onKey(e) {
    if (/INPUT|SELECT|TEXTAREA/.test(document.activeElement && document.activeElement.tagName)) return;
    if (e.key === 'c') { const order = ['follow', 'free', 'fighter']; this.setCam(order[(order.indexOf(this.cam) + 1) % 3]); }
    else if (/^[0-9]$/.test(e.key) && (+e.key || 10) <= this.match.fighters.length) { this.focus = (+e.key || 10) - 1; this.fighterSel.value = this.focus; this.setCam('fighter'); }
    else if (e.key === 'f') this.fsBtn.click();
    else if (e.key === 'Escape' && this.fsOn && this.fsMode === 'pseudo') this.setFs(false);
    else if (this.mode === 'replay') {
      if (e.key === ' ') { e.preventDefault(); this.togglePlay(); } else if (e.key === 'ArrowRight') this.session.seek(this.session.clock + 5); else if (e.key === 'ArrowLeft') this.session.seek(this.session.clock - 5);
      else if (e.key === '.') { this.session.paused = true; this.session.seek(this.session.clock + 1 / this.session.fps); } else if (e.key === ',') { this.session.paused = true; this.session.seek(this.session.clock - 1 / this.session.fps); }
    }
  }

  /* ------------------------------------------------------------ replay bar */
  buildReplayBar() {
    const s = this.session;
    this.playBtn = h('button', { class: 'btn small', type: 'button', 'aria-label': 'Play or pause', html: icon.pause, onclick: () => this.togglePlay() });
    this.stepBtn = h('button', { class: 'btn small', type: 'button', 'aria-label': 'Step one frame', html: icon.step, onclick: () => { s.paused = true; this.syncPlay(); s.seek(s.clock + 1 / s.fps); } });
    this.speedSel = h('select', { 'aria-label': 'Playback speed' }, [0.25, 0.5, 1, 2, 4].map((v) => h('option', { value: v }, v + 'x'))); this.speedSel.value = 1;
    this.speedSel.addEventListener('change', () => { s.speed = +this.speedSel.value; });
    this.tcode = h('span', { class: 'tcode' }, '0:00 / 0:00');
    this.track = h('div', { class: 'track' }); this.fill = h('div', { class: 'fill' }); this.knob = h('div', { class: 'knob' });
    this.seekEl = h('div', { class: 'seek', role: 'slider', tabindex: '0', 'aria-label': 'Seek', 'aria-valuemin': 0, 'aria-valuemax': 100, 'aria-valuenow': 0 }, this.track, this.fill, this.knob);
    this.marks = h('div'); this.tip = h('span', { class: 'seek-tip', 'aria-hidden': 'true' }); this.seekEl.append(this.marks, this.tip);
    const seekTo = (ev) => { const r = this.seekEl.getBoundingClientRect(); const k = Math.min(1, Math.max(0, (ev.clientX - r.left) / r.width)); s.seek(s.t0 + k * (s.duration - s.t0)); };
    this.seekEl.addEventListener('pointermove', (ev) => { const r = this.seekEl.getBoundingClientRect(), k = Math.min(1, Math.max(0, (ev.clientX - r.left) / r.width)); this.tip.style.left = k * 100 + '%'; this.tip.textContent = fmtClock(k * (s.duration - s.t0)); });   // the time under the pointer
    let dragging = false, from = null;   // (a press on a marker jumps to it, a drag that starts on one still seeks)
    this.seekEl.addEventListener('pointerdown', (ev) => { if (ev.target.closest('.mk')) { from = ev.clientX; return; } dragging = true; this.seekEl.setPointerCapture(ev.pointerId); seekTo(ev); });
    this.seekEl.addEventListener('pointermove', (ev) => { if (from != null && Math.abs(ev.clientX - from) > 5) { from = null; dragging = true; this.seekEl.setPointerCapture(ev.pointerId); } if (dragging) seekTo(ev); });
    for (const k of ['pointerup', 'pointercancel', 'pointerleave']) this.seekEl.addEventListener(k, () => { from = null; if (k !== 'pointerleave') dragging = false; });
    this.seekEl.addEventListener('keydown', (ev) => { const d = ev.key === 'ArrowRight' ? 5 : ev.key === 'ArrowLeft' ? -5 : ev.key === 'Home' ? -1e9 : ev.key === 'End' ? 1e9 : 0; if (d) { ev.preventDefault(); ev.stopPropagation(); s.seek(s.clock + d); } });
    const save = h('button', { class: 'btn small', type: 'button', 'aria-label': 'Save replay', onclick: () => this.saveReplay(), html: icon.save }, h('span', { class: 'lbl' }, ' Save'));
    this.restartBtn = h('button', { class: 'btn small', type: 'button', onclick: () => { s.paused = false; s.ended = false; s.seek(s.tMin); this.syncPlay(); } }, 'Restart');
    // two sides: the marks above the bar are the first side's, those below it the second's, and the legend says so; it lists only the kinds this battle has (buildMarks)
    const side = (t) => { const fs = this.match.fighters.filter((f) => f.team === t); return h('b', { style: { color: fs[0] ? fighterColor(this.match, fs[0]) : null } }, [...new Set(fs.map((f) => (f.human && f.player ? f.player : charName(f.charId))))].join(' / ')); };
    this.rowsNote = h('small', { class: 'lg-rows', hidden: true }, 'Above the bar: ', side(0), '. Below: ', side(1), '.');
    const legend = this.legend = h('div', { class: 'legend', role: 'list', 'aria-label': 'Timeline marker legend' }, ['ko', 'brvBreak', 'exOn', 'exBurst', 'summon', 'assist', 'tagIn', 'wallRush'].map((k) => h('span', { class: 'mk ' + k, role: 'listitem', 'data-k': k, title: MARK_HINT[k], style: { '--c': MARK_COLOR[k] } }, MARK_LABEL[k])), this.rowsNote);
    this.bar = h('div', { class: 'plate' }, h('div', { class: 'plate-in', style: { padding: 0 } }, h('div', { class: 'rbar' }, h('div', { class: 'ctrls' }, this.playBtn, this.stepBtn, this.speedSel, this.restartBtn), this.seekEl, h('div', { class: 'ctrls' }, this.tcode, save)), legend));
    this.root.querySelector('.match-wrap').insertBefore(this.bar, this.log ? this.log.el : null);
    this.buildMarks();
  }
  buildMarks() {
    const s = this.session; if (!this.marks) return; this.marks.replaceChildren();
    const dur = Math.max(0.001, s.duration - s.t0), two = this.match.teams.length === 2, seen = new Set(); let n = 0, low = true;
    for (const e of s.eventLog) {
      if (!MARK_KINDS.includes(e.k)) continue;
      const who = this.match.fighters[e.dst ?? e.src], label = `${MARK_LABEL[e.k]}${who ? ' ' + charName(who.charId) : ''} at ${fmtClock(e.t - s.t0)}`;
      seen.add(e.k);
      // a mark of no side (the end) takes the row the last side's mark is not on, so it never covers the K.O. beside it
      low = two ? (who ? who.team === 1 : !low) : !!(n++ % 2);
      const m = h('button', { class: `mk ${e.k}` + (low ? ' mk-low' : ''), type: 'button', title: label, 'aria-label': 'Jump to ' + label, 'data-kind': e.k, style: { left: ((e.t - s.t0) / dur * 100) + '%', '--c': MARK_COLOR[e.k] } });
      m.addEventListener('click', () => s.seek(Math.max(s.t0, e.t - 1.5))); this.marks.append(m);
    }
    for (const el of this.legend.children) if (el.dataset.k) el.hidden = !seen.has(el.dataset.k);
    this.rowsNote.hidden = !two || !seen.size;
  }
  togglePlay() { if (this.coarse && this.session.paused && !this.fsOn && !this._fsDeclined) this.toggleFs(); this.session.paused = !this.session.paused; if (!this.session.paused && this.session.clock >= this.session.duration - 0.05) { this.session.ended = false; this.session.seek(this.session.t0); } this.syncPlay(); }
  syncPlay() { if (this.playBtn) this.playBtn.innerHTML = this.session.paused ? icon.play : icon.pause; }
  saveReplay() {
    const blob = new Blob([serialiseReplay(this.match, this.session.frames)], { type: 'application/json' });
    const a = h('a', { href: URL.createObjectURL(blob), download: `dissidia-${this.match.id}.replay.json` }); document.body.append(a); a.click(); a.remove();
  }

  /* ------------------------------------------------------------ frame loop */
  /** Screen Wake Lock: held while a live match or a running replay is on screen and the tab is visible; released on pause / end / leaving. Silent when unsupported. */
  syncWake() {
    const s = this.session, want = !this.disposed && document.visibilityState === 'visible' && !s.ended && (this.mode === 'live' ? !s.endSeen || s.clock < s.duration - 0.05 : !s.paused) && s.frames.length > 0;
    if (want === !!this._wantWake && (!want || this.wake || this._wakeBusy)) return;
    this._wantWake = want;
    if (want) {
      if (!navigator.wakeLock || this.wake || this._wakeBusy) return; this._wakeBusy = true;
      navigator.wakeLock.request('screen').then((l) => { this._wakeBusy = false; if (this.disposed || !this._wantWake) { l.release().catch(() => {}); return; } this.wake = l; l.addEventListener && l.addEventListener('release', () => { if (this.wake === l) this.wake = null; }); }, () => { this._wakeBusy = false; });
    } else if (this.wake) { const l = this.wake; this.wake = null; l.release().catch(() => {}); }
  }
  loop(t) {
    if (this.disposed) return;
    this.syncWake();
    const dt = Math.min(0.1, (t - this.last) / 1000); if (this.gov) this.gov.frame(t - this.last, dt); this.last = t;
    const s = this.session;
    if (this.statusEl && s.frames.length) { this.statusEl.remove(); this.statusEl = null; }
    // a failing draw must never stop the loop (a thrown error here used to freeze the view for good): log once per kind, keep going
    const safe = (name, f) => { try { f(); } catch (err) { if (!this._errSeen) this._errSeen = new Set(); if (!this._errSeen.has(name + err.message)) { this._errSeen.add(name + err.message); console.error('spectator ' + name + ':', err); } } };
    safe('tick', () => s.tick(dt));
    const sample = s.sample();
    if (sample) {
      safe('hud', () => this.hud.update(sample, dt, this.mode === 'replay' ? s.t0 : 0));
      if (this.viewer) safe('view', () => this.viewer.render(sample, dt, s));
      if (this.fx) safe('fx', () => this.fx.update(dt));
      if (this.log) safe('log', () => this.log.update());
    }
    if (this.mode === 'replay' && s.frames.length) {
      const dur = s.duration - s.t0, k = dur > 0 ? Math.max(0, (s.clock - s.t0) / dur) : 0;
      this.fill.style.width = k * 100 + '%'; this.knob.style.left = k * 100 + '%'; this.seekEl.setAttribute('aria-valuenow', Math.round(k * 100));
      this.seekEl.setAttribute('aria-valuetext', fmtClock(s.clock - s.t0));
      const tc = `${fmtClock(Math.max(0, s.clock - s.t0))} / ${fmtClock(dur)}`; if (tc !== this._tc) { this.tcode.textContent = tc; this._tc = tc; }
      if (s.ended && !s.paused) { s.paused = true; this.syncPlay(); this.showEnd(); }
    }
    if (this.mode === 'live' && (s.endSeen || s.decided) && s.clock >= s.duration - 0.05 && !this.resultShown) this.showEnd();
    if (this.endVictory && (s.clock < s.duration - 0.2 || (s.live && !s.decided && !s.endSeen))) this.endVictory();   // the viewer went back into the fight
    this.raf = requestAnimationFrame((t2) => this.loop(t2));
  }
  /** The end of a fight: the game's victory scene for the winner (docs/battle-engine/finish.md): his own pose and camera, alone on the stage's finish spot, with the win music of his side. A click or a key goes on to the result. */
  showEnd() {
    if (this.resultShown) return; this.resultShown = true;
    const s = this.session, res = this.match.result, dec = s.decided, team = res ? res.winner : dec ? dec.winner : -1, last = s.frames[s.frames.length - 1];
    const cand = team >= 0 && !this.noResult ? this.match.fighters.map((f, i) => i).filter((i) => this.match.fighters[i].team === team) : [], up = cand.filter((i) => last && last.fighters[i] && !last.fighters[i].out && !last.fighters[i].ko);
    const hero = dec && up.includes(dec.by) ? dec.by : up.length ? up[0] : -1, v = this.viewer;
    if (hero < 0 || reducedMotion()) return this.showResult();
    const cam = !!(v && v.kind === '3d' && v.setBanterShot), fid = hero, fx = h('div', { class: 'victory-fx' + (cam ? '' : ' flat') }, h('div', { class: 'vf-glow', 'aria-hidden': 'true' }), h('div', { class: 'vf-title' }, h('b', null, 'Victory'), h('span', null, charName(charIdAt(this.match, hero, last.t)))));
    this.stage.append(fx); this.stage.classList.add('victory');
    let len = cam ? VICTORY_LEN : 3.4; const t0 = performance.now(), spot = cam && v.finishSpot ? v.finishSpot(last.f) : null, stop = this.audio && this.audio.victory ? this.audio.victory(charIdAt(this.match, fid, last.t), cam, last.f, (end) => { len = Math.max(len, end + 0.6); }) : null;
    const skip = (e) => {   // (a key is taken here before onKey(), which would start the replay again; the camera bar's buttons are clicks inside the stage)
      if (e.type === 'keydown') { if (!['Enter', ' ', 'Escape'].includes(e.key) || /INPUT|SELECT|TEXTAREA/.test(e.target && e.target.tagName)) return; e.preventDefault(); e.stopImmediatePropagation(); } else if (e.target.closest('button, a, select, .cambar')) return;
      if (performance.now() - t0 > 400) finish();
    };
    const finish = () => {
      if (!this._vic && !this._vicOn) return; this._vicOn = false; cancelAnimationFrame(this._vic); this._vic = 0; this.stage.removeEventListener('click', skip); removeEventListener('keydown', skip, true); this.endVictory = null; fx.remove(); this.stage.classList.remove('victory');
      if (stop) stop(); if (cam && this.viewer === v) v.setBanterShot(null); if (!this.disposed && this.resultShown) this.showResult();
    };
    const step = (now) => {
      this._vic = 0; if (this.disposed) return finish(); const t = (now - t0) / 1000, wait = this.mode === 'live' && !this.match.result && !this.noResult && t < 60;   // (live: the scene stays until the result has arrived, or none will come)
      if (t >= len && !wait) return finish();
      if (cam) v.setBanterShot({ fid, t, mode: 'full', cut: 'win', cam: VICTORY_CAM, vis: 1, shift: 0, victory: true, spot });
      this._vic = requestAnimationFrame(step);
    };
    this._vicOn = true; this.endVictory = () => { this.resultShown = false; finish(); }; this.stage.addEventListener('click', skip); addEventListener('keydown', skip, true); this._vic = requestAnimationFrame(step);
  }
  showResult() {
    const el = buildEnd(this.match, this.match.result, { events: this.session.eventLog, noResult: this.noResult, replay: this.mode === 'replay' && !this.wasLive, after: this.mode === 'replay' && !this.wasLive ? this.after : null,
      onReplay: () => { el.remove(); this.startLocalReplay(); }, replayHref: this.storedId ? '#/match/' + encodeURIComponent(this.storedId) : '' });
    if (this.endEl) this.endEl.remove(); this.endEl = el; this._endHad = !!this.match.result;
    this.stage.append(el); const b = el.querySelector('.btn'); if (b) b.focus({ preventScroll: true });
    if (this.fx) this.fx.burst({ x: this.fx.w / 2, y: this.fx.h * 0.3 }, 60, { col: ['#fff6c8', '#ffd86a', '#9fd0ff'], speed: 380, size: 8, life: 2.2, type: 'shard', g: 160 });
  }
  /** live: the match is over on the server; an end screen that was up before the result came is made again */
  gotResult(result, noResult) {
    this.match.result = result; this.noResult = noResult;
    if (result && this.endEl && this.endEl.isConnected && !this._endHad) this.showResult();
  }
  startLocalReplay() {
    const s = this.session; this.resultShown = false;
    if (this.mode === 'live') { this.mode = 'replay'; this.wasLive = true; s.live = false; s.trim(); this.title.querySelector('.mt-live').remove(); this.buildReplayBar(); this._fro.observe(this.bar); if (this.log) this.log.modeChanged(); }
    s.ended = false; s.paused = false; s.seek(s.t0); this.syncPlay(); this.buildMarks();
  }
  dispose() {
    this.disposed = true; this.unscope(); this._fro.disconnect(); if (this.endVictory) this.endVictory(); if (this.coarse) { const vv = window.visualViewport; if (vv) vv.removeEventListener('resize', this.fit); removeEventListener('resize', this.fit); removeEventListener('orientationchange', this._rot); if (screen.orientation && screen.orientation.removeEventListener) screen.orientation.removeEventListener('change', this._rot); document.documentElement.classList.remove('pfs-lock'); } this.syncWake(); document.removeEventListener('visibilitychange', this._vis); cancelAnimationFrame(this.raf); removeEventListener('keydown', this.keys); document.removeEventListener('fullscreenchange', this._fs); removeEventListener('resize', this._rs); removeEventListener('orientationchange', this._rs); this._cro && this._cro.disconnect(); clearTimeout(this._idle); document.documentElement.classList.remove('pfs-lock');
    this.audio.dispose(); this.music.dispose(); if (this.details) this.details.dispose(); if (this.banter) this.banter.dispose(); this.unsubSettings(); if (this.unChar) this.unChar(); if (this.viewer) this.viewer.dispose(); if (this.fx) this.fx.dispose();
  }
}
