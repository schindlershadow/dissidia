// Floating damage popups above the victim: HP damage = big amount + a small "Attacker -> Victim (move)" line, BRV damage = a small number only.
// Hits that land in quick succession stack upward (per victim) instead of overlapping. Plain DOM (fx layer), same in the 3D and 2D views;
// in 'calm' (reduced motion) the CSS only fades them in place.
import { h, fmtNum } from '../ui/dom.js';
import { charName, fighterColor } from '../protocol.js';

const STACK_MS = 1000, MAX_PER_VICTIM = 4, LIFE = { hp: 1900, brv: 1100 };

/** the name line text for an HP hit: "Cloud -> Tidus" (+ move name). Exported for tests. */
export function popupWho(match, e, move) {
  const a = match.fighters[e.src], v = match.fighters[e.dst];
  return { att: a ? charName(a.charId) : '', vic: v ? charName(v.charId) : '', move: move || '' };
}

export function spawnPop(fx, e, move) {
  const hp = e.kind === 'hp'; if (!e.amount || (!hp && fx.level === 'off')) return null;
  const pops = fx.pops || (fx.pops = new Map()), now = performance.now();
  const list = (pops.get(e.dst) || []).filter((p) => p.el.isConnected && now - p.t < STACK_MS * 1.2);
  const p = fx.pos(e.dst), idx = list.length;
  while (list.length >= MAX_PER_VICTIM) { const o = list.shift(); o.el.remove(); fx.live.delete(o.el); }
  const a = fx.match.fighters[e.src], v = fx.match.fighters[e.dst], w = popupWho(fx.match, e, move);
  const el = h('div', { class: 'fx-dmg ' + (hp ? 'hp' : 'brv'), 'data-kind': e.kind, 'data-dst': e.dst, 'data-src': e.src, 'data-amount': Math.round(e.amount),
    style: { left: Math.round(p.x + (idx % 2 ? 1 : -1) * (idx ? 10 : 0)) + 'px', top: Math.round(p.y - 34) + 'px', '--stack': idx, '--vc': v ? fighterColor(fx.match, v) : '#fff', '--ac': a ? fighterColor(fx.match, a) : '#fff', '--dur': LIFE[hp ? 'hp' : 'brv'] + 'ms' } },
    h('b', { class: 'd-amt' }, (hp ? '-' : '-') + fmtNum(e.amount)),
    hp ? h('span', { class: 'd-who' }, w.att ? [h('i', { class: 'd-a' }, w.att), h('s', { 'aria-hidden': 'true' }, '→'), h('i', { class: 'd-v' }, w.vic)] : h('i', { class: 'd-v' }, w.vic),
      w.move ? h('em', { class: 'd-mv' }, w.move) : null) : null);
  fx.add(el, LIFE[hp ? 'hp' : 'brv'] + 80);
  list.push({ el, t: now }); pops.set(e.dst, list);
  return el;
}
