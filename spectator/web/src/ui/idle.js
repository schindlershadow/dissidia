// Under "The arena is quiet" on the live page: the latest battles, the best players, the most picked fighters, and how to get one's own battles here. Loaded only while nothing is live.
import { h, fmtNum } from './dom.js';
import { listHistory, listPlayers, charName } from '../protocol.js';
import { matchRow, faceIcon, emptyState, spinner } from './common.js';
import { named, tagNames } from './players.js';
import { lobbyEvents } from '../alerts.js';

const section = (title, more, body) => h('section', { class: 'idle-sec' }, h('div', { class: 'idle-head' }, h('h2', null, title), more ? h('a', { class: 'btn small', href: more[0] }, more[1]) : null), body);

export function idlePanel() {
  const battles = h('div', null), people = h('div', { class: 'idle-cols' });
  const el = h('div', { class: 'idle', hidden: true }, h('div', { class: 'idle-body' }, battles, people,
    section('Get your battles here', ['#/me', 'My matches'], h('div', { class: 'plate' }, h('div', { class: 'plate-in idle-how' },
      h('p', null, 'In the game open Settings, Network, Spectator and keep "Share My Online Matches" on. Your online battles then show up here while you play, with a replay afterwards.'),
      h('p', null, h('a', { href: 'https://github.com/schindlershadow/dissidia/releases', rel: 'noopener' }, 'Download the game build')))))));
  let alive = true, on = false, t = 0;
  /** one part of the panel, loaded on its own: a refresh that fails keeps what is shown */
  const part = (box, what, get, draw) => {
    const p = { stale: true, async load() {
      p.stale = false; if (!box.dataset.ok) box.replaceChildren(spinner(`Loading ${what}`));
      try { const r = await get(); if (!alive) return; box.replaceChildren(...draw(r).filter(Boolean)); box.dataset.ok = '1'; }
      catch (e) {
        p.stale = true; if (!alive || box.dataset.ok) return;
        const err = emptyState(`Could not load ${what}`, e.status ? e.message : 'Check your connection, then try again.'); err.classList.add('idle-err');
        err.firstChild.append(h('p', null, h('button', { class: 'btn small primary', type: 'button', onclick: p.load }, 'Retry'))); box.replaceChildren(err);
      }
    } }; return p;
  };
  const parts = [
    part(battles, 'recent battles', () => listHistory({ limit: 4 }), (hist) => [
      hist.matches.length ? section('Latest battles', ['#/history', `All ${fmtNum(hist.total)} battles`], h('div', { class: 'rows' }, hist.matches.map((m) => matchRow(m)))) : null]),
    part(people, 'the players', () => listPlayers({ sort: 'rank', limit: 100 }), (pl) => {
      const picks = new Map(); for (const p of tagNames(pl.players)) for (const [c, n] of Object.entries(p.chars || {})) if (+c) picks.set(+c, (picks.get(+c) || 0) + n);
      const top = [...picks].sort((a, b) => b[1] - a[1] || a[0] - b[0]).slice(0, 8), best = pl.players.filter((p) => p.ranked).slice(0, 3);   // the same three as the Players page podium (ranked only)
      return [
        best.length ? section('Top players', ['#/players', 'All players'], h('div', { class: 'rows' }, best.map((p, i) => h('a', { class: 'plate link-plate idle-player', href: `#/player/${encodeURIComponent(p.id)}` },
          h('div', { class: 'plate-in' }, h('b', { class: 'idle-rank' }, String(p.rank || i + 1)), h('span', { class: 'idle-name' }, ...named(p)), p.top_costume ? faceIcon(p.top_costume.char, p.top_costume.costume) : null,
            h('small', null, `${p.wins}W ${p.losses}L`)))))) : null,
        top.length ? section('Most picked fighters', null, h('div', { class: 'idle-picks' }, top.map(([c, n]) => h('a', { class: 'plate link-plate idle-pick', href: `#/history?char=${c}` },
          h('div', { class: 'plate-in' }, faceIcon(c, 1), h('b', null, charName(c)), h('small', null, `${fmtNum(n)} ${n === 1 ? 'battle' : 'battles'}`)))))) : null];
    })];
  const refresh = () => parts.forEach((p) => { if (p.stale) p.load(); });
  const stop = lobbyEvents.on((ev) => { if (ev.type === 'history' || ev.type === 'players' || ev.type === 'reconnected') { parts.forEach((p) => { p.stale = true; }); if (on) { clearTimeout(t); t = setTimeout(refresh, 500); } } });
  return {
    el,
    show(v) { const was = on; on = v; el.hidden = !v; if (v && !was) refresh(); },
    stop() { alive = false; stop(); clearTimeout(t); },
  };
}
