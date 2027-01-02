// Playback of one match: a frame buffer, a clock, interpolation and event dispatch. Used for live (clock follows the newest frame
// minus a jitter delay), replays (seekable, variable speed) and local replay files.
import { initChars, growChars, noteCharEvent, noteFirstHp, syncChars, charIdAt } from './chartrack.js';
import { annotateKos } from './fx/multiko.js';
import { blankState } from './protocol.js';
import { ShotTracker } from './fx/shots.js';
import { RunTracker } from './fx/runs.js';
import { StageTracker } from './fx/stagestate.js';

const lerp = (a, b, t) => a + (b - a) * t;
const lerpAngle = (a, b, t) => { let d = ((b - a + Math.PI) % (2 * Math.PI) + 2 * Math.PI) % (2 * Math.PI) - Math.PI; return a + d * t; };

/** Events the stream did not carry are derived from state changes (HP/BRV drops, KO and EX flags, tagged-out flag). */
export function deriveEvents(prev, cur, n, exact = {}) {   // exact.hp / exact.brv: the stream carries real hit events of that kind, so none are derived (a derived BRV hit would double the merged real one)
  const have = new Set(cur.ev.map((e) => e.k + ':' + (e.dst ?? e.src)));
  const out = [];
  for (let i = 0; i < cur.fighters.length; i++) {
    const a = prev.fighters[i], b = cur.fighters[i]; if (!a || !b) continue;
    const foe = () => { let best = -1, bd = 1e12; cur.fighters.forEach((o, j) => { if (j !== i && !o.out && !o.ko && n.fighters[j].team !== n.fighters[i].team) { const d = (o.x - b.x) ** 2 + (o.z - b.z) ** 2; if (d < bd) { bd = d; best = j; } } }); return best; };
    if (b.hp < a.hp - 0.5 && !exact.hp && !have.has('hit:' + i)) out.push({ k: 'hit', kind: 'hp', dst: i, src: foe(), amount: a.hp - b.hp, f: cur.f, derived: true });
    else if (b.brv < a.brv - 0.5 && !exact.brv && !have.has('hit:' + i) && !b.out) out.push({ k: 'hit', kind: 'brv', dst: i, src: foe(), amount: a.brv - b.brv, f: cur.f, derived: true });
    // (no derived BRV Break: bravery at 0 is also what an HP attack leaves its attacker; the stream carries the real break event and flag)
    if (b.ko && !a.ko && !have.has('ko:' + i)) out.push({ k: 'ko', dst: i, src: foe(), f: cur.f, derived: true });
    if (b.exMode && !a.exMode && !have.has('exOn:' + i)) out.push({ k: 'exOn', src: i, f: cur.f, derived: true });
    if (!b.exMode && a.exMode && !have.has('exOff:' + i)) out.push({ k: 'exOff', src: i, f: cur.f, derived: true });
    if (a.out && !b.out && !have.has('tagIn:' + i)) out.push({ k: 'tagIn', src: i, dst: -1, f: cur.f, derived: true });
  }
  return out;
}

const TWIN_KEYS = { ko: 'dst', exOn: 'src', exOff: 'src', tagIn: 'src' };   // real events whose derived twin is looked for (kind -> the field naming the fighter)

const FINISH = 3;   // seconds shown after the deciding KO (the kill camera's slow motion); then the game's result scenes begin
const BURST_START = 6;   // the winner can start an EX Burst on the beaten foe until the game's own scene begins, 5.6 to 6 s after the KO
const SINK = 12, ASSIST_STILL = 1.5, ASSIST_CALL = 1, ASSIST_ENTER = 1.1, ASSIST_FALL = 101;   // a one-tick drop (m) that is a teleport, not a fall; how long an old stream's assist may stand perfectly still before it counts as gone

/** Fighters the game has put away without the stream saying "tagged out" get `hidden` (the viewers do not draw them; the HUD is not told): teleported straight down under the stage (an EX Burst's bystanders,
 *  parked reserves) until they come back up, and a fallen, parked body that the game stands up again for a moment (it is not a tag-in: that event is dropped). */
export function markHidden(prev, cur, burst) {   // `burst`: the open EX Burst window ({a, b, y: every fighter's height when it began}) or undefined
  cur.fighters.forEach((f, i) => {
    const p = prev && prev.fighters[i]; let sunk = null;
    if (p && !f.out) {
      if (p.sunk != null) { if (f.y < p.sunk - SINK / 2) sunk = p.sunk; }
      else if (!p.out && p.y - f.y > SINK && Math.hypot(f.x - p.x, f.z - p.z) < 1) sunk = p.y;
    }
    const dead = !!f.ko && !!p && (p.out || p.dead);
    const lowered = !!burst && i !== burst.a && i !== burst.b && (f.script === 101 || f.script === 102) && f.y < burst.y[i] - 3;   // the burst's park: a bystander is lowered through the floor
    f.sunk = sunk; f.dead = dead; f.hidden = lowered || sunk != null || (dead && !f.out);
  });
  if (cur.ev.some((e) => e.k === 'tagIn')) cur.ev = cur.ev.filter((e) => !(e.k === 'tagIn' && cur.fighters[e.src] && cur.fighters[e.src].dead));
}

const inBurst = (f) => f.script >= 8000 && f.script < 8600;   // (8600: back on the stage)
export class Session {
  constructor(match, { live = false, delay = 0.4 } = {}) {
    this.match = match; this.live = live; this.delay = delay;
    this.frames = []; this.clock = 0; this.speed = 1; this.paused = false; this.scale = 1; this.scaleTarget = 1;
    initChars(match); this.charListeners = new Set();
    this.assists = new Map(); this.calls = new Map(); this.cursor = 0; this.decided = null; this._koAt = -1e9; this.ended = false; this.endEvent = null; this.listeners = new Set(); this.eventLog = [];
    this.shots = new ShotTracker(); this.spawns = new ShotTracker([3]); this.runs = new RunTracker(); this.stageLog = new StageTracker();   // projectile lives and script runs (the disc's effects are replayed from them)
    this.fps = 30; this.started = false; this.lag = 0; this.bursts = []; this.fields = []; this.exact = { hp: false, brv: false }; this.chaseEnds = false; this.burstSpace = 'stage';   // burstSpace: where the two fighters of a burst are shown, 'stage' = where the fight was, 'own' = in the burst's own space (the viewer draws its backdrop). chaseEnds: the stream carries chase_end events (newer clients): chases are bounded by them
  }
  /** EX Burst windows (retail plays the burst in its own space: the two fighters are moved to the origin and the
   * others stay). A window runs from exBurst to exBurstEnd (or the burster leaving its 8xxx scripts); `pre` keeps both
   * positions from the frame before, so viewers can show the burst where the fight was. */
  trackBursts(last, frame) {
    for (const e of frame.ev) {
      if (e.k === 'exBurst' && frame.fighters[e.src] && frame.fighters[e.dst] && e.src !== e.dst && !this.bursts.some((w) => w.t1 == null && w.a === e.src)) {
        const ref = last || frame, A = ref.fighters[e.src], B = ref.fighters[e.dst], vf = frame.fighters[e.dst];
        this.bursts.push({ a: e.src, b: e.dst, t0: frame.t, t1: null, y: ref.fighters.map((x) => x.y), pre: A && B ? { a: { x: A.x, y: A.y, z: A.z }, b: { x: B.x, y: B.y, z: B.z } } : null, hp0: ref.fighters[e.dst] ? ref.fighters[e.dst].hp : (vf ? vf.hp : 0), hits: 0, name: '', everScript: false, scripts: [] });
      } else if (e.k === 'exBurstEnd') { const w = this.bursts.find((x) => x.t1 == null && x.a === e.src); if (w) w.t1 = frame.t; }
      else if (e.k === 'hpMove') { const w = this.bursts.find((x) => x.t1 == null && x.a === e.src && !x.name && frame.t - x.t0 < 6); if (w) w.name = e.name; }
    }
    if (!last || frame.t - last.t > .1) frame.fighters.forEach((f, i) => {   // the stream starts (or goes on after a lost connection) in the middle of a burst: its start event is gone
      if (!inBurst(f) || (last && last.fighters[i] && inBurst(last.fighters[i])) || this.bursts.some((w) => w.t1 == null)) return; const near = (x, k) => k !== i && !x.out && Math.hypot(x.x, x.z) < 40 && this.match.fighters[k].team !== this.match.fighters[i].team;
      const at = frame.fighters.map((x, k) => (near(x, k) ? Math.hypot(x.x, x.z) : Infinity)), b = at.indexOf(Math.min(...at)); if (at[b] < Infinity) this.bursts.push({ a: i, b, t0: frame.t, t1: null, y: frame.fighters.map((x) => x.y), pre: null, hp0: frame.fighters[b].hp, hits: 0, name: '', everScript: false, scripts: [] });
    });
    for (const w of this.bursts) {
      if (w.t1 != null) continue; const f = frame.fighters[w.a]; if (!f) { w.t1 = frame.t; continue; }
      const inB = f.script >= 8000 && f.script < 9000; if (inB) { w.everScript = true; const L = w.scripts, l = L[L.length - 1]; if (!l || l.script !== f.script || f.mt < l.mt) L.push({ script: f.script, t: frame.t, mt: f.mt }); else l.mt = f.mt; } if (w.own0 == null && inBurst(f) && Math.hypot(f.x, f.z) < 3) w.own0 = frame.t;   // moved to the burst's own space (some ticks after the start)
      if (w.own0 != null && inB) (w.ys ||= {})[f.script] = Math.min(w.ys[f.script] ?? Infinity, f.y);   // his height in each script (its first ticks jump about)
      if ((w.everScript && !inB) || frame.t - w.t0 > 30) w.t1 = frame.t;
    }
    // Feral Chaos (32): his first burst (Regnum Dei) ends in about 20 s of normal fighting on his own field at the origin, until his second one (Nexus Ultimus)
    const lw = this.bursts[this.bursts.length - 1], at0 = (i) => { const x = frame.fighters[i]; return x && !x.out && Math.hypot(x.x, x.z) < 40; }, back = (i) => frame.fighters[i].script === 8600;
    for (const g of this.fields) if (g.t1 == null && (lw.t0 > g.t0 || !at0(g.a) || !at0(g.b) || back(g.a) || frame.t - g.t0 > 40)) g.t1 = frame.t;
    if (lw && lw.t1 === frame.t && lw.own0 != null && lw.scripts.length && charIdAt(this.match, lw.a, frame.t) === 32 && !lw.scripts.some((x) => x.script >= 8102 && x.script <= 8500 || x.script === 8600) && at0(lw.a) && at0(lw.b) && !back(lw.a)) this.fields.push({ a: lw.a, b: lw.b, t0: frame.t, t1: null });
  }
  /** the burst window holding time t (or null) */
  burstAt(t) { for (let i = this.bursts.length - 1; i >= 0; i--) { const w = this.bursts[i]; if (t >= w.t0 && (w.t1 == null || t < w.t1)) return w; } return null; }
  /** the burst whose two fighters stand in its own space at time t (or null) */
  ownBurst(t) { const w = this.bursts.length ? this.burstAt(t) : null; return w && w.own0 != null && t >= w.own0 ? w : null; }
  /** Feral Chaos' battlefield at time t: { a: he, b: his victim } fight around the origin, away from the others (or null) */
  fieldAt(t) { return this.fields.find((g) => t >= g.t0 && (g.t1 == null || t < g.t1)) || null; }
  on(f) { this.listeners.add(f); return () => this.listeners.delete(f); }
  /** `fn(fid, charId)` whenever the character on a slot changes with the clock (tag-in, KO replacement, a seek across one). The match's fighters (charId / hpMax) already hold the new values. */
  onChar(fn) { this.charListeners.add(fn); return () => this.charListeners.delete(fn); }
  syncChars(jump) { for (const i of syncChars(this.match, this.clock)) for (const fn of this.charListeners) { try { fn(i, this.match.fighters[i].charId, !!jump); } catch (err) { console.error('spectator char listener:', err); } } }
  /** a newer live header with more fighters: the frames so far get them as absent. Returns true when anything was added. */
  grow(next) {
    const add = growChars(this.match, next);
    if (add.length) for (const fr of this.frames) for (const f of add) fr.fighters.push(blankState(f));
    return add.length > 0;
  }
  get duration() { return this.frames.length ? this.frames[this.frames.length - 1].t : 0; }
  get t0() { return this.frames.length ? this.frames[0].t : 0; }
  /** where playback starts: before t0 when the first frames carry opening banter lines that began earlier (tag
   * battles: the stream starts after the partners are in), at most 20 s early. The viewer's intro plays in that lead.
   * */
  get tMin() { return this._tMin != null ? this._tMin : this.t0; }

  /** The moment the fight was decided: the last KO, when it left a team without anybody standing (a burst that kills, or that the winner starts on the beaten foe, is shown to its end). After it come the game's victory / defeat scenes, the result and the
   * notes its player clicks through, all of it still in the recording: nothing after `end` is shown, the viewer plays its own victory scene (ui/matchview.js). live: only once the game stopped the music for it. */
  findDecision(live) {
    const f = this.frames[this.frames.length - 1]; if (!f) return null; const T = this.match.fighters, down = (i) => { const x = f.fighters[i]; return !x || x.out || x.ko || !(x.hp > 0); };
    const teams = [...new Set(T.map((x) => x.team))], lost = teams.filter((t) => T.every((x, i) => x.team !== t || down(i))); if (!lost.length || lost.length < teams.length - 1) return null;
    const lastOf = (test) => { for (let i = this.eventLog.length - 1; i >= 0; i--) if (test(this.eventLog[i])) return this.eventLog[i]; return null; };
    const ko = lastOf((e) => e.k === 'ko' && lost.includes((T[e.dst] || {}).team)); if (!ko) return null;
    // somebody of the beaten side stood after that KO: it did not decide the fight (he left, or his connection was lost)
    for (let i = this.frames.length - 1; i >= 0 && this.frames[i].t > ko.t + 1; i--) if (this.frames[i].fighters.some((x, k) => T[k] && lost.includes(T[k].team) && !x.out && !x.ko && x.hp > 0)) return null;
    const be = lastOf((e) => e.k === 'exBurstEnd'), w = this.bursts[this.bursts.length - 1], mine = w && w.t0 < ko.t + BURST_START && (w.t1 == null || w.t1 > ko.t);
    if (mine && w.t1 == null && live) return null; const t = mine ? w.t1 ?? f.t : be && be.t > ko.t && be.t < ko.t + 12 ? be.t : ko.t;
    if (live && !this.eventLog.some((e) => e.k === 'snd' && e.kind === 'bgm' && !e.on && e.t >= ko.t - 0.2)) return null;
    const alive = teams.filter((x) => !lost.includes(x)); return { t, end: t + FINISH, ko: ko.t, winner: alive.length === 1 ? alive[0] : -1, by: ko.src };
  }
  /** a loaded recording: leave out everything after the finish */
  trim() {
    const d = this.decided = this.findDecision(false); if (!d || this.duration <= d.end) return;
    const over = this.eventLog.filter((e) => e.k === 'end'); while (this.frames.length > 1 && this.frames[this.frames.length - 1].t > d.end) this.frames.pop();
    const last = this.frames[this.frames.length - 1]; this.eventLog = this.eventLog.filter((e) => e.t <= last.t && e.k !== 'end');
    for (const e of over) { const x = { ...e, t: last.t, f: last.f }; last.ev = last.ev.filter((y) => y.k !== 'end').concat(x); this.eventLog.push(x); }
  }

  push(frame) {
    const last = this.frames[this.frames.length - 1];
    if (last && frame.f <= last.f) return;
    if (this.live && this.decided && frame.t > this.decided.end) {   // the result scenes; a fighter of the beaten side who stands again means that it went on
      const late = frame.t < this.decided.ko + BURST_START && (frame.fighters.some((x) => x.exBurst && !x.out) || frame.ev.some((e) => e.k === 'exBurst'));   // or the winner starts a burst after all
      if (!late && !frame.fighters.some((x, i) => (this.match.fighters[i] || {}).team !== this.decided.winner && !x.out && !x.ko && x.hp > 0)) return;
      this.decided = null;
    }
    if (!last) { let lead = 0; for (const e of frame.ev) if (e.k === 'banter' && e.kindId === 0 && e.ago > lead) lead = e.ago; this._tMin = lead > 0 ? frame.t - Math.min(20, lead / 30) : null; }
    if (!this.chaseEnds && frame.ev.some((e) => e.k === 'chaseEnd')) this.chaseEnds = true;
    this.noteExact(frame);
    if (last) frame.ev = frame.ev.concat(deriveEvents(last, frame, this.match, this.exact));
    this.trackAssists(frame);
    annotateKos(frame.ev, this.eventLog, frame.t);   // multi-kills (fx/multiko.js)
    this.trackBursts(last, frame);
    markHidden(last, frame, this.bursts.find((w) => w.t1 == null));
    this.frames.push(frame); this.shots.push(frame, this.match); this.spawns.push(frame, this.match); this.runs.push(frame, this.match); this.stageLog.push(frame, this.match);
    for (const e of frame.ev) { e.t = frame.t; this.eventLog.push(e); noteCharEvent(this.match, e); }
    frame.fighters.forEach((s, i) => { if (!s.out) noteFirstHp(this.match, i, s.hp); });
    if (this.live && this.decided && frame.ev.some((e) => e.k === 'exBurst')) this.decided = null;   // the winner goes on with a burst
    if (this.live && !this.decided) {
      // two fighters and nobody in reserve: the KO decides, once the game stops the music for it. Elsewhere a beaten player may come back with his next fighter: only the end of the match tells
      const duel = this.match.fighters.length === 2 && ['duel', 'pve', 'assist'].includes(this.match.mode) && !this.eventLog.some((e) => e.k === 'tagIn'), has = (k) => frame.ev.some((e) => e.k === k);
      if (has('ko')) this._koAt = frame.t;
      if (duel && (has('exBurstEnd') || this.bursts.some((w) => w.t1 === frame.t) || this._koAt > frame.t - 2 || frame.ev.some((e) => e.k === 'snd' && e.kind === 'bgm' && !e.on))) this.decided = this.findDecision(true);
      else if (has('end')) this.decided = this.findDecision(false);   // (the frames stay: the clock may be among them. trim() runs when it is watched again)
    }
    if (this.live && !this.started) { this.started = true; this.clock = Math.max(0, frame.t - this.delay - (frame.t - this.tMin)); }
  }
  /** Assist objects (kind 4). A dismissed assist stays where its attack ended: clients before protocol 4.6 went on
   * publishing it (in the falling script 101 without falling, or with no script at all), so one that rests is left out.
   * Newer clients (scale 1) put its script id in `state` | `life` << 8: that becomes its animation. For the older ones the
   * animation is a guess: the entrance, then the character's first attack. Followed by caller and character: the
   * slot id changes while it stands. */
  trackAssists(frame) {
    if (!frame.ents || !frame.ents.some((e) => e.kind === 4)) return;
    // the stream's own call events missed calls and invented some with the assists that never left: once an assist is seen, he makes them
    const calls = []; if (this.assists.size) frame.ev = frame.ev.filter((e) => e.k !== 'assist'); else for (const e of frame.ev) if (e.k === 'assist') this.calls.set(e.src, frame.t);
    frame.ents = frame.ents.filter((e) => {
      if (e.kind !== 4 || e.script != null) return true;
      if (!(e.owner >= 0)) return false;                                                   // loaded, never called
      const anim = e.scale === 1, script = anim ? e.state | (e.life << 8) : 0, who = e.owner + ':' + e.type; let a = this.assists.get(who);
      const far = a ? Math.hypot(e.x - a.x, e.y - a.y, e.z - a.z) : Infinity;
      if (!a || frame.t - a.last > 0.5) this.assists.set(who, a = { from: frame.t, still: frame.t, since: frame.t });
      else if (!anim && far > ASSIST_CALL && a.rest) a.from = frame.t;                         // called again: he appears somewhere else
      if (far > 1e-3 || e.yaw !== a.yaw) a.still = frame.t;
      if (script !== a.script) { a.since = frame.t; a.script = script; }
      Object.assign(a, { x: e.x, y: e.y, z: e.z, yaw: e.yaw, last: frame.t }); e.state = 1;
      const rest = frame.t - a.still, was = a.rest !== false; a.rest = anim ? script <= ASSIST_FALL && (was || Math.min(rest, frame.t - a.since) > 0.2) : rest > ASSIST_STILL;   // (once gone, only a new move brings him back)
      if (a.rest) return false;
      if (was && !(this.calls.get(e.owner) > frame.t - 2)) calls.push(e);
      if (anim) { e.script = script; e.mt = (frame.t - a.since) * 30; }
      else { const t = frame.t - a.from; e.script = t < ASSIST_ENTER ? 240 : 10000; e.mt = (t < ASSIST_ENTER ? t : t - ASSIST_ENTER) * 30; }
      return true;
    });
    for (const e of calls) { this.calls.set(e.owner, frame.t); if (e.owner >= 0) frame.ev.push({ k: 'assist', src: e.owner, dst: -1, assistChar: e.type }); }
  }
  /** Real (stream) events make the derived ones of the same thing redundant: a state-change fallback fires in the
   * frame of the change, the stream's event can arrive a frame later (old servers attached an event to the NEXT
   * tick) or, for BRV hits, merged after the flurry. So a real
   * event drops the derived twins of the last seconds, and once the stream has real hits of a kind none are derived. */
  noteExact(frame) {
    for (const e of frame.ev) {
      if (e.derived) continue;
      if (e.k === 'hit') {
        if (!this.exact[e.kind]) { this.exact[e.kind] = true; this.purgeDerived((x) => x.k === 'hit' && x.kind === e.kind, frame.t - 8); }
      } else if (TWIN_KEYS[e.k]) {
        const key = e[TWIN_KEYS[e.k]]; this.purgeDerived((x) => x.k === e.k && x[TWIN_KEYS[e.k]] === key, frame.t - 1);
      }
    }
  }
  purgeDerived(match, tmin) {
    const log = this.eventLog; for (let i = log.length - 1; i >= 0 && log[i].t >= tmin; i--) if (log[i].derived && match(log[i])) log.splice(i, 1);
    for (let i = this.frames.length - 1; i >= 0 && this.frames[i].t >= tmin; i--) { const f = this.frames[i]; if (f.ev.some((x) => x.derived && match(x))) f.ev = f.ev.filter((x) => !(x.derived && match(x))); }
  }
  load(frames) {
    this.frames = []; this.eventLog = []; this.bursts = []; this.exact = { hp: false, brv: false }; this.chaseEnds = false; this.assists = new Map(); this.calls = new Map(); this.shots.reset(); this.spawns.reset(); this.runs.reset(); this.stageLog.reset();
    for (const f of frames) for (const e of f.ev) { if (e.k === 'hit' && !e.derived) this.exact[e.kind] = true; else if (e.k === 'chaseEnd') this.chaseEnds = true; }   // a whole replay: known up front
    this.decided = null; frames.forEach((f) => this.push(f)); if (!this.live) this.trim();
    this.started = true; this.clock = this.tMin; this.cursor = 0; this.syncChars(true);
  }
  /** Hand an event to every listener. One listener throwing (an effect, a viewer, the log) must neither starve the later ones (the audio player is among them) nor stop tick() before the cursor advanced
   *  (the same frame's events would be replayed every frame and everything after it, sounds included, would never be delivered): the error is reported once and the loop goes on. */
  emit(e) {
    for (const l of this.listeners) { try { l(e); } catch (err) { const k = String(err && err.message); if (!(this._lerr || (this._lerr = new Set())).has(k)) { this._lerr.add(k); console.error('spectator listener:', err); } } }
  }
  /** Index of the last frame with t <= time. */
  indexAt(t) {
    const fr = this.frames; let lo = 0, hi = fr.length - 1;
    if (!fr.length || t < fr[0].t) return -1;
    while (lo < hi) { const m = (lo + hi + 1) >> 1; if (fr[m].t <= t) lo = m; else hi = m - 1; }
    return lo;
  }
  seek(t) {
    this.clock = Math.min(Math.max(t, this.tMin), this.duration);
    this.cursor = this.indexAt(this.clock) + 1; this.scale = this.scaleTarget = 1; this.syncChars(true);
    this.emit({ k: '_seek' });
  }
  slowmo(factor, ms) { this.scaleTarget = factor; this._slowUntil = performance.now() + ms; }
  /** Advance the clock by `dt` real seconds; returns events crossed. */
  tick(dt) {
    if (!this.frames.length) return [];
    if (this._slowUntil && performance.now() > this._slowUntil) { this._slowUntil = 0; this.scaleTarget = 1; }
    this.scale += (this.scaleTarget - this.scale) * Math.min(1, dt * 8);
    const newest = this.duration;
    let adv = dt * this.speed * this.scale;
    if (this.live && !this.decided) {
      const target = newest - this.delay; this.lag = target - this.clock;
      if (this.lag > 1.2) adv = this.lag;                         // far behind (tab was hidden): jump
      else if (this.lag > 0.15) adv *= 1.15;                      // catch up gently (after slow-mo)
      else if (this.lag < -0.05) adv *= 0.5;                      // buffer ran dry: stretch
      if (this.clock + adv > newest) adv = Math.max(0, newest - this.clock);
    } else if (this.paused) adv = 0;
    const prev = this.clock;
    this.clock = Math.min(this.clock + adv, newest); this.syncChars();   // (before the events: a tag-in banner names the character that is on the field now)
    const out = [];
    const fr = this.frames;
    while (this.cursor < fr.length && fr[this.cursor].t <= this.clock) {
      if (fr[this.cursor].t > prev || adv > 0) for (const e of fr[this.cursor].ev) { out.push(e); this.emit(e); }
      this.cursor++;
    }
    if (!this.live && this.clock >= newest && !this.ended) this.ended = true;
    return out;
  }
  /** Interpolated state at the clock. */
  sample(t = this.clock) {
    const fr = this.frames, i = this.indexAt(t);
    if (i < 0) return fr.length ? this._cur(fr[0], fr[0], 0) : null;
    const a = fr[i], b = fr[Math.min(i + 1, fr.length - 1)], k = b === a ? 0 : (t - a.t) / (b.t - a.t);
    return this._cur(a, b, Math.min(1, Math.max(0, k)));
  }
  /** the burst space is around the origin: show the two fighters where the fight was (offsets and facing kept) */
  _burstPlace(w, A, B, t) {
    if (this.burstSpace === 'own' && this.ownBurst(t) === w) { const script = this.frames[Math.max(0, this.indexAt(t))].fighters[w.a].script, ring = charIdAt(this.match, w.a, t) === 29 && script > 8100 && script < 8109; if (A && !ring) { A.x = A.z = A.yaw = 0; A.y = (w.ys && w.ys[script]) ?? A.y; } return; }   // the burster stands over the origin (the game moves Prishe round her ring of orbs), the victim where the stream has them
    if (!A || !B) return; const own = this.ownBurst(t) === w, far = (p) => Math.hypot(p.x, p.z) > 14;
    const moved = w.pre && Math.hypot(A.x, A.z) < 12 && Math.hypot(B.x, B.z) < 12 && (far(w.pre.a) || far(w.pre.b));
    if (moved) { const cx = (w.pre.a.x + w.pre.b.x) / 2, cz = (w.pre.a.z + w.pre.b.z) / 2, y0 = Math.min(w.pre.a.y, w.pre.b.y); for (const f of [A, B]) { f.x += cx; f.z += cz; f.y = y0; } }
    if ((moved || own) && Math.hypot(A.x - B.x, A.z - B.z) < 1.4) { B.x = A.x + Math.sin(A.yaw) * 2.1; B.z = A.z + Math.cos(A.yaw) * 2.1; }   // the retail motions carry them apart; without them the two stand on one spot: face to face
  }
  /** hits and BRV damage of a burst until time t, and which camera cut it is at (a new one per script, and every 2.6 s of a long one) */
  _burstCount(w, t) {
    let hits = 0, brv = 0; for (let i = this.eventLog.length - 1; i >= 0; i--) { const e = this.eventLog[i]; if (e.t < w.t0) break; if (e.t <= t && e.k === 'hit' && e.src === w.a && e.dst === w.b) { hits++; if (e.kind !== 'hp') brv += e.amount || 0; } }
    let cut = 0, from = w.t0; w.scripts.forEach((s, i) => { if (s.t <= t) { cut = i; from = s.t; } }); return { hits, brv, cut: cut + Math.floor((t - from) / 2.6) };
  }
  _rootOf(a, b, k, i) {
    const s = a.fighters[i], n = b.fighters[i], kk = Math.hypot(n.x - s.x, n.z - s.z) > 30 || n.out !== s.out || this.ownBurst(a.t) !== this.ownBurst(b.t) ? 0 : k;   // teleports (tag in, hand-over) do not slide
    return { x: lerp(s.x, n.x, kk), y: lerp(s.y, n.y, kk), z: lerp(s.z, n.z, kk), yaw: lerpAngle(s.yaw, n.yaw, kk) };
  }
  /** where fighter i is drawn at time t: {x, y, z, yaw}, like sample() but without its buffer (effects ask for many past moments per frame) */
  rootAt(i, t) {
    const fr = this.frames; if (!fr.length) return null;
    const j = Math.max(0, this.indexAt(t)), a = fr[j], b = fr[Math.min(j + 1, fr.length - 1)], k = b === a ? 0 : Math.min(1, Math.max(0, (t - a.t) / (b.t - a.t)));
    if (!a.fighters[i]) return null; const r = this._rootOf(a, b, k, i), w = this.burstAt(t);
    if (w && (i === w.a || i === w.b)) { const o = this._rootOf(a, b, k, i === w.a ? w.b : w.a); if (i === w.a) this._burstPlace(w, r, o, t); else this._burstPlace(w, o, r, t); }
    return r;
  }
  _cur(a, b, k) {
    if (!this._buf || this._buf.fighters.length !== a.fighters.length) this._buf = { fighters: a.fighters.map(() => ({})), timer: 0, t: 0, f: 0 };
    const o = this._buf; { const ea = a.ents || [], eb = b.ents || []; o.ents = ea.map((x) => { const y = k > 0 ? eb.find((z) => z.id === x.id) : null; return y ? { ...x, x: lerp(x.x, y.x, k), y: lerp(x.y, y.y, k), z: lerp(x.z, y.z, k), yaw: lerpAngle(x.yaw, y.yaw, k), pitch: lerp(x.pitch, y.pitch, k) } : x; }); }
    o.timer = a.timer; o.t = lerp(a.t, b.t, k); o.f = a.f; o.k = k;
    a.fighters.forEach((s, i) => {
      const n = b.fighters[i], d = o.fighters[i];
      Object.assign(d, this._rootOf(a, b, k, i));
      d.hp = lerp(s.hp, n.hp, k); d.brv = lerp(s.brv, n.brv, k); d.assist = s.assist < 0 || n.assist < 0 ? s.assist : lerp(s.assist, n.assist, k); d.ex = lerp(s.ex, n.ex, k);
      d.script = s.script; d.motion = s.motion; d.mt = s.mt + (n.script === s.script && n.motion === s.motion && !s.frozen && n.mt >= s.mt ? (n.mt - s.mt) * k : 0); d.air = s.air; d.down = s.down; d.broken = s.broken; d.exMode = s.exMode; d.form = s.form; d.exBurst = s.exBurst; d.summon = s.summon; d.assistOn = s.assistOn; d.out = s.out || !!s.hidden; d.hidden = !!s.hidden; d.guard = s.guard; d.ko = s.ko; d.frozen = s.frozen; d.hpAtk = s.hpAtk; d.target = s.target;
    });
    const w = this.burstAt(o.t); o.cine = null;
    if (w) {
      const A = o.fighters[w.a], B = o.fighters[w.b];
      this._burstPlace(w, A, B, o.t);
      const sc = A ? A.script : 0, dur = o.t - w.t0, phase = sc >= 8600 ? 3 : sc >= 8500 ? 2 : sc >= 8100 ? 1 : 0;
      const ease = Math.min(1, dur / .35, w.t1 != null ? (w.t1 - o.t) / .5 : 1);
      o.cine = { gt: o.t, a: w.a, b: w.b, t0: w.t0, t1: w.t1, phase, k: Math.max(0, ease), ...this._burstCount(w, o.t), dmg: Math.max(0, w.hp0 - (B ? B.hp : w.hp0)), name: w.name, w };
    }
    return o;
  }
  /** Fighters currently on the field (not tagged out). */
  static onField(sample) { return sample.fighters.map((s, i) => (s.out ? -1 : i)).filter((i) => i >= 0); }
}
