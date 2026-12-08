// The end-of-match screen (live and replay) and the standalone "this match has finished" page: winner banner, per-fighter tally, buttons.
import { h, fmtClock } from './dom.js';
import { charName, modeName, teamColor } from '../protocol.js';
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

/** opts: { onReplay, replayHref, noResult, saved: 'yes'|'no'|'unknown', events, backHref } */
export function buildEnd(match, result, opts = {}) {
  const noResult = opts.noResult || !result || (result.winner < 0 && !(result.stats && result.stats.length));
  const win = result ? result.winner : -1, team = match.teams[win];
  const rows = noResult ? [] : tally(match, result, opts.events || []), planned = (result && result.planned) || [];
  const names = match.fighters.filter((f) => f.team === win).map((f) => charName(f.charId)).join(' & ');
  const th = (t) => h('th', { style: { textAlign: 'right' } }, t);
  const body = noResult ? h('p', { class: 'end-note' }, 'The match ended. The result was not received (a player may have left or lost connection).')
    : h('div', { class: 'plate' }, h('div', { class: 'plate-in', style: { padding: '8px 14px', overflowX: 'auto' } }, h('table', { class: 'data end-tally' },
      h('thead', null, h('tr', null, h('th', null, 'Place'), h('th', null, 'Fighter'), ['KOs', 'BRV dealt', 'HP dealt', 'Breaks', 'EX bursts', 'Summons', 'Assists', 'Time alive'].map(th))),
      h('tbody', null, [...rows].sort((a, b) => a.place - b.place || a.i - b.i).flatMap((r) => [h('tr', { class: (r.f.team === win ? 'win' : '') + (r.entered ? '' : ' dim') },
        h('td', null, rankLettering(r.place, ord(r.place))), h('td', { style: { color: teamColor(r.f.team) } }, faceIcon(r.f.charId, r.f.costume), charName(r.f.charId), r.f.human && r.f.player ? [' ', playerTag(r.f)] : null),
        h('td', { class: 'num' }, r.kills), h('td', { class: 'num' }, r.brv), h('td', { class: 'num' }, r.hp), h('td', { class: 'num' }, r.breaks), h('td', { class: 'num' }, r.ex),
        h('td', { class: 'num' }, r.summons), h('td', { class: 'num' }, r.assists), h('td', { class: 'num' }, r.entered ? (r.ko ? fmtClock(r.alive) : 'survived') : 'did not enter')),
        ...planned.filter((q) => q.slot === r.f.slot).map((q) => h('tr', { class: 'dim planned' }, h('td', null, ''), h('td', { style: { color: teamColor(r.f.team) } }, '+ ' + charName(q.charId) + ' (partner)'),
          h('td', { class: 'num', colspan: 7 }, 'did not enter'), h('td', null, '')))])))));
  const acts = h('div', { class: 'acts' });
  if (opts.replayHref) acts.append(h('a', { class: 'btn primary', id: 'end-replay', href: opts.replayHref }, 'Watch replay'));
  else if (opts.onReplay) acts.append(h('button', { class: 'btn primary', id: 'end-replay', type: 'button', onclick: opts.onReplay }, 'Watch replay'));
  acts.append(h('a', { class: 'btn', id: 'end-back', href: opts.backHref || '#/' }, 'Back to live battles'));
  const note = opts.saved === 'no' ? h('p', { class: 'end-note', id: 'end-unsaved' }, "This match has ended and wasn't saved (too short, or deleted).") : null;
  return h('div', { class: 'result', role: 'dialog', 'aria-label': 'Match result', id: 'end-screen' }, h('div', { class: 'result-in' },
    h('div', { class: 'sub' }, `${modeName(match.mode)}${result && result.reason === 'time' ? ' - time up' : ''}${opts.finished ? ' - finished' : ''}`),
    h('h2', null, noResult ? 'MATCH ENDED' : win >= 0 ? winLettering() : 'DRAW'),
    noResult ? null : h('div', { class: 'sub', id: 'end-winner', style: { color: team ? team.color : 'var(--crystal)' } }, win >= 0 ? `${team ? team.name + ': ' : ''}${names}` : 'No winner'),
    body, note, acts));
}
