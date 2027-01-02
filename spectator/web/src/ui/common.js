import { h, fmtClock, fmtAgo, fmtNum, icon } from './dom.js';
import { fighterName, modeName, stageName, fighterColor } from '../protocol.js';

import { iconEl } from '../charicon.js';
import { stageArt, playerIcon, stripArt, playerBits } from '../art.js';
/** the face badge: the disc's HUD portrait or, without a disc, the initials (charicon.js), following the slot's current character; in the colour (--tc) of the plate it sits in */
export const monogram = (f) => h('span', { class: 'mono-c', 'data-char': f.charId, 'aria-hidden': 'true' }, iconEl(() => [f.charId, f.costume], 'ci', true));
export const faceIcon = (charId, costume = 1, hold = false, name = '') => { const e = iconEl(() => [charId, costume, name], 'ci ci-s', true, hold); e.setAttribute('aria-hidden', 'true'); return e; };
export const playerLabel = (f) => f.human && f.player ? f.player : 'CPU';

/** the "versus" strip of a live card: the eyes of each side's first fighter, the later sides mirrored so that they face the first */
function versus(m) {
  const parts = sidesOf(m).slice(0, 4).map((s, i) => { const el = stripArt(s.fs[0].charId); if (el) { el.style.setProperty('--tc', fighterColor(m, s.fs[0])); if (i % 2) el.classList.add('flip'); } return el; });
  if (parts.length < 2 || !parts.some(Boolean)) return null;
  // two sides face each other across "VS"; three or four stand in a 2 x 2 block (in one row the strips would be too small to see)
  const many = parts.length > 2;
  return h('div', { class: 'mc-vs' + (many ? ' many' : ''), 'aria-hidden': 'true' }, parts.flatMap((p, i) => [i && !many ? h('b', null, 'VS') : null, p || h('span', { class: 'strip' })]));
}

/** Live match card for the lobby (updated in place by update()). */
export function matchCard(m) {
  const rows = m.fighters.map((f, i) => {
    const hpb = h('i'), brb = h('i'), hpn = h('span', { class: 'mc-n hp', 'data-k': 'hp' }, '-'), brn = h('span', { class: 'mc-n brv', 'data-k': 'brv' }, '-');
    const row = h('div', { class: 'mc-row', style: { '--tc': fighterColor(m, f) } },
      h('span', { class: 'mc-tc' }),
      h('div', { class: 'mc-who' }, faceIcon(f.charId, f.costume, false, f.charName), h('b', null, fighterName(f)), h('small', null, playerIcon(f.picon), playerLabel(f))),
      h('div', { class: 'mini-g' }, h('div', { class: 'mini-bar', title: 'HP' }, hpb), h('div', { class: 'mini-bar b', title: 'BRV' }, brb)),
      h('div', { class: 'mc-nums' }, hpn, brn));
    return { row, hpb, brb, hpn, brn, f };
  });
  const clock = h('span', { class: 'mc-clock' }, '--:--');
  const viewers = h('span');
  const a = h('a', { class: 'plate link-plate mcard', href: `#/live/${encodeURIComponent(m.id)}`, 'aria-label': `Watch ${modeName(m.mode)} on ${stageName(m.stage)}` },
    h('div', { class: 'plate-in' },
      h('div', { class: 'mc-head' }, h('span', { class: 'badge live' }, h('i'), 'Live'), h('span', { class: 'badge' }, modeName(m.mode)), stageArt(m.stage), h('span', { class: 'mc-stage' }, stageName(m.stage)), clock),
      versus(m), h('div', { class: 'mc-body' }, rows.map((r) => r.row)),
      h('div', { class: 'mc-foot' }, h('span', { class: 'eye', html: icon.eye }, viewers), h('span', null, `${m.fighters.length} fighters`))));
  const update = (n) => {
    const ck = n.snap && n.snap.timer != null ? fmtClock(n.snap.timer) : '--:--'; if (clock.textContent !== ck) clock.textContent = ck;
    if (viewers.textContent !== String(n.viewers)) viewers.textContent = String(n.viewers);
    rows.forEach((r, i) => {
      const s = n.snap && n.snap.fighters[i]; if (!s) return;
      // diff, not rewrite: only values that changed touch the DOM (a bar is a compositor transform, never a layout)
      const hp = Math.round(s.hp), brv = Math.round(s.brv), key = hp + '|' + brv + '|' + (s.broken ? 1 : 0) + (s.ex ? 1 : 0) + (s.out ? 1 : 0) + (s.ko ? 1 : 0);
      if (r.key === key) return; r.key = key;
      r.hpb.style.transform = `scaleX(${Math.max(0, Math.min(1, s.hp / r.f.hpMax))})`;
      r.brb.style.transform = `scaleX(${Math.max(0, Math.min(1, s.brv / r.f.brvMax))})`;
      r.hpn.textContent = String(hp); r.brn.textContent = String(brv);
      r.row.classList.toggle('broken', !!s.broken); r.row.classList.toggle('ex', !!s.ex);
      r.row.classList.toggle('out', !!s.out && !s.ko); r.row.classList.toggle('ko', !!s.ko);
    });
  };
  update(m);
  return { el: a, update, n: m.fighters.length };
}

export function sidesOf(m) {
  const by = new Map();
  m.fighters.forEach((f) => { if (!by.has(f.team)) by.set(f.team, []); by.get(f.team).push(f); });
  return [...by.entries()].map(([team, fs]) => ({ team, fs, win: m.result && m.result.winner === team }));
}

const outcome = (m, team) => (!m.result ? '' : m.result.winner < 0 ? 'Draw' : m.result.winner === team ? 'Win' : 'Loss');

const playerNames = (fs) => fs.map((f, i) => [i ? (i === fs.length - 1 ? ' and ' : ', ') : null, f.human && f.player ? h('b', null, ...playerBits(f)) : 'CPU']).flat().filter(Boolean);
const list = (parts) => parts.flatMap((p, i) => (i ? [', ', ...p] : p));
/** who beat whom, as a sentence; `mine` = the side whose page it is on, which is then left out */
function battleLine(m, sides, mine) {
  const sideNames = m.details && m.details.replay ? (fs) => [h('b', null, fs.map((f) => fighterName(f)).join(' and '))] : playerNames;   // a converted Battle Replay save has no player names
  const w = sides.find((s) => s.win), rest = sides.filter((s) => s !== (mine || w));
  if (mine) return ['Against ', ...list(rest.map((s) => sideNames(s.fs)))];
  if (w) return [h('span', { class: 'won' }, ...sideNames(w.fs)), h('span', { class: 'ag' }, ' beat '), ...list(rest.map((s) => sideNames(s.fs)))];
  return sides.flatMap((s, i) => [i ? ' against ' : null, ...sideNames(s.fs)]).filter(Boolean).concat(m.result ? ', a draw' : '');
}

/** One battle in a list. `me` = the player whose page it is on ({name}): their side comes first, with the result, the change of their rating and the name they used then. */
export function matchRow(m, me = null) {
  const sides = sidesOf(m), n = m.fighters.length;
  // the server says which side was theirs; an older one does not: then the name decides
  const mine = me ? m.fighters.filter((f) => f.human && (m.mySlot != null && m.mySlot >= 0 ? f.pid === m.mySlot : f.player === me.name)) : [];
  if (mine.length) sides.sort((a, b) => (b.team === mine[0].team) - (a.team === mine[0].team)); else sides.sort((a, b) => b.win - a.win);
  const res = mine.length ? outcome(m, mine[0].team) : m.mySlot >= 0 ? 'Watched' : '', d = m.ratingDelta;
  const as = (f) => (mine.includes(f) && f.player && f.player !== me.name ? h('small', null, ` under the name ${f.player}`) : null);
  const day = new Date(m.startedAt);
  return h('a', { class: 'hrow' + (me ? ' mine' : ''), href: `#/match/${encodeURIComponent(m.id)}` },
    h('div', { class: 'hr-in' },
      me ? h('div', { class: 'h-res', 'data-res': res }, h('b', null, res), d != null ? h('small', { title: 'Change of the rating' }, `${d < 0 ? '\u2212' : '+'}${Math.abs(d).toFixed(1)}`) : null)
        : h('span', { class: 'h-play', 'aria-hidden': 'true', html: icon.play }),
      h('div', { class: 'h-main' },
        h('p', { class: 'h-line' }, ...battleLine(m, sides, mine.length ? sides[0] : null)),
        h('div', { class: 'sides' }, sides.flatMap((s, k) => [k ? h('i', null, 'vs') : null, h('span', { class: 'side' + (s.win ? ' win' : ''), style: { '--tc': fighterColor(m, s.fs[0]) } },
          s.fs.map((f, i) => [i ? ' / ' : '', h('span', null, faceIcon(f.charId, f.costume, false, f.charName), fighterName(f)), as(f)]).flat())]))),
      h('div', { class: 'stage-cell' }, stageArt(m.stage), h('span', null, h('span', { class: 'h-stage' }, stageName(m.stage)),
        h('small', { class: 'h-mode', title: m.watchers && m.watchers.length ? `Watching: ${m.watchers.join(', ')}` : '' }, modeName(m.mode), m.mode === 'group' && m.roomSize ? ` · room of ${m.roomSize}` : '', m.result && m.result.reason === 'time' ? ' · time up' : '', m.details && m.details.replay ? ' · saved replay' : '', n > 2 ? ` · ${n} fighters` : ''))),
      h('div', { class: 'when' }, h('time', { datetime: day.toISOString() }, h('span', { class: 't-ago' }, fmtAgo(m.startedAt)), h('span', { class: 't-day' }, day.toLocaleTimeString(undefined, { hour: 'numeric', minute: '2-digit' }))), h('span', null, fmtClock(m.duration || 0)))));
}
export const emptyState = (title, text) => h('div', { class: 'plate' }, h('div', { class: 'plate-in empty' }, h('b', null, title), text));
/** while a part loads: quiet bars in the shape of what is coming, so nothing jumps when it arrives (shape: rows, or one block: duel | player | chart | stage); the words are for screen readers */
export const spinner = (t = 'Loading', shape = 'rows', n = 6) => h('div', { class: 'sk sk-' + shape, role: 'status' }, h('span', { class: 'sr-only' }, t + '...'), Array.from({ length: shape === 'rows' ? n : 0 }, () => h('i')));
/** opens a replay file saved from this site (the file input lives in the shell) */
export const openReplayBtn = (cls = 'btn small') => h('button', { class: cls, type: 'button', id: 'open-file', title: 'Works offline', onclick: () => document.getElementById('replay-file').click() }, h('span', { html: icon.open }), 'Open a replay file');
