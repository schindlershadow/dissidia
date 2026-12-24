// The end-of-match screen (live and replay) and the standalone "this match has finished" page: winner banner, per-fighter tally, buttons.
import { h, fmtClock, fmtNum, tick } from './dom.js';
import { charIdAt } from '../chartrack.js';
import { rivalHref } from './rivals.js';
import { charName, modeName, fighterColor, hasRealTeams } from '../protocol.js';
import { faceIcon } from './common.js';
import { playerTag, winLettering, rankLettering } from '../art.js';

/** per-fighter stats: the server's RESULT (kills, damage, BRV dealt, HP left) + counts from the watched events (breaks, EX bursts, summons, assists, time alive) */
export function tally(match, result, events = []) {
  const dur = result ? result.duration : 0;
  const rows = match.fighters.map((f, i) => {
    const st = (result && result.stats && result.stats.find((x) => x.slot === f.slot)) || {};
    const mine = (k, who) => events.filter((e) => e.k === k && e[who] === f.slot).length;
    const ko = events.find((e) => e.k === 'ko' && e.dst === f.slot);
    return { f, i, entered: st.started !== false, kills: st.kills ?? mine('ko', 'src'), brv: st.brvDealt ?? 0, hp: st.damage ?? 0, breaks: events.length ? mine('brvBreak', 'src') : (st.breaks ?? 0), ex: mine('exBurst', 'src'),
      summons: mine('summon', 'src'), assists: mine('assist', 'src'), left: st.hp ?? 0, alive: ko ? ko.t : dur, ko: !!ko };
  });
  const teams = new Map();
  rows.forEach((r) => { const t = teams.get(r.f.team) || { team: r.f.team, left: 0, kills: 0 }; t.left += r.left; t.kills += r.kills; teams.set(r.f.team, t); });
  const win = result ? result.winner : -1;
  const order = [...teams.values()].sort((a, b) => (b.team === win) - (a.team === win) || b.left - a.left || b.kills - a.kills);
  rows.forEach((r) => { r.place = order.findIndex((t) => t.team === r.f.team) + 1; });
  return rows;
}
const ord = (n) => n + (n === 1 ? 'st' : n === 2 ? 'nd' : n === 3 ? 'rd' : 'th');

/** opts: { onReplay, replayHref, noResult, saved: 'yes'|'no'|'unknown', events, replay (the end of a stored replay), after (rivals.js battleContext of a stored battle) } */
export function buildEnd(match, result, opts = {}) {
  const noResult = opts.noResult || !result || (result.winner < 0 && !(result.stats && result.stats.length));
  const win = result ? result.winner : -1, team = match.teams[win];
  const rows = noResult ? [] : tally(match, result, opts.events || []), planned = (result && result.planned) || [];
  const won = match.fighters.filter((f) => f.team === win), named = (f) => charName(f.charId) + (f.human && f.player ? ` (${f.player})` : '');
  const winner = !won.length ? 'No winner' : hasRealTeams(match) ? `${team ? team.name + ': ' : ''}${won.map((f) => charName(f.charId)).join(' & ')}` : `${won.map(named).join(' & ')} wins`;
  // `l` = the column's name: on a narrow stage every fighter is a block of labelled values, and a count of 0 is left out there
  const num = (l, v, cls = '') => h('td', { class: 'num ' + cls + (v === 0 && !cls ? ' zero' : ''), 'data-l': l }, v);
  const total = (l, v) => { const s = h('span', null, fmtNum(v)); if (v > 9) tick(s, 0, v, fmtNum, 600); return num(l, s, 'main'); };   // only the two damage totals settle; the rest of the table reads at once
  const th = (t) => h('th', { style: { textAlign: 'right' } }, t);
  const body = noResult ? h('p', { class: 'end-note' }, 'The match ended. The result was not received (a player may have left or lost connection).')
    : h('div', { class: 'plate' }, h('div', { class: 'plate-in', style: { padding: '8px 14px', overflowX: 'auto' } }, h('table', { class: 'data end-tally' },
      h('thead', null, h('tr', null, h('th', null, 'Place'), h('th', null, 'Fighter'), ['KOs', 'BRV dealt', 'HP dealt', 'Breaks', 'EX bursts', 'Summons', 'Assists', 'Time alive'].map(th))),
      h('tbody', null, [...rows].sort((a, b) => a.place - b.place || a.i - b.i).flatMap((r) => [h('tr', { class: (r.f.team === win ? 'win' : '') + (r.entered ? '' : ' dim') },
        h('td', { class: 'e-place' }, rankLettering(r.place, ord(r.place))), h('td', { class: 'e-who', style: { color: fighterColor(match, r.f) } }, faceIcon(r.f.charId, r.f.costume), fought(r.i), r.f.human && r.f.player ? [' ', playerTag(r.f)] : null),
        num('KOs', r.kills, 'main'), total('BRV dealt', r.brv), total('HP dealt', r.hp), num('Breaks', r.breaks), num('EX bursts', r.ex),
        num('Summons', r.summons), num('Assists', r.assists), num('Time alive', r.entered ? (r.ko ? fmtClock(r.alive) : 'survived') : 'did not enter')),
        ...planned.filter((q) => q.slot === r.f.slot).map((q) => h('tr', { class: 'dim planned' }, h('td', null, ''), h('td', { class: 'e-who', style: { color: fighterColor(match, r.f) } }, '+ ' + charName(q.charId) + ' (partner)'),
          h('td', { class: 'num', colspan: 7 }, 'did not enter'), h('td', null, '')))])))));
  // every character the slot fought as, the last one last ("Lightning, then Vaan"): the head of the page names the first, this table the last
  function fought(i) { const seq = [charIdAt(match, i, -1e9)]; for (const s of (match.charSwaps && match.charSwaps[i]) || []) if (s.to > 0 && s.to !== seq[seq.length - 1]) seq.push(s.to); return seq.filter(Boolean).map(charName).join(', then ') || charName(match.fighters[i].charId); }
  // a stored battle: what it did to the players' ratings and to the pair's score, and the way on (rivals.js battleContext; all of it only where the data says so)
  const after = h('div', { class: 'end-after', id: 'end-after', hidden: true }), back = h('a', { class: 'btn', id: 'end-back', href: opts.replay ? '#/history' : '#/' }, opts.replay ? 'Back to battles' : 'Back to live battles');
  if (opts.after && !noResult) opts.after.then(({ pair, rating }) => {
    const sign = (d) => (Math.abs(d) < 0.05 ? '0.0' : `${d < 0 ? '\u2212' : '+'}${Math.abs(d).toFixed(1)}`);
    if (rating.length) after.append(h('p', { id: 'end-rating' }, 'Rating: ', rating.flatMap((x, k) => [k ? ', ' : null, h('b', { style: { color: fighterColor(match, x.f) } }, x.p.name), ' ', h('span', { class: x.d < 0 ? 'down' : 'up' }, sign(x.d))])));
    if (pair) {
      const [a, b] = pair.wins, [A, B] = pair.r.players.map((p) => p.name), now = pair.latest, lead = a === b ? null : a > b ? [A, B, a, b] : [B, A, b, a];
      after.append(h('p', { id: 'end-rivalry' }, h('a', { href: rivalHref(pair.r) }, lead ? `${lead[0]} ${now ? 'now leads' : 'led'} ${lead[1]} ${lead[2]}\u2013${lead[3]}` : `${A} and ${B} ${now ? 'are now' : 'were'} level at ${a}\u2013${b}`, now ? '' : ' after this battle')));
      const nx = pair.have[pair.i + 1], pv = pair.have[pair.i - 1], go = nx || pv;
      if (go) back.before(h('a', { class: 'btn', id: nx ? 'end-next' : 'end-prev', href: `#/match/${encodeURIComponent(go.id)}`, title: `${A} against ${B}` }, nx ? 'Next battle' : 'Their earlier battle'));
    }
    after.hidden = !after.firstChild;
  });
  const acts = h('div', { class: 'acts' });
  if (opts.replayHref) acts.append(h('a', { class: 'btn primary', id: 'end-replay', href: opts.replayHref }, 'Watch replay'));
  else if (opts.onReplay) acts.append(h('button', { class: 'btn primary', id: 'end-replay', type: 'button', onclick: opts.onReplay }, opts.replay ? 'Watch again' : 'Watch replay'));
  acts.append(back);
  const note = opts.saved === 'no' ? h('p', { class: 'end-note', id: 'end-unsaved' }, "This match has ended and wasn't saved (too short, or deleted).") : null;
  return h('div', { class: 'result', role: 'dialog', 'aria-label': 'Match result', id: 'end-screen' }, h('div', { class: 'result-in' },
    h('div', { class: 'sub' }, `${modeName(match.mode)}${result && result.reason === 'time' ? ' - time up' : ''}${opts.finished ? ' - finished' : ''}`),
    h('h2', null, noResult ? 'MATCH ENDED' : win >= 0 ? winLettering() : 'DRAW'),
    noResult ? null : h('div', { class: 'sub', id: 'end-winner', style: { color: won.length ? fighterColor(match, won[0]) : 'var(--crystal)' } }, winner),
    body, after, note, acts));
}
