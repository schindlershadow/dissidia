// The front page. Live battles come first whenever there are any; then the top rivalry, the ranking, the other rivalries and the latest battles.
import { h, fmtNum } from './dom.js';
import { listRivals, listLive, listHistory, listPlayers, charName, showRating } from '../protocol.js';
import { feed, lobbyEvents } from '../alerts.js';
import { matchCard, matchRow, faceIcon, emptyState, spinner } from './common.js';
import { named } from './names.js';
import { duelPlate, rivalRow, playerHref } from './rivals.js';

const column = (title, more, body) => h('section', { class: 'fr-col' }, h('h2', null, title), body, more ? h('p', { class: 'fr-more' }, h('a', { href: more[0] }, more[1])) : null);

export function lobbyPage(root) {
  document.title = 'Rivals - Dissidia 012 Spectator';
  const status = h('p', { class: 'fr-live', 'aria-live': 'polite' }, 'Looking for live battles');
  const grid = h('div', { class: 'grid', 'aria-label': 'Live battles' });
  const top = h('div', { class: 'fr-top' }), ranks = h('div', null), others = h('div', null), latest = h('div', null);
  root.append(h('section', { class: 'fr-now' }, status, grid), top, h('div', { class: 'idle fr-cols' }, ranks, others, latest),
    h('section', { class: 'fr-join' }, h('h2', null, 'Get your battles here'),
      h('p', null, 'In the game open Settings, Network, Spectator and keep "Share My Online Matches" on. Your online battles then show up here while you play, with a replay afterwards. ', h('a', { href: 'https://github.com/schindlershadow/dissidia/releases', rel: 'noopener' }, 'Download the game build'))));

  // ---- live battles
  const cards = new Map(); let got = false, alive = true;
  const apply = (list) => {
    got = true; root.classList.toggle('has-live', !!list.length);
    status.textContent = list.length ? `${list.length} live ${list.length === 1 ? 'battle' : 'battles'}` : 'No battle is live right now';
    const sorted = [...list].sort((a, b) => b.viewers - a.viewers), keep = new Set();
    if (grid.firstChild && !grid.firstChild.classList.contains('mcard')) grid.replaceChildren();
    sorted.forEach((m, i) => {
      keep.add(m.id); let c = cards.get(m.id);
      if (!c || c.n !== m.fighters.length) { if (c) c.el.remove(); c = matchCard(m); cards.set(m.id, c); }   // (a reserve joined: a new row)
      else c.update(m);
      if (grid.children[i] !== c.el) grid.insertBefore(c.el, grid.children[i] || null);
    });
    for (const [id, c] of cards) if (!keep.has(id)) { c.el.remove(); cards.delete(id); }
  };
  const poll = () => listLive().then((l) => alive && apply(l)).catch((e) => { if (alive && !got) { status.textContent = 'Offline'; grid.replaceChildren(emptyState('Cannot reach the server', e.message)); } });
  poll();
  const stopFeed = feed.on(apply), iv = setInterval(() => { if (!got) poll(); }, 4000);

  // ---- the rest: every part loads on its own, and a refresh that fails keeps what is shown
  let plate = null, plateKey = '';
  const part = (box, what, get, draw) => {
    const p = { async load() {
      if (!box.dataset.ok) box.replaceChildren(spinner(`Loading ${what}`));
      try { const r = await get(); if (!alive) return; const kids = draw(r); if (kids) box.replaceChildren(...kids); box.dataset.ok = '1'; }
      catch (e) {
        if (!alive || box.dataset.ok) return;
        const err = emptyState(`Could not load ${what}`, e.status ? e.message : 'Check your connection, then try again.'); err.classList.add('idle-err');
        err.firstChild.append(h('p', null, h('button', { class: 'btn small primary', type: 'button', onclick: p.load }, 'Retry'))); box.replaceChildren(err);
      }
    } }; return p;
  };
  const rivals = () => listRivals({ limit: 6 });   // (asked by two parts at once: one request, protocol.js)
  const parts = [
    part(top, 'the top rivalry', rivals, ({ rivals: rs }) => {
      const r = rs[0]; if (!r) return [h('h1', { class: 'sr-only' }, 'Rivals'), emptyState('No rivals yet', 'The first pair shows up here after two players fight online.')];
      const key = JSON.stringify([r.players.map((p) => [p.id, p.name, p.rank, p.rating.score, p.top_costume]), r.total]); if (key === plateKey) return null;   // a refresh does not restart the figures
      plateKey = key; if (plate) plate.stop(); plate = duelPlate(r); return [plate.el];
    }),
    part(ranks, 'the ranking', () => listPlayers({ sort: 'rank', limit: 100 }), (pl) => {
      const best = pl.players.filter((p) => p.ranked).slice(0, 5);
      return [column('Ranking', ['#/players', `All ${fmtNum(pl.total)} players`], best.length ? h('div', { class: 'rk-list' }, best.map((p) => h('a', { class: 'idle-player rk-row', href: playerHref(p) },
        h('b', { class: 'rk-n' }, String(p.rank)), h('span', { class: 'rk-who' }, h('span', { class: 'idle-name' }, ...named(p)), h('small', null, p.top_costume ? [faceIcon(p.top_costume.char, p.top_costume.costume), charName(p.top_costume.char), ', '] : null, `${p.wins} won, ${p.losses} lost`)),
        h('strong', { title: 'Rating' }, showRating(p.rating.score))))) : h('p', { class: 'fr-none' }, `Nobody has a rank yet. It takes ${pl.min_rated} battles against other players.`))];
    }),
    part(others, 'the rivalries', rivals, ({ rivals: rs }) => { const rest = rs.slice(1); return [column('Other rivalries', ['#/players', 'Who beats whom'], rest.length ? h('div', { class: 'rv-list' }, rest.map(rivalRow)) : h('p', { class: 'fr-none' }, 'No other pair has met yet.'))]; }),
    part(latest, 'recent battles', () => listHistory({ limit: 5 }), (hist) => [column('Latest battles', ['#/history', `All ${fmtNum(hist.total)} battles`], hist.matches.length ? h('div', { class: 'rows slim' }, hist.matches.map((m) => matchRow(m))) : h('p', { class: 'fr-none' }, 'No finished battles yet.'))])];
  let t = 0; const refresh = () => parts.forEach((p) => p.load()); refresh();
  const stop = lobbyEvents.on((ev) => { if (ev.type === 'history' || ev.type === 'players' || ev.type === 'reconnected') { clearTimeout(t); t = setTimeout(refresh, 500); } });
  return () => { alive = false; stopFeed(); stop(); clearInterval(iv); clearTimeout(t); if (plate) plate.stop(); };
}
