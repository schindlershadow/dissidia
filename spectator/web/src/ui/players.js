import { h, fmtNum, fmtAgo } from './dom.js';
import { listPlayers, getPlayer, charName, costumeLabel } from '../protocol.js';
import { matchRow, emptyState, spinner } from './common.js';
import { lobbyEvents } from '../alerts.js';
import { webglOK } from '../settings.js';
import { isoState } from '../iso/state.js';

const winRate = (p) => (p.wins + p.losses ? Math.round(p.wins / (p.wins + p.losses) * 100) + '%' : '-');
const playsText = (p) => { const tc = p.top_costume; return tc ? `${charName(tc.char)} · ${costumeLabel(tc.costume)}` : '-'; };
const rankText = (p) => (p.rank ? '#' + p.rank : 'Unranked');

/** One list row; update() writes only what changed (a live refresh never rebuilds the list). */
function playerRow(p) {
  const rank = h('span', { class: 'pr-rank' }), name = h('b', { class: 'pr-name' }), plays = h('span', { class: 'pr-plays' }), rec = h('span', { class: 'pr-rec' }), rate = h('span', { class: 'pr-rate' }), seen = h('span', { class: 'pr-seen' });
  const el = h('a', { class: 'plate link-plate prow', href: `#/player/${encodeURIComponent(p.id)}`, 'data-id': p.id }, h('div', { class: 'plate-in' }, rank, h('div', { class: 'pr-who' }, name, plays), rec, rate, seen));
  const set = (n, t) => { if (n.textContent !== t) n.textContent = t; };
  const update = (q) => {
    set(rank, rankText(q)); el.dataset.rank = q.rank || ''; el.classList.toggle('unranked', !q.rank); set(name, q.name); set(plays, 'Plays ' + playsText(q));
    set(rec, `${fmtNum(q.matches)} matches · ${q.wins}W ${q.losses}L${q.draws ? ' ' + q.draws + 'D' : ''}`); set(rate, q.rank ? 'Rating ' + q.rating.score.toFixed(1) : `${q.rated}/${5} rated`); set(seen, fmtAgo(q.last));
    el.setAttribute('href', `#/player/${encodeURIComponent(q.id)}`);
  };
  update(p); return { el, update };
}

export function playersPage(root) {
  document.title = 'Players - Dissidia 012 Spectator';
  const body = h('div', { class: 'rows prows' }, spinner());
  const inp = h('input', { type: 'search', placeholder: 'Find a player', 'aria-label': 'Find a player' });
  const sortSel = h('select', { 'aria-label': 'Order' }, [['rank', 'Rank'], ['matches', 'Most matches'], ['recent', 'Last seen'], ['name', 'Name']].map(([v, l]) => h('option', { value: v }, l)));
  const info = h('p', { class: 'pr-info' });
  const podium = h('section', { class: 'podium', id: 'podium', 'aria-label': 'Top three players', hidden: true });
  root.append(h('div', { class: 'page-head' }, h('div', null, h('div', { class: 'eyebrow' }, 'Roll of fighters'), h('h1', null, 'Players'), info)), podium,
    h('div', { class: 'filters' }, h('label', { class: 'field' }, h('span', null, 'Name'), inp), h('label', { class: 'field' }, h('span', null, 'Order'), sortSel)), body);
  let alive = true, t, timer = 0, pod = null, podLoading = false, podKey = ''; const rows = new Map();

  // ---- podium: DOM plates (always), 3D stage on top when WebGL works and the lazy chunk loaded
  const stage = h('div', { class: 'podium-stage', 'aria-hidden': 'true' });
  const plates = [1, 0, 2].map((i) => h('div', { class: 'pod-plate', 'data-place': i + 1 }));
  podium.append(stage, h('div', { class: 'pod-plates' }, plates));
  const fillPlate = (el, i, p) => {
    const medal = ['gold', 'silver', 'bronze'][i];
    el.className = 'pod-plate ' + medal + (p ? '' : ' empty');
    el.replaceChildren(h('span', { class: 'pod-medal', 'aria-hidden': 'true' }, String(i + 1)),
      p ? h('a', { href: `#/player/${encodeURIComponent(p.id)}`, class: 'pod-name' }, p.name) : h('span', { class: 'pod-name' }, 'Awaiting a challenger'),
      p ? h('span', { class: 'pod-rate' }, `Rating ${p.rating.score.toFixed(1)}`) : null,
      p ? h('span', { class: 'pod-plays' }, `${playsText(p)}`) : null,
      p ? h('span', { class: 'pod-rec' }, `${p.wins}W ${p.losses}L · ${fmtNum(p.matches)} matches`) : null);
  };
  async function drawPodium(top) {
    const three = top.slice(0, 3);
    podium.hidden = !three.length; if (!three.length) return;
    [1, 0, 2].forEach((i, k) => fillPlate(plates[k], i, three[i]));
    podium.dataset.count = three.length;
    if (!pod && !podLoading && webglOK() && three.length) {
      podLoading = true;
      try { const m = await import('./podium.js'); if (!alive) return; pod = m.createPodium(stage, { onReady: (i, iso) => { podium.dataset.mode = '3d'; podium.dataset.models = iso ? 'iso' : 'standin'; } }); podium.dataset.mode = '3d'; podium.dataset.still = pod.still ? '1' : '0'; }
      catch (e) { console.warn('3D podium unavailable', e); podium.dataset.mode = 'static'; } finally { podLoading = false; }
    } else if (!pod && !webglOK()) podium.dataset.mode = 'static';
    if (pod) pod.set(three);
  }
  const offIso = isoState.on(() => { if (pod && podKey) pod.refresh(JSON.parse(podKey)); });

  const load = async (silent) => {
    try {
      const sort = sortSel.value, q = inp.value;
      const r = await listPlayers({ q, sort }); if (!alive) return;
      const top = (sort === 'rank' && !q ? r.players : (await listPlayers({ sort: 'rank', limit: 3 })).players).filter((p) => p.ranked).slice(0, 3);
      if (!alive) return;
      info.textContent = `${r.ranked} ranked · rated after ${r.min_rated} matches against other players · ordered by rating (mu - 3 sigma)`;
      podKey = JSON.stringify(top); drawPodium(top);
      if (!r.players.length) { rows.clear(); body.replaceChildren(emptyState('No players found', '')); return; }
      if (body.firstChild && !body.firstChild.classList.contains('prow')) body.replaceChildren();
      const keep = new Set(r.players.map((p) => p.id));
      for (const [id, o] of rows) if (!keep.has(id)) { o.el.remove(); rows.delete(id); }
      r.players.forEach((p, i) => { let o = rows.get(p.id); if (!o) { o = playerRow(p); rows.set(p.id, o); } else o.update(p); if (body.children[i] !== o.el) body.insertBefore(o.el, body.children[i] || null); });
    } catch (e) { if (!silent) body.replaceChildren(emptyState('Cannot load players', e.message)); }
  };
  inp.addEventListener('input', () => { clearTimeout(t); t = setTimeout(() => load(), 250); });
  sortSel.addEventListener('change', () => load());
  // live: the server pushes {type:'players'} when a match was stored / identities changed; refetch (debounced) and diff
  const stop = lobbyEvents.on((ev) => { if (ev.type === 'players' || ev.type === 'reconnected' || (ev.type === 'history' && ev.reload)) { clearTimeout(timer); timer = setTimeout(() => load(true), 400); } });
  load();
  return () => { alive = false; stop(); offIso(); clearTimeout(t); clearTimeout(timer); if (pod) pod.dispose(); };
}

export function playerPage(root, name) {
  document.title = `${name} - Dissidia 012 Spectator`;
  const body = h('div', null, spinner());
  root.append(h('a', { class: 'btn small', href: '#/players' }, 'All players'), body);
  let alive = true;
  getPlayer(name).then((p) => {
    if (!alive) return;
    const chars = Object.entries(p.chars).sort((a, b) => b[1] - a[1]);
    document.title = `${p.name} - Dissidia 012 Spectator`;
    body.replaceChildren(
      h('div', { class: 'page-head', style: { marginTop: '14px' } }, h('div', null, h('div', { class: 'eyebrow' }, p.rank ? `Rank #${p.rank}` : 'Unranked'), h('h1', null, p.name))),
      h('div', { class: 'stat-grid' }, ...[['Rating', p.rank ? p.rating.score.toFixed(1) : '-'], ['Matches', p.matches], ['Wins', p.wins], ['Losses', p.losses ?? p.matches - p.wins], ['Win rate', winRate(p)]].map(([l, v]) => h('div', { class: 'plate' }, h('div', { class: 'plate-in stat' }, h('b', null, v), h('span', null, l))))),
      h('h2', { style: { margin: '18px 0 8px' } }, 'Most played'),
      h('div', { class: 'plate' }, h('div', { class: 'plate-in' }, h('table', { class: 'data' }, h('thead', null, h('tr', null, h('th', null, 'Character'), h('th', { style: { textAlign: 'right' } }, 'Matches'))),
        h('tbody', null, chars.slice(0, 6).map(([c, n]) => h('tr', null, h('td', null, charName(+c)), h('td', { class: 'num' }, fmtNum(n)))))))),
      h('h2', { style: { margin: '22px 0 10px' } }, 'Recent battles'), h('div', { class: 'rows' }, (p.recent || []).map(matchRow)));
  }).catch((e) => body.replaceChildren(emptyState('Player not found', e.message)));
  return () => { alive = false; };
}
