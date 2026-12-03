// Battle HUD: crystal gauges and plates in the game's style. Pure DOM, updated every frame from a session sample.
import { h, fmtNum, fmtClock } from './dom.js';
import { charName, teamColor, modeName, stageName } from '../protocol.js';
import { monogram, playerLabel } from './common.js';

function gauge(cls) {
  const fill = h('i', { class: 'g-fill' }), trail = h('i', { class: 'g-trail' });
  return { el: h('div', { class: 'gauge ' + cls }, trail, fill, h('i', { class: 'g-sheen' })), fill, trail };
}

class Plate {
  constructor(f, i, compact) {
    this.f = f; this.i = i; this.compact = compact; this.shown = { hp: f.hpMax, brv: f.brvMax * 0.7, ex: 0 }; this.trailHp = f.hpMax; this.last = {};
    this.hp = gauge('hp'); this.brv = gauge('brv'); this.ex = gauge('ex');
    this.hpNum = h('b', { class: 'num hp-num' }, fmtNum(f.hpMax)); this.brvNum = h('b', { class: 'num brv-num' }, '0');
    this.asDots = h('span', { class: 'assist', title: 'Assist gauge' }, h('i', { class: 'a1' }), h('i', { class: 'a2' }));
    this.flag = h('span', { class: 'fp-flag' });
    this.reserve = h('div', { class: 'reserve' });
    this.el = h('div', { class: 'fplate' + (compact ? ' compact' : ''), style: { '--tc': teamColor(f.team) }, 'data-slot': i, role: 'group', 'aria-label': `${charName(f.charId)}, ${playerLabel(f)}` },
      h('div', { class: 'fp-id' }, monogram(f), h('div', { class: 'fp-names' }, h('b', null, charName(f.charId)), h('small', null, playerLabel(f))), this.flag),
      h('div', { class: 'fp-brv' }, h('span', { class: 'tag' }, 'BRV'), this.brvNum, this.brv.el),
      h('div', { class: 'fp-hp' }, h('span', { class: 'tag' }, 'HP'), this.hpNum, h('small', { class: 'max' }, '/ ' + fmtNum(f.hpMax)), this.hp.el),
      h('div', { class: 'fp-ex' }, h('span', { class: 'tag' }, 'EX'), this.ex.el, this.asDots), this.reserve);
  }
  update(s, dt) {
    const f = this.f, k = Math.min(1, dt * 10);
    this.shown.hp += (s.hp - this.shown.hp) * k; this.shown.brv += (s.brv - this.shown.brv) * k; this.shown.ex += (s.ex - this.shown.ex) * k;
    if (this.trailHp > this.shown.hp) this.trailHp = Math.max(this.shown.hp, this.trailHp - f.hpMax * dt * 0.25); else this.trailHp = this.shown.hp;
    const pct = (v, m) => Math.max(0, Math.min(1, v / m));
    this.hp.fill.style.transform = `scaleX(${pct(this.shown.hp, f.hpMax)})`; this.hp.trail.style.transform = `scaleX(${pct(this.trailHp, f.hpMax)})`;
    const over = this.shown.brv > f.brvMax;
    this.brv.fill.style.transform = `scaleX(${pct(this.shown.brv, f.brvMax)})`; this.brv.el.classList.toggle('over', over);
    this.hp.el.classList.toggle('low', pct(this.shown.hp, f.hpMax) < 0.25); this.ex.el.classList.toggle('full', !s.exMode && s.ex >= 0.995); this.brvNum.classList.toggle('over', over);
    this.ex.fill.style.transform = `scaleX(${s.exMode ? 1 : pct(this.shown.ex, 1)})`;
    const hp = Math.round(this.shown.hp), br = Math.round(this.shown.brv);
    if (hp !== this.last.hp) { this.hpNum.textContent = fmtNum(hp); this.last.hp = hp; }
    if (br !== this.last.br) { this.brvNum.textContent = fmtNum(br); this.last.br = br; }
    const cls = [s.ko ? 'ko' : '', s.out ? 'out' : '', s.exMode ? 'exmode' : '', s.broken && !s.out ? 'broken' : ''].join(' ');
    if (cls !== this.last.cls) { this.el.className = 'fplate' + (this.compact ? ' compact' : '') + ' ' + cls; this.last.cls = cls; }
    this.asDots.style.visibility = s.assist < 0 ? 'hidden' : ''; { const a = Math.max(0, s.assist) * 2; this.asDots.firstChild.style.transform = `scaleX(${Math.min(1, a)})`; this.asDots.lastChild.style.transform = `scaleX(${Math.max(0, Math.min(1, a - 1))})`; } this.asDots.classList.toggle('ready', s.assist >= 1);
    const fl = s.ko ? 'K.O.' : s.out ? 'Reserve' : s.broken ? 'Break' : s.exMode ? 'EX' : '';
    if (fl !== this.last.fl) { this.flag.textContent = fl; this.last.fl = fl; }
  }
}

export class Hud {
  constructor(match) {
    this.match = match; this.plates = match.fighters.map((f, i) => new Plate(f, i, match.fighters.length > 4));
    this.clock = h('div', { class: 'hud-clock', role: 'timer', 'aria-label': match.limit ? 'Time left' : 'Time elapsed' }, h('b', null, '0:00'));
    this.el = h('div', { class: 'hud' });
    const teams = match.teams.length;
    // Team layouts: two teams get left/right columns; 3+ teams (FFA) get a row along the top; reserves are chips under the active plate.
    this.cols = [];
    if (teams === 2) {
      for (const t of [0, 1]) { const c = h('div', { class: 'hud-col t' + t }); this.cols.push(c); this.el.append(c); }
      match.fighters.forEach((f, i) => this.cols[f.team].append(this.plates[i].el));
      this.el.append(this.clock);
    } else {
      this.row = h('div', { class: 'hud-row' }, this.plates.map((p) => p.el)); this.row.style.setProperty('--n', match.fighters.length);
      this.el.classList.add('hud-ffa'); this.el.append(this.clock, this.row);
    }
    this.el.dataset.teams = teams;
  }
  update(sample, dt) {
    if (!sample) return;
    const sec = String(sample.timer);
    if (sec !== this._timer) { this.clock.firstChild.textContent = fmtClock(sample.timer); this._timer = sec; this.clock.classList.toggle('low', !!this.match.limit && sample.timer <= 30); }
    // within a team, only the active member shows full; others collapse to a thin chip
    const activeByTeam = new Map();
    this.plates.forEach((p, i) => { const s = sample.fighters[i]; p.update(s, dt); if (!s.out && !s.ko) activeByTeam.set(p.f.team, i); });
    this.plates.forEach((p, i) => { const s = sample.fighters[i]; const sameTeam = this.match.fighters.filter((f) => f.team === p.f.team).length > 1; p.el.classList.toggle('chip', sameTeam && s.out && !s.ko); p.el.classList.toggle('gone', sameTeam && s.ko && activeByTeam.has(p.f.team) && activeByTeam.get(p.f.team) !== i); });
  }
  flash(slot, cls) { const p = this.plates[slot]; if (!p) return; p.el.classList.remove(cls); void p.el.offsetWidth; p.el.classList.add(cls); setTimeout(() => p.el.classList.remove(cls), 900); }
}
