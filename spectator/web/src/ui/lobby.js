import { h } from './dom.js';
import { listLive } from '../protocol.js';
import { feed } from '../alerts.js';
import { matchCard, emptyState, spinner } from './common.js';

export function lobbyPage(root) {
  document.title = 'Live matches - Dissidia 012 Spectator';
  const count = h('span', { class: 'eyebrow', 'aria-live': 'polite' }, 'Connecting');
  const grid = h('div', { class: 'grid', 'aria-label': 'Live matches' }, spinner('Looking for matches'));
  root.append(h('div', { class: 'page-head' }, h('div', null, h('div', { class: 'eyebrow' }, 'Now playing'), h('h1', null, 'Live Battles'), h('p', null, 'Pick a match to watch it as it happens.')), count), h('div', { class: 'rule' }), grid);
  const cards = new Map(); let got = false;
  const apply = (list) => {
    got = true;
    count.textContent = list.length ? `${list.length} live ${list.length === 1 ? 'match' : 'matches'}` : 'No live matches';
    const sorted = [...list].sort((a, b) => b.viewers - a.viewers);
    if (!sorted.length) { grid.replaceChildren(emptyState('The arena is quiet', 'No one is fighting right now. Browse the history or open a replay file.')); cards.clear(); return; }
    if (grid.firstChild && !grid.firstChild.classList.contains('mcard')) grid.replaceChildren();
    const keep = new Set();
    sorted.forEach((m, i) => {
      keep.add(m.id); let c = cards.get(m.id);
      if (!c || c.n !== m.fighters.length) { if (c) c.el.remove(); c = matchCard(m); cards.set(m.id, c); }   // (a reserve joined: a new row)
      else c.update(m);
      if (grid.children[i] !== c.el) grid.insertBefore(c.el, grid.children[i] || null);
    });
    for (const [id, c] of cards) if (!keep.has(id)) { c.el.remove(); cards.delete(id); }
  };
  const poll = () => listLive().then(apply).catch((e) => { if (!got) { count.textContent = 'Offline'; grid.replaceChildren(emptyState('Cannot reach the server', e.message)); } });
  poll();
  const stop = feed.on(apply);
  const iv = setInterval(() => { if (!got) poll(); }, 4000);
  return () => { stop(); clearInterval(iv); };
}
