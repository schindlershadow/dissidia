import { h, fmtNum } from './dom.js';
import { listPlayers, getPlayer, charName } from '../protocol.js';
import { matchRow, emptyState, spinner } from './common.js';

export function playersPage(root) {
  document.title = 'Players - Dissidia 012 Spectator';
  const body = h('div', { class: 'grid' }, spinner());
  const inp = h('input', { type: 'search', placeholder: 'Find a player', 'aria-label': 'Find a player' });
  root.append(h('div', { class: 'page-head' }, h('div', null, h('div', { class: 'eyebrow' }, 'Roll of fighters'), h('h1', null, 'Players'))), h('div', { class: 'filters' }, h('label', { class: 'field' }, h('span', null, 'Name'), inp)), body);
  let alive = true, t;
  const load = async () => {
    try {
      const ps = await listPlayers({ q: inp.value }); if (!alive) return;
      body.replaceChildren(...(ps.length ? ps.map((p) => {
        const top = Object.entries(p.chars).sort((a, b) => b[1] - a[1])[0];
        return h('a', { class: 'plate link-plate', href: `#/player/${encodeURIComponent(p.name)}` }, h('div', { class: 'plate-in' },
          h('h2', null, p.name), h('div', { style: { color: 'var(--mist)', margin: '4px 0 8px' } }, `Plays ${top ? charName(+top[0]) : '-'} most`),
          h('div', { style: { display: 'flex', gap: '22px' } }, ...[['Matches', p.matches], ['Wins', p.wins], ['Win rate', Math.round(p.wins / Math.max(1, p.matches) * 100) + '%']].map(([l, v]) => h('div', { class: 'stat', style: { padding: 0, textAlign: 'left' } }, h('b', { style: { fontSize: '1.4rem' } }, v), h('span', null, l))))));
      }) : [emptyState('No players found', '')]));
    } catch (e) { body.replaceChildren(emptyState('Cannot load players', e.message)); }
  };
  inp.addEventListener('input', () => { clearTimeout(t); t = setTimeout(load, 250); });
  load();
  return () => { alive = false; };
}

export function playerPage(root, name) {
  document.title = `${name} - Dissidia 012 Spectator`;
  const body = h('div', null, spinner());
  root.append(h('a', { class: 'btn small', href: '#/players' }, 'All players'), body);
  let alive = true;
  getPlayer(name).then((p) => {
    if (!alive) return;
    const chars = Object.entries(p.chars).sort((a, b) => b[1] - a[1]);
    body.replaceChildren(
      h('div', { class: 'page-head', style: { marginTop: '14px' } }, h('div', null, h('div', { class: 'eyebrow' }, 'Fighter'), h('h1', null, p.name))),
      h('div', { class: 'stat-grid' }, ...[['Matches', p.matches], ['Wins', p.wins], ['Losses', p.losses ?? p.matches - p.wins], ['Win rate', Math.round(p.wins / Math.max(1, p.matches) * 100) + '%']].map(([l, v]) => h('div', { class: 'plate' }, h('div', { class: 'plate-in stat' }, h('b', null, v), h('span', null, l))))),
      h('h2', { style: { margin: '18px 0 8px' } }, 'Most played'),
      h('div', { class: 'plate' }, h('div', { class: 'plate-in' }, h('table', { class: 'data' }, h('thead', null, h('tr', null, h('th', null, 'Character'), h('th', { style: { textAlign: 'right' } }, 'Matches'))),
        h('tbody', null, chars.slice(0, 6).map(([c, n]) => h('tr', null, h('td', null, charName(+c)), h('td', { class: 'num' }, fmtNum(n)))))))),
      h('h2', { style: { margin: '22px 0 10px' } }, 'Recent battles'), h('div', { class: 'rows' }, p.recent.map(matchRow)));
  }).catch((e) => body.replaceChildren(emptyState('Player not found', e.message)));
  return () => { alive = false; };
}
