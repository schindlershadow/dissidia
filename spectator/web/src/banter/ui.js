// The banter layer of the match viewer (hooked from ui/matchview.js with one construct / dispose pair):
//  * the INTRO at the match start: the camera frames each speaker in turn, a nameplate + the caption (when the game sent its text), the voice line from the viewer's disc; skippable,
//    over by itself after the last line, never shown for a seek past it (the overlay is a function of the session clock);
//  * the ENTRANCE line when a partner tags in / is called in: voice + a small caption bubble near the incoming fighter.
// Streams without BANTER events (older replays, older clients) get nothing: no line is invented.
import { h } from '../ui/dom.js';
import { charName } from '../protocol.js';
import { collectLines, introOf, lineAt, lineLength, OPEN } from './lines.js';
import { loadLine } from './voice.js';
import { playPcm, audible, live } from '../audio/engine.js';
import { isoState } from '../iso/state.js';

export class BanterLayer {
  /** mv = the MatchView (session, match, stage, viewer, cam, focus, mode) */
  constructor(mv) {
    this.mv = mv; this.s = mv.session; this.disposed = false; this.lines = []; this.nev = -1; this.intro = null; this.skipped = false;
    this.started = new Set(); this.voice = null; this.lens = new Map(); this.camFid = -2; this.shownKey = '';
    this.el = h('div', { class: 'banter-layer', 'aria-live': 'polite' });
    this.plate = h('div', { class: 'banter-plate', hidden: true }, h('b', { class: 'bn-name' }), h('span', { class: 'bn-text' }));
    this.bubble = h('div', { class: 'banter-bubble', hidden: true }, h('b', { class: 'bn-name' }), h('span', { class: 'bn-text' }));
    this.skip = h('button', { class: 'btn small banter-skip', type: 'button', hidden: true, onclick: () => this.skipIntro() }, 'Skip intro');
    this.el.append(this.plate, this.bubble, this.skip); mv.stage.append(this.el);
    this.stats = { lines: 0, voices: 0, intro: false, shown: [], skips: 0 };
    if (typeof window !== 'undefined') window.__banter = this.stats;
    this.unSess = this.s.on((e) => { if (e.k === '_seek') this.onSeek(); });
    this.unIso = isoState.on(() => { /* a disc arrived: the line on now starts when the next frame asks */ });
    this.raf = requestAnimationFrame(() => this.frame());
  }
  refresh() {
    const n = this.s.eventLog.length; if (n === this.nev) return; this.nev = n;
    this.lines = collectLines(this.s.eventLog); this.stats.lines = this.lines.length; this.intro = introOf(this.lines, this.s.tMin);
    this.stats.intro = !!this.intro;
  }
  skipIntro() {
    const s = this.s, it = this.intro; if (!it) return; this.skipped = true; this.stats.skips++; this.stopVoice();
    this.restoreCam(); this.show(null, null);
    if (!s.live && s.clock < Math.max(it.end, s.t0)) s.seek(Math.min(Math.max(it.end, s.t0), s.duration));
  }
  onSeek() {
    this.stopVoice(); this.started.clear(); this.shownKey = '';
    this.refresh(); if (this.intro && this.s.clock <= this.intro.start + 0.5) this.skipped = false;   // back to the start: the intro plays again
  }
  introOn(t) { const it = this.intro; return !!it && !this.skipped && t >= it.start - 0.05 && t < it.end; }
  stopVoice() { if (this.voice) { try { this.voice.stop(); } catch (e) { /* ended */ } this.voice = null; } this.voiceKey = ''; }
  restoreCam() { const mv = this.mv; if (this.camFid !== -2 && mv.viewer && mv.viewer.setCamera) { mv.viewer.setCamera(mv.cam, mv.focus); } this.camFid = -2; }
  who(fid, charId) { const f = this.mv.match.fighters[fid]; return { name: charId ? charName(charId) : f ? charName(f.charId) : '', team: f ? this.mv.match.teams[f.team] : null }; }   // (the line's own character: a tag-in's body keeps the header's slot character)
  show(line, kind) {
    const key = line ? line.line + '@' + line.ts.toFixed(2) + kind : ''; if (key === this.shownKey) return; this.shownKey = key;
    this.plate.hidden = this.bubble.hidden = true; this.el.classList.remove('intro-on');
    if (!line) return;
    const w = this.who(line.src, line.charId), box = kind === 'intro' ? this.plate : this.bubble;
    box.querySelector('.bn-name').textContent = w.name; box.querySelector('.bn-text').textContent = line.text || ''; box.style.setProperty('--c', w.team ? w.team.color : '#f6dc8c');
    box.classList.toggle('no-text', !line.text); box.hidden = false; if (kind === 'intro') this.el.classList.add('intro-on');
    this.stats.shown.push((kind === 'intro' ? 'intro:' : 'enter:') + w.name + ':' + (line.text || '')); if (this.stats.shown.length > 30) this.stats.shown.shift();
  }
  frame() {
    if (this.disposed) return; this.raf = requestAnimationFrame(() => this.frame());
    const s = this.s; if (!s.frames.length) return; this.refresh();
    const t = s.clock; if (!this.lines.length) { return; }
    const on = this.introOn(t), cur = lineAt(this.lines, t, this.lens);
    // intro lines: nameplate + camera on the speaker; entrance lines: a bubble at the incoming fighter
    const introLine = on && cur && cur.kindId === OPEN ? cur : null, enter = cur && cur.kindId !== OPEN ? cur : null;
    this.skip.hidden = !on;
    if (introLine) { this.show(introLine, 'intro'); this.frameCam(introLine.src); } else if (enter) { this.show(enter, 'enter'); this.placeBubble(enter.src); this.restoreCam(); } else { this.show(null, null); if (!on) this.restoreCam(); }
    this.playDue(t);
  }
  frameCam(fid) {
    const mv = this.mv, v = mv.viewer; if (!v || !v.setCamera || fid < 0 || mv.cam === 'free') return;
    if (this.camFid !== fid) { v.setCamera('fighter', fid); this.camFid = fid; }
  }
  placeBubble(fid) {
    const v = this.mv.viewer, p = v && v.project ? v.project(fid) : null; if (!p) { this.bubble.style.left = '50%'; this.bubble.style.top = '30%'; return; }
    const st = this.mv.stage, w = st.clientWidth || 800; this.bubble.style.left = Math.max(110, Math.min(w - 110, p.x)) + 'px'; this.bubble.style.top = Math.max(34, p.y - 120) + 'px';
  }
  /** start the voice of every line whose time has come (and is still running) once per seek epoch; at 1x, not paused */
  playDue(t) {
    const s = this.s; if (s.paused || s.speed !== 1 || !live() || !audible('voice')) return;
    for (const l of this.lines) {
      if (l.ts > t) break; const key = l.line + '@' + l.ts.toFixed(2); if (this.started.has(key)) continue;
      this.started.add(key);
      if (t - l.ts > 6 || (this.introSkipped(l))) continue;
      this.startLine(l, key);
    }
  }
  introSkipped(l) { return l.kindId === OPEN && this.skipped; }
  async startLine(l, key) {
    const clip = await loadLine(l.line); if (!clip || this.disposed) return;
    this.lens.set(l.line, clip.seconds);
    const s = this.s, off = s.clock - l.ts; if (off > clip.seconds - 0.05 || s.paused || s.speed !== 1 || !live() || !audible('voice')) return;
    this.stopVoice();
    const src = playPcm('voice', clip.channels, clip.rate, { offset: Math.max(0, off), gain: 1, speed: s.scale < 0.9 ? Math.max(0.5, s.scale) : 1, onend: () => { if (this.voice === src) this.voice = null; } });
    if (src) { this.voice = src; this.voiceKey = key; this.stats.voices++; (this.stats.voiceLog || (this.stats.voiceLog = [])).push(l.line); }
  }
  dispose() {
    this.disposed = true; cancelAnimationFrame(this.raf); this.unSess(); this.unIso(); this.stopVoice(); this.restoreCam(); this.el.remove();
  }
}
