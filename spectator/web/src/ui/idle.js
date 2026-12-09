// Under "The arena is quiet" on the live page: the latest battles, the best players, the most picked fighters, and how to get one's own battles here. Loaded only while nothing is live.
import { h, fmtNum } from './dom.js';
import { listHistory, listPlayers, charName } from '../protocol.js';
import { matchRow, faceIcon } from './common.js';
import { lobbyEvents } from '../alerts.js';
import { playerIcon } from '../art.js';

const section = (title, more, body) => h('section', { class: 'idle-sec' }, h('div', { class: 'idle-head' }, h('h2', null, title), more ? h('a', { class: 'btn small', href: more[0] }, more[1]) : null), body);

export function idlePanel() {
  const el = h('div', { class: 'idle', hidden: true });
  const body = h('div', { class: 'idle-body' }); el.append(body);
  let alive = true, on = false, loaded = false, t = 0;
  async function load() {
    try {
      const [hist, pl] = await Promise.all([listHistory({ limit: 4 }), listPlayers({ sort: 'rank', limit: 100 })]);
      if (!alive) return; loaded = true;
      const picks = new Map(); for (const p of pl.players) for (const [c, n] of Object.entries(p.chars || {})) if (+c) picks.set(+c, (picks.get(+c) || 0) + n);
      const top = [...picks].sort((a, b) => b[1] - a[1] || a[0] - b[0]).slice(0, 8), best = pl.players.filter((p) => p.ranked).slice(0, 3);   // the same three as the Players page podium (ranked only)
      body.replaceChildren(...[
        hist.matches.length ? section('Latest battles', ['#/history', `All ${fmtNum(hist.total)} battles`], h('div', { class: 'rows' }, hist.matches.map(matchRow))) : null,
        h('div', { class: 'idle-cols' },
          best.length ? section('Top players', ['#/players', 'All players'], h('div', { class: 'rows' }, best.map((p, i) => h('a', { class: 'plate link-plate idle-player', href: `#/player/${encodeURIComponent(p.id)}` },
            h('div', { class: 'plate-in' }, h('b', { class: 'idle-rank' }, String(p.rank || i + 1)), h('span', { class: 'idle-name' }, playerIcon(p.icon), p.name), p.top_costume ? faceIcon(p.top_costume.char, p.top_costume.costume) : null,
              h('small', null, `${p.wins}W ${p.losses}L`)))))) : null,
          top.length ? section('Most picked fighters', null, h('div', { class: 'idle-picks' }, top.map(([c, n]) => h('a', { class: 'plate link-plate idle-pick', href: `#/history?char=${c}` },
            h('div', { class: 'plate-in' }, faceIcon(c, 1), h('b', null, charName(c)), h('small', null, `${fmtNum(n)} ${n === 1 ? 'battle' : 'battles'}`)))))) : null),
        section('Get your battles here', ['#/me', 'My matches'], h('div', { class: 'plate' }, h('div', { class: 'plate-in idle-how' },
          h('p', null, 'In the game open Settings, Network, Spectator and keep "Share My Online Matches" on. Your online battles then show up here while you play, with a replay afterwards.'),
          h('p', null, h('a', { href: 'https://github.com/schindlershadow/dissidia/releases', rel: 'noopener' }, 'Download the game build')))))].filter(Boolean));
    } catch (e) { loaded = false; }
  }
  const stop = lobbyEvents.on((ev) => { if (ev.type === 'history' || ev.type === 'players' || ev.type === 'reconnected') { loaded = false; if (on) { clearTimeout(t); t = setTimeout(load, 500); } } });
  return {
    el,
    show(v) { on = v; el.hidden = !v; if (v && !loaded) load(); },
    stop() { alive = false; stop(); clearTimeout(t); },
  };
}
