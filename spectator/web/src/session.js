// Playback of one match: a frame buffer, a clock, interpolation and event dispatch. Used for live (clock follows the newest frame
// minus a jitter delay), replays (seekable, variable speed) and local replay files.

const lerp = (a, b, t) => a + (b - a) * t;
const lerpAngle = (a, b, t) => { let d = ((b - a + Math.PI) % (2 * Math.PI) + 2 * Math.PI) % (2 * Math.PI) - Math.PI; return a + d * t; };

/** Events the stream did not carry are derived from state changes (HP/BRV drops, KO and EX flags, tagged-out flag). */
export function deriveEvents(prev, cur, n) {
  const have = new Set(cur.ev.map((e) => e.k + ':' + (e.dst ?? e.src)));
  const out = [];
  for (let i = 0; i < cur.fighters.length; i++) {
    const a = prev.fighters[i], b = cur.fighters[i]; if (!a || !b) continue;
    const foe = () => { let best = -1, bd = 1e12; cur.fighters.forEach((o, j) => { if (j !== i && !o.out && !o.ko && n.fighters[j].team !== n.fighters[i].team) { const d = (o.x - b.x) ** 2 + (o.z - b.z) ** 2; if (d < bd) { bd = d; best = j; } } }); return best; };
    if (b.hp < a.hp - 0.5 && !have.has('hit:' + i)) out.push({ k: 'hit', kind: 'hp', dst: i, src: foe(), amount: a.hp - b.hp, f: cur.f, derived: true });
    else if (b.brv < a.brv - 0.5 && !have.has('hit:' + i) && !b.out) out.push({ k: 'hit', kind: 'brv', dst: i, src: foe(), amount: a.brv - b.brv, f: cur.f, derived: true });
    // (no derived BRV Break: bravery at 0 is also what an HP attack leaves its attacker; the stream carries the real break event and flag)
    if (b.ko && !a.ko && !have.has('ko:' + i)) out.push({ k: 'ko', dst: i, src: foe(), f: cur.f, derived: true });
    if (b.exMode && !a.exMode && !have.has('exOn:' + i)) out.push({ k: 'exOn', src: i, f: cur.f, derived: true });
    if (!b.exMode && a.exMode && !have.has('exOff:' + i)) out.push({ k: 'exOff', src: i, f: cur.f, derived: true });
    if (a.out && !b.out && !have.has('tagIn:' + i)) out.push({ k: 'tagIn', src: i, dst: -1, f: cur.f, derived: true });
  }
  return out;
}

export class Session {
  constructor(match, { live = false, delay = 0.4 } = {}) {
    this.match = match; this.live = live; this.delay = delay;
    this.frames = []; this.clock = 0; this.speed = 1; this.paused = false; this.scale = 1; this.scaleTarget = 1;
    this.cursor = 0; this.ended = false; this.endEvent = null; this.listeners = new Set(); this.eventLog = [];
    this.fps = 30; this.started = false; this.lag = 0;
  }
  on(f) { this.listeners.add(f); return () => this.listeners.delete(f); }
  get duration() { return this.frames.length ? this.frames[this.frames.length - 1].t : 0; }
  get t0() { return this.frames.length ? this.frames[0].t : 0; }

  push(frame) {
    const last = this.frames[this.frames.length - 1];
    if (last && frame.f <= last.f) return;
    if (last) frame.ev = frame.ev.concat(deriveEvents(last, frame, this.match));
    this.frames.push(frame);
    for (const e of frame.ev) { e.t = frame.t; this.eventLog.push(e); }
    if (this.live && !this.started) { this.started = true; this.clock = Math.max(0, frame.t - this.delay); }
  }
  load(frames) {
    this.frames = []; this.eventLog = [];
    frames.forEach((f) => this.push(f));
    this.started = true; this.clock = this.t0; this.cursor = 0;
  }
  /** Index of the last frame with t <= time. */
  indexAt(t) {
    const fr = this.frames; let lo = 0, hi = fr.length - 1;
    if (!fr.length || t < fr[0].t) return -1;
    while (lo < hi) { const m = (lo + hi + 1) >> 1; if (fr[m].t <= t) lo = m; else hi = m - 1; }
    return lo;
  }
  seek(t) {
    this.clock = Math.min(Math.max(t, this.t0), this.duration);
    this.cursor = this.indexAt(this.clock) + 1; this.scale = this.scaleTarget = 1;
    for (const f of this.listeners) f({ k: '_seek' });
  }
  slowmo(factor, ms) { this.scaleTarget = factor; this._slowUntil = performance.now() + ms; }
  /** Advance the clock by `dt` real seconds; returns events crossed. */
  tick(dt) {
    if (!this.frames.length) return [];
    if (this._slowUntil && performance.now() > this._slowUntil) { this._slowUntil = 0; this.scaleTarget = 1; }
    this.scale += (this.scaleTarget - this.scale) * Math.min(1, dt * 8);
    const newest = this.duration;
    let adv = dt * this.speed * this.scale;
    if (this.live) {
      const target = newest - this.delay; this.lag = target - this.clock;
      if (this.lag > 1.2) adv = this.lag;                         // far behind (tab was hidden): jump
      else if (this.lag > 0.15) adv *= 1.15;                      // catch up gently (after slow-mo)
      else if (this.lag < -0.05) adv *= 0.5;                      // buffer ran dry: stretch
      if (this.clock + adv > newest) adv = Math.max(0, newest - this.clock);
    } else if (this.paused) adv = 0;
    const prev = this.clock;
    this.clock = Math.min(this.clock + adv, newest);
    const out = [];
    const fr = this.frames;
    while (this.cursor < fr.length && fr[this.cursor].t <= this.clock) {
      if (fr[this.cursor].t > prev || adv > 0) for (const e of fr[this.cursor].ev) { out.push(e); for (const l of this.listeners) l(e); }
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
  _cur(a, b, k) {
    if (!this._buf || this._buf.fighters.length !== a.fighters.length) this._buf = { fighters: a.fighters.map(() => ({})), timer: 0, t: 0, f: 0 };
    const o = this._buf; { const ea = a.ents || [], eb = b.ents || []; o.ents = ea.map((x) => { const y = k > 0 ? eb.find((z) => z.id === x.id) : null; return y ? { ...x, x: lerp(x.x, y.x, k), y: lerp(x.y, y.y, k), z: lerp(x.z, y.z, k), yaw: lerpAngle(x.yaw, y.yaw, k), pitch: lerp(x.pitch, y.pitch, k) } : x; }); }
    o.timer = a.timer; o.t = lerp(a.t, b.t, k); o.f = a.f; o.k = k;
    a.fighters.forEach((s, i) => {
      const n = b.fighters[i], d = o.fighters[i];
      const jump = Math.hypot(n.x - s.x, n.z - s.z) > 30 || n.out !== s.out;          // teleports (tag in, hand-over) do not slide
      const kk = jump ? 0 : k;
      d.x = lerp(s.x, n.x, kk); d.y = lerp(s.y, n.y, kk); d.z = lerp(s.z, n.z, kk); d.yaw = lerpAngle(s.yaw, n.yaw, kk);
      d.hp = lerp(s.hp, n.hp, k); d.brv = lerp(s.brv, n.brv, k); d.assist = s.assist < 0 || n.assist < 0 ? s.assist : lerp(s.assist, n.assist, k); d.ex = lerp(s.ex, n.ex, k);
      d.script = s.script; d.motion = s.motion; d.mt = s.mt + (n.script === s.script && n.motion === s.motion && !s.frozen ? (n.mt - s.mt) * k : 0); d.air = s.air; d.down = s.down; d.broken = s.broken; d.exMode = s.exMode; d.exBurst = s.exBurst; d.summon = s.summon; d.assistOn = s.assistOn; d.out = s.out; d.guard = s.guard; d.ko = s.ko; d.frozen = s.frozen; d.target = s.target;
    });
    return o;
  }
  /** Fighters currently on the field (not tagged out). */
  static onField(sample) { return sample.fighters.map((s, i) => (s.out ? -1 : i)).filter((i) => i >= 0); }
}
