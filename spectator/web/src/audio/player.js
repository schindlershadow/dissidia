// MatchAudio: plays a match's sounds in step with the session clock: pause / seek / speed aware, panned by screen
// position. With the viewer's ISO and audio events (protocol 0x18-0x1A) it plays the game's own effects, voices and
// music; otherwise bundled CC0 samples, with WebAudio synthesis (synth.js) as fallback.
import '../iso/audiosrc.js';
import { isoState, onDisc } from '../iso/state.js';
import { loadCue, loadBgm, isoAudioAvailable, cueGroup } from './isoaudio.js';
import { playPcm, audible, live, contextOf, whenUnlocked, onAudioPrefs, note, stats, applyGains, distanceGain, flushSounds } from './engine.js';
import { synth } from './synth.js';
import { BattleMusic } from './music.js';
import { musicPick, onMusicPick } from './musicpick.js';
import { preloadSfx } from './samples.js';
import { alerts, onSoundChange } from '../alerts.js';
import { chasePlausible } from '../fx/chase.js';
import { loadFxBank } from '../iso/fxbank.js';
import { charCode } from '../protocol.js';
import { victoryLine, LINE_AT } from './victoryline.js';
import { loadLine } from '../banter/voice.js';

const MAX_SE = 32, MAX_VOICES = 12, LATE = 1.5, AHEAD = 8;   // LATE / AHEAD: seconds

export class MatchAudio {
  /** opts: session, match, mode ('live' | 'replay'), viewer: () => viewer (project(slot)), stage: () => element */
  constructor({ session, match, mode, viewer, stage }) {
    this.s = session; this.match = match; this.mode = mode; this.getViewer = viewer; this.getStage = stage;
    this.voices = new Map(); this.se = new Set(); this.bgm = null; this.bgmId = -1; this.bgmFail = new Set(); this.ambient = null; this.disposed = false; this.sawSnd = false; this.lastState = '';
    this.un = [session.on((e) => this.onEvent(e)), onAudioPrefs(() => applyGains()), onSoundChange(() => applyGains()), onDisc(() => this.isoChanged()), onMusicPick(() => { this.bgmFail.clear(); this.stopBgm(); this.bgmWant = null; this.resync(); })];
    whenUnlocked(() => { this.resync(); });
    this.iv = setInterval(() => this.poll(), 120);
    this.ui = (ev) => { const b = ev.target && ev.target.closest && ev.target.closest('.btn, .cambar button, .rbar button'); if (b && this.stageOwns(b)) synth('tick', { kind: 'ui', power: 0.5, gain: 0.7 }); };
    document.addEventListener('click', this.ui, true);
  }
  stageOwns(b) { return !!b.closest('.match-wrap, .stage'); }
  get iso() { return isoState.ready && isoAudioAvailable(); }
  isoChanged() { this.bgmFail.clear(); this.resync(); }

  /* ---------------------------------------------------------- events */
  onEvent(e) {
    if (this.disposed) return;
    if (e.k === '_seek') { this.aheadAt = null; this.stopAll(); this.resync(); return; }
    if (e.k === 'snd') { this.sawSnd = true; const c = stats.snd || (stats.snd = { se: 0, voice: 0, bgm: 0 }); c[e.kind]++; this.onSnd(e); return; }   // stats.snd: sound events that reached the player (tests)
    if (!live()) return;
    if (this.s.clock - (e.t ?? this.s.clock) > 0.4 || this.rateOff(true)) return;
    if (e.k === 'ko' && e.multi) synth('multiko', { pan: this.panOf(e.multi.att), power: e.multi.tier >= 3 ? 1 : 0.5, gain: 1 });   // multi-kill sting (the viewer's own, on top of the real KO sounds)
    if (this.iso && this.sawSnd) return;                 // the real sounds cover it
    this.derived(e);
  }
  hasSnd() { if (this.sawSnd) return true; const l = this.s.eventLog; for (let i = 0; i < l.length && i < 4000; i++) if (l[i].k === 'snd') { this.sawSnd = true; return true; } return false; }
  /** Sound is never stretched or pitched: slow motion (KO slow-mo, debug) and the replay speed only move WHEN an
   * event sounds (the session clock), every sample plays at rate 1.0. Paused: nothing starts. Above 2x
   * fast-forward effects and voices are skipped (they would pile up), the music keeps playing. */
  rateOff(sfx) { return this.s.paused || (sfx && this.s.speed > 2); }
  panOf(fid) {
    if (fid == null || fid < 0) return 0; const v = this.getViewer && this.getViewer(), st = this.getStage && this.getStage();
    if (!v || !v.project || !st) return 0; const p = v.project(fid); if (!p) return 0; const w = st.clientWidth || v.w || 1;
    return Math.max(-0.85, Math.min(0.85, (p.x / w * 2 - 1) * 0.9));
  }
  /** gain from the emitter's distance to the camera (Distance volume); 1 for sounds without an emitter */
  distGain(fid) {
    if (fid == null || fid < 0) return 1; const v = this.getViewer && this.getViewer(); if (!v || !v.distanceTo) return 1;
    const g = distanceGain(v.distanceTo(fid)); (stats.dist || (stats.dist = [])).push(+g.toFixed(3)); if (stats.dist.length > 40) stats.dist.shift(); return g;
  }
  derived(e) {
    const f = (i) => this.match.fighters[i]; void f;
    const pan = this.panOf(e.dst ?? e.src);
    switch (e.k) {
      case 'hit': synth(e.kind === 'hp' ? 'hit' : 'hitBrv', { pan, gain: this.distGain(e.dst ?? e.src), power: Math.min(1, (e.amount || 100) / (e.kind === 'hp' ? 3000 : 1500)) }); break;
      case 'brvBreak': synth('break', { pan, gain: this.distGain(e.dst ?? e.src) }); break;
      case 'ko': synth('ko', { pan, gain: this.distGain(e.dst ?? e.src) }); break;
      case 'exOn': synth('ex', { pan: this.panOf(e.src), gain: this.distGain(e.src) }); break;
      case 'exBurst': synth('exBurst', { pan: this.panOf(e.src), gain: this.distGain(e.src) }); break;
      case 'summon': synth('summon', { pan: this.panOf(e.src), gain: this.distGain(e.src) }); break;
      case 'assist': synth('assist', { pan: this.panOf(e.src), gain: this.distGain(e.src) }); break;
      case 'tagIn': synth('tag', { pan: this.panOf(e.src), gain: this.distGain(e.src) }); break;
      case 'chase': if (chasePlausible(this.s, this.match, e, this._chaseMemo || (this._chaseMemo = {}))) synth('chase', { pan: this.panOf(e.dst), gain: this.distGain(e.dst) }); break;
      case 'wallRush': synth('wall', { pan: this.panOf(e.dst), gain: this.distGain(e.dst) }); break;
      case 'end': synth('end'); break;
      default: break;
    }
  }
  async onSnd(e) {
    if (!live()) return;
    if (e.kind === 'bgm') { this.bgmEvent(e); return; }
    if (!this.iso || this.rateOff(true) || this.s.clock - e.t > LATE) return;
    if (!audible(e.kind)) return;
    const clip = await loadCue(e.cue); if (!clip || this.disposed || !live()) return;
    // the first use of a sound waits for the disc, and the start of an EX Burst also for its scene: a late sound comes in where it would be by now, one that is nearly over is left out
    const late = this.s.clock - e.t, secs = clip.pcm.length / clip.rate; if (late < -0.2 || late > LATE || this.s.paused || (late > 0.4 && secs - late < 0.25)) return;
    const offset = late > 0.15 ? late : 0;
    const pan = this.panOf(e.src), gain = Math.min(1.2, clip.volume / 100 * (e.src < 0 ? 0.85 : 1) * this.distGain(e.src));
    if (e.kind === 'voice') {
      if (this.voices.size >= MAX_VOICES) return;           // (a line is never cut off by a newer one: KO / death voices play complete)
      const src = playPcm('voice', clip.pcm, clip.rate, { pan, gain, offset, onend: () => this.voices.delete(src) });
      if (src) { this.voices.set(src, e.src); note('voice', 'iso', String(e.cue)); }
    } else {
      if (this.se.size >= MAX_SE) return;
      const src = playPcm('sfx', clip.pcm, clip.rate, { pan, gain, offset, onend: () => this.se.delete(src) });
      if (src) { this.se.add(src); note('se', 'iso', String(e.cue)); }
    }
  }

  /** read and decode the sounds of the next seconds before they are due (a live match: whatever has arrived, plus the common and the fighters' banks, which hold what a burst starts with) */
  fetchAhead() {
    if (!this.iso || this.rateOff(true)) return; const f = this.s.frames, c = this.s.clock;
    if (!this.warmed) { this.warmed = true; for (const q of [100078, 100099, 100100]) loadCue(q); }
    let i = Math.max(this.s.cursor, this.aheadAt && this.aheadAt.t > c ? f.indexOf(this.aheadAt) + 1 : 0), n = 0;
    for (; i < f.length && f[i].t < c + AHEAD && n < 12; i++) { for (const e of f[i].ev) if (e.k === 'snd' && e.kind !== 'bgm' && audible(e.kind)) { loadCue(e.cue); n++; } this.aheadAt = f[i]; }
  }

  /* ---------------------------------------------------------- music */
  bgmEvent(e) { if (this.discPick() != null) return; if (musicPick() !== 'auto' && !musicPick().startsWith('disc:')) return; const w = e.on ? { id: e.cue, t: e.t - (e.at || 0) } : null; this.bgmWant = w; if (w && this.bgmId === w.id && (this.bgm || this.bgmLoading === w.id)) return; this.startBgm(); }   // (a beacon of the track already playing changes nothing)
  /** the disc track the viewer picked, when the disc can play it */
  discPick() { const m = /^disc:(\d+)$/.exec(musicPick()); return m && this.iso ? +m[1] : null; }
  /** the music that should be playing at the clock: the picked disc track, else the newest bgm event at or before it */
  wanted() {
    const own = this.discPick(); if (own != null) return { id: own, t: 0 };
    let w = null, seen = false; const l = this.s.eventLog, c = this.s.clock;
    for (let i = 0; i < l.length; i++) {
      const e = l[i]; if (e.k !== 'snd' || e.kind !== 'bgm') continue;
      if (e.t <= c + 1e-6) { seen = true; w = e.on ? { id: e.cue, t: e.t - (e.at || 0) } : null; }
      else { if (!seen && e.on && e.t - (e.at || 0) <= c + 1) w = { id: e.cue, t: e.t - (e.at || 0) }; break; }   // before the first marker (the intro): the track it says was already playing
    }
    return w;
  }
  /** which player makes the music: 'disc' (the viewer's ISO), 'bundled' (CC0 tracks) or 'none'. A disc track that cannot be loaded (saved disc data without music) falls back to bundled, never to silence. */
  musicSource() {
    const p = musicPick();
    if (p === 'off') return 'none';
    if (p.startsWith('cc:') || !this.iso) return 'bundled';
    if (this.discPick() == null && !this.hasSnd()) return 'bundled';            // a recording without sound events
    const w = this.discPick() ?? (this.bgmWant && this.bgmWant.id);
    return w != null && this.bgmFail.has(w) ? 'bundled' : 'disc';
  }
  /** keep the right player running (called every poll) */
  musicSync(run) {
    if (this.scene) { if (this.ambient) { this.ambient.stop(); this.ambient = null; } return; }   // the victory scene has its own music
    const src = this.musicSource(), p = musicPick(), failed = src === 'bundled' && this.iso && !p.startsWith('cc:') && this.bgmFail.size > 0;
    if (this.note) this.note(failed ? 'Your disc\'s music could not be loaded: playing a bundled track. Pick the ISO again to fix it.' : '');
    if (src !== 'disc' && (this.bgm || this.bgmLoading >= 0)) this.stopBgm();
    this.ambientSync(src === 'bundled', p.startsWith('cc:') ? p.slice(3) : null);
    if (src !== 'disc') return;
    if (this.discPick() != null || !this.bgmWant) this.bgmWant = this.wanted();
    if (this.bgmWant && run && !this.s.ended && audible('music') && (!this.bgm || this.bgmId !== this.bgmWant.id)) this.startBgm();
  }
  async startBgm() {
    const w = this.bgmWant; if (w && ((this.bgmLoading === w.id && !this.bgm) || this.bgmFail.has(w.id))) return;   // (loading already / the disc cannot give this track: poll() asks every 120 ms)   // already on its way (poll() asks again every 120 ms)
    this.stopBgm(); if (!w || !this.iso || !audible('music') || this.rateOff(false)) return;
    const my = ++this.bgmGen, id = w.id; this.bgmId = id; this.bgmLoading = id;
    const tr = await loadBgm(id); if (this.bgmLoading === id) this.bgmLoading = -1; if (!tr && my === this.bgmGen) this.bgmFail.add(id); if (!tr || this.disposed || my !== this.bgmGen || !live()) return;
    const secs = tr.seconds, off = Math.max(0, this.s.clock - w.t) % secs;
    const src = playPcm('music', tr.channels, tr.rate, { offset: off, loop: true, gain: 0.9 });
    if (src) { this.bgm = src; note('music', 'iso', tr.file); }
  }
  stopBgm() { this.bgmGen = (this.bgmGen || 0) + 1; this.bgmLoading = -1; if (this.bgm) { try { this.bgm.stop(); } catch (e) { /* ended */ } this.bgm = null; } }
  stopAll() {
    this.voices.forEach((e, s) => { try { s.stop(); } catch (e) { /* ended */ } }); this.voices.clear();
    this.se.forEach((s) => { try { s.stop(); } catch (e) { /* ended */ } }); this.se.clear(); this.stopBgm();
  }
  /** (re)establish the music for the clock: after the first gesture, a seek, a disc being loaded, speed back to 1 */
  resync() {
    if (this.disposed || !live() || this.scene) return;
    if (!this.iso) preloadSfx();
    if (this.iso && (this.hasSnd() || this.discPick() != null)) { this.bgmWant = this.wanted(); if (this.musicSource() === 'disc') this.startBgm(); }
    this.musicSync(!this.s.paused);
  }
  ambientSync(on, id) {
    const want = on && live() && audible('music') && !this.s.paused && !this.s.ended && this.s.frames.length > 0;
    if (this.ambient && id && this.ambient.id !== id) { this.ambient.stop(); this.ambient = null; }
    if (want && !this.ambient) { this.ambient = new BattleMusic(this.match, id); if (!this.ambient.start()) this.ambient = null; }
    else if (!want && this.ambient) { this.ambient.stop(); this.ambient = null; }
  }

  /* ---------------------------------------------------------- pause / speed / hidden tab */
  poll() {
    if (this.disposed) return; const c = contextOf(); if (!c || !live()) return;
    const state = (this.s.paused && !this.scene) || document.hidden ? 'hold' : 'run';
    if (state !== this.lastState) {
      this.lastState = state;
      if (state === 'hold') c.suspend().catch(() => {}); else { c.resume().catch(() => {}); }
    }
    this.musicSync(state === 'run'); this.fetchAhead();
    if (this.s.ended && this.bgm) this.stopBgm();
  }
  /** the victory scene's own sound: the win music of the character's side (tracks 63 heroes, 64 villains) and, with the real scene, what his victory pose plays; then he speaks
   * his victory line. seed picks the line, onLine(end) tells when it is over (seconds into the scene). Returns stop(). */
  victory(charId, scene, seed = 0, onLine = null) {
    let off = false; const on = [], timers = []; this.scene = true; this.stopBgm(); this.stopAll(); const c = contextOf(); if (c && c.state === 'suspended') { flushSounds(); c.resume().catch(() => {}); } this.lastState = 'run';
    const start = (kind, p, rate, o) => { if (off || this.disposed) return; const src = playPcm(kind, p, rate, o); if (src) { on.push(src); note(kind === 'sfx' ? 'se' : kind, 'iso', o.what); } };
    if (live() && this.iso) {
      const code = charCode(charId) || '';
      if (audible('music') && musicPick() !== 'off') loadBgm(/^\D+2/.test(code) ? 64 : 63).then((t) => t && start('music', t.channels, t.rate, { gain: 0.9, what: t.file }));
      const s0 = performance.now(), at = scene ? LINE_AT : 0.6;
      victoryLine(charId, seed).then((l) => l && loadLine(l.stem).then((q) => {
        if (!q || off || !audible('voice')) return; const wait = Math.max(0, at - (performance.now() - s0) / 1000); if (onLine) onLine((performance.now() - s0) / 1000 + wait + q.seconds);
        timers.push(setTimeout(() => start('voice', q.channels, q.rate, { gain: l.volume / 100, what: l.stem }), wait * 1000));
      }));
      if (scene) loadFxBank(charId).then((b) => {
        const tl = b && b.timelines.get(b.map.get(1200)), t0 = performance.now(); if (!tl || off) return;
        for (const e of tl.keyed) if (e.op === 0x303 || e.op === 0x315) { const kind = e.op === 0x315 ? 'voice' : 'sfx', clip = loadCue(e.args[0]); timers.push(setTimeout(() => clip.then((q) => q && audible(kind === 'voice' ? 'voice' : 'se') && start(kind, q.pcm, q.rate, { gain: q.volume / 100, what: e.args[0] })), Math.max(0, e.frame * 1000 / 60 - (performance.now() - t0)))); }
      });
    } else if (live()) synth('end');
    return () => { off = true; this.scene = false; timers.forEach(clearTimeout); for (const x of on) try { x.stop(); } catch (e) { /* ended */ } };
  }
  dispose() {
    this.disposed = true; clearInterval(this.iv); this.un.forEach((f) => f()); document.removeEventListener('click', this.ui, true);
    this.stopAll(); if (this.ambient) { this.ambient.stop(); this.ambient = null; }
    const c = contextOf(); if (c && c.state === 'suspended') { flushSounds(); c.resume().catch(() => {}); }   // leaving a paused match: nothing it froze may be heard
  }
}
export { stats as audioStats, cueGroup };
