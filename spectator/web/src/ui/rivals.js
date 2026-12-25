// Two players against each other: the big plate (front page, #/rivals/<id>/<id>), the run of their battles as a line, one row per pair, the who-beats-whom table and the rating chart.
import { h, $, $$, fmtNum } from './dom.js';
import { getRivalry, listRivals, listPlayers, getPlayer, charName, showRating } from '../protocol.js';
import { sidesOf, faceIcon, matchRow, emptyState, spinner } from './common.js';
import { named, rankCls } from './names.js';
import { webglOK, reducedMotion } from '../settings.js';
import { isoState } from '../iso/state.js';
import { discKnown } from '../art.js';
import { releaseIcon } from '../charicon.js';
import { timing } from '../analytics.js';
import { lobbyEvents } from '../alerts.js';

export const playerHref = (p) => `#/player/${encodeURIComponent(p.id)}`;
export const rivalHref = (r) => `#/rivals/${r.players.map((p) => encodeURIComponent(p.id)).join('/')}`;
const date = (t) => new Date(t).toLocaleDateString(undefined, { month: 'short', day: 'numeric' });
const score = (r) => `${r.wins[0]}\u2013${r.wins[1]}`;

/** The battles as a line: it goes up when the first player wins and down when the second does. Every battle is a link to its replay. */
export function runLine(r, { max = innerWidth < 760 ? 8 : 24, current } = {}) {
  const cut = current == null ? 0 : r.battles.findIndex((b) => String(b.id) === String(current)), from = Math.max(0, cut && cut < r.battles.length - max ? cut - 1 : r.battles.length - max);   // (an older battle that is being watched stays in the picture)
  const bs = r.battles.slice(from, from + max), step = (b) => (b.winner === 0 ? 1 : b.winner === 1 ? -1 : 0);
  let d = r.wins[0] - r.wins[1] - r.battles.slice(from).reduce((s, b) => s + step(b), 0);
  const ys = [d, ...bs.map((b) => (d += step(b)))], lo = Math.min(0, ...ys), hi = Math.max(0, ...ys), y = (v) => (hi === lo ? 50 : 88 - (v - lo) / (hi - lo) * 76), x = (i) => 2 + i / bs.length * 96;
  const svg = `<svg viewBox="0 0 100 100" preserveAspectRatio="none" aria-hidden="true"><path class="rl-even" d="M0 ${y(0)}H100"/><path class="rl-path" pathLength="1" d="M${ys.map((v, i) => `${x(i)} ${y(v)}`).join('L')}"/></svg>`;
  const el = h('div', { class: 'runline' }, h('span', { html: svg }), h('ol', { 'aria-label': 'Their battles, oldest first' }, bs.map((b, i) => {
    const text = `${b.winner < 0 ? 'Draw' : `${r.players[b.winner].name} won`}, ${date(b.t)}`, at = { style: { left: x(i + 1) + '%', top: y(ys[i + 1]) + '%' }, class: 'rl-b w' + b.winner + (x(i + 1) < 25 ? ' tl' : x(i + 1) > 75 ? ' tr' : ''), 'data-tip': text };   // (the tip of a battle near an end of the line opens inwards)
    return h('li', at, b.id == null ? h('span', { class: 'sr-only' }, text) : h('a', { href: `#/match/${encodeURIComponent(b.id)}`, 'aria-current': String(b.id) === String(current) ? 'page' : null, 'aria-label': `${text}. Watch the replay` }));
  })));
  el.marks = bs.map((b, i) => [x(i + 1) / 100, b.winner]);   // for playRun: how far along the line each battle sits, and who won it
  return el;
}

/** the score after `n` of the line's battles (marks: [x, winner]), counted back from the true score, so it always ends on it */
export const scoreAt = (wins, marks, n) => [0, 1].map((k) => wins[k] - marks.slice(n).filter((m) => m[1] === k).length);
/** The plate's one authored moment: a single progress value draws the line, lands each diamond as the line reaches it and counts the score in the order the battles were won.
 *  fresh = how many battles at the end are new (a refresh plays only those). The score's own text is never touched (dom.js tick). -> {stop, done} */
let memo = null; addEventListener('hashchange', () => { memo = null; });   // a page that is only rebuilt (the disc's pictures arrived) goes on where the run was; it does not start again
function playRun(el, wins, fresh, key) {
  const line = $('.runline', el), lis = $$('.rl-b', line), nums = $$('.dl-score b', el), marks = line.marks;
  const first = fresh == null ? 0 : Math.max(0, marks.length - fresh), p0 = Math.max(first ? marks[first - 1][0] : 0, memo && memo.key === key ? memo.p : 0), ms = Math.min(1500, 350 + 130 * marks.filter((m) => m[0] > p0).length);
  let raf = 0, t0 = 0, shown = -1; let resolve; const done = new Promise((f) => { resolve = f; }), end = () => requestAnimationFrame(() => setTimeout(resolve));   // done = the last frame of the run has been painted (the figures' set-up, which waits for it, holds the page for ~0.2 s)
  const set = (p) => {
    memo = { key, p }; line.style.setProperty('--p', p); let n = 0; while (n < marks.length && marks[n][0] <= p + 1e-6) n++; if (n === shown && p < 1) return; shown = n;
    lis.forEach((li, i) => li.classList.toggle('on', i < n)); scoreAt(wins, marks, n).forEach((v, k) => { if (p < 1) nums[k].dataset.v = v; else delete nums[k].dataset.v; });
  };
  const step = (t) => { t0 = t0 || t; const k = Math.min(1, (t - t0) / ms); set(p0 + (1 - p0) * k); raf = k < 1 ? requestAnimationFrame(step) : end(); };
  el.classList.add('enter'); set(p0); if (p0 < 1) raf = requestAnimationFrame(step); else end();
  return { stop: () => cancelAnimationFrame(raf), done };
}

const facts = (p) => [p.rank ? `Rank ${p.rank}, rating ${showRating(p.rating.score)}` : 'No rank yet', p.top_costume ? `Plays ${charName(p.top_costume.char)}` : ''].filter(Boolean);
const corner = (p, side, both) => h('div', { class: 'dl-side ' + side },
  h('span', { class: 'dl-face', 'aria-hidden': 'true' }, p.top_costume ? faceIcon(p.top_costume.char, p.top_costume.costume, true) : null),
  h('a', { class: 'dl-name', href: playerHref(p) }, ...named(p, both)), ...facts(p).map((t) => h('span', { class: 'dl-fact' }, t)));

// a disc that is known but still being read: the figures wait for it (at most 4 s), or the stand-ins would show and at once give way to the disc's figures
const discRead = () => new Promise((res) => { const ok = () => !discKnown() || isoState.ready || (isoState.restored && !isoState.busy); if (ok()) return res();
  const un = isoState.on(() => { if (ok()) { un(); res(); } }); setTimeout(res, 4000); });

/** The plate of one pair. `own` = it is the pair's own page, which lists the battles itself; `fresh` = see playRun (0: nothing new, no entrance). -> {el, stop} */
export function duelPlate(r, { own = false, fresh } = {}) {
  const [a, b] = r.players, last = [...r.battles].reverse().find((x) => x.id != null);
  const title = a.rank && b.rank ? `Rank ${a.rank} against rank ${b.rank}` : 'Rivals';
  const stage = h('div', { class: 'dl-stage', 'aria-hidden': 'true' });
  const el = h('section', { class: 'duel', 'aria-label': `${a.name} against ${b.name}` }, stage, corner(a, 'a', r.players), h('div', { class: 'dl-mid' },
    h('h1', null, title),
    h('p', { class: 'dl-score', role: 'img', 'aria-label': `${a.name} ${r.wins[0]}, ${b.name} ${r.wins[1]}` }, h('b', null, r.wins[0]), h('span', null, '\u2013'), h('b', null, r.wins[1])),
    h('div', { class: 'dl-do' }, last ? h('a', { class: 'btn primary', href: `#/match/${encodeURIComponent(last.id)}` }, 'Watch the latest') : null,
      own ? null : h('a', { class: 'btn', href: rivalHref(r) }, r.total === 1 ? 'Their battle' : `All ${fmtNum(r.total)} battles`)),
    runLine(r)), corner(b, 'b', r.players));   // (the buttons come before the diamonds for the Tab key; CSS order puts them under the line)
  // the initials or portraits stay until both figures have really been drawn, then the two cross-fade (CSS data-mode); a figure that fails, or no WebGL, leaves them
  let pod = null, dead = false, disc = isoState.ready; const drawn = new Set(), swap = () => { if (drawn.size === 2) el.dataset.mode = '3d'; else delete el.dataset.mode; };
  const better = () => $$('.dl-face .ci', el).forEach(releaseIcon);   // no figure will come for this plate: its badges may take the better picture
  const off = isoState.on(() => { if (!pod) return; if (isoState.ready !== disc) { disc = isoState.ready; drawn.clear(); swap(); } pod.refresh(r.players); });   // (the disc came or went: the figures are built again)
  const run = !reducedMotion() && fresh !== 0 && r.battles.length ? playRun(el, r.wins, fresh, [a.id, b.id, r.total, own].join()) : null;
  // the figures are set up after the run has played: building them holds the page for a moment, which would stall the count
  if (webglOK() && r.players.every((p) => p.top_costume)) Promise.all([import('./podium.js'), run && run.done, discRead()]).then(([m]) => {
    if (dead) return; disc = isoState.ready;
    pod = m.createPodium(stage, { duel: true, onReady: (i, iso, real) => { timing('fig3d', { models: iso ? 'iso' : 'standin' }); el.dataset.models = iso ? 'iso' : 'standin'; if (real) drawn.add(i); else { drawn.delete(i); better(); } swap(); } });
    pod.set(r.players); if (window.__spectator) window.__spectator.duel = pod;   // test hook
  }).catch((e) => { console.warn('3D figures unavailable', e); better(); }); else better();
  return { el, stop() { dead = true; off(); if (run) run.stop(); if (pod) pod.dispose(); } };
}

const turned = (r) => ({ ...r, players: [...r.players].reverse(), wins: [...r.wins].reverse(), battles: r.battles.map((b) => ({ ...b, winner: b.winner < 0 ? b.winner : 1 - b.winner })) });
/** beside a replay: how the two stand against each other, and the way to their battle before and after this one */
/** What the site knows about a stored battle beyond its replay, asked once per match. -> Promise of
 *  { pair: null | { r (the pair, the battle's first side first), have (their battles that still have a replay), i (this one among them), latest (it is their last battle), wins (their score after it) },
 *    rating: [{ f (fighter), p (player), d (change of the rating)}] }.
 *  Only a battle of two sides has a pair; a rating change is given only for a ranked player whose own list holds this battle in this seat. What the data does not say is left out. */
export function battleContext(match) {
  if (match._ctx) return match._ctx;
  const id = String(match.id), sides = sidesOf(match), two = sides.length === 2;
  const pair = !two ? Promise.resolve(null) : listRivals({ limit: 100 }).then(({ rivals }) => {
    let r = rivals.find((x) => x.battles.some((b) => String(b.id) === id)); if (!r) return null;
    // the same side and colour as in the battle: its first side is gold
    const won = sides.findIndex((s) => s.win), b0 = r.battles.find((b) => String(b.id) === id);
    if (won >= 0 ? b0.winner !== won : sides[0].fs[0].player === r.players[1].name) r = turned(r);
    const at = r.battles.findIndex((b) => String(b.id) === id), have = r.battles.filter((b) => b.id != null);
    return { r, have, i: have.findIndex((b) => String(b.id) === id), latest: at === r.battles.length - 1, wins: scoreAt(r.wins, r.battles.map((b) => [0, b.winner]), at + 1) };
  }).catch(() => null);
  const humans = two ? match.fighters.filter((f, i, all) => f.human && f.player && f.pid >= 0 && all.findIndex((g) => g.pid === f.pid) === i) : [];
  const rating = !humans.length ? Promise.resolve([]) : Promise.all([pair, listPlayers({ sort: 'rank', limit: 500 })]).then(([pr, { players }]) => Promise.all(humans.map(async (f) => {
    // players can share a name, and can have changed it: of those who carry the name (or are in the pair), the one whose own list has this battle in this seat is the one
    const cand = players.filter((p) => p.rank && (p.name === f.player || (pr && pr.r.players.some((q) => q.id === p.id))));
    for (const p of cand) { const m = (await getPlayer(p.id, 500)).recent.find((x) => String(x.id) === id); if (m && m.mySlot === f.pid) return m.ratingDelta != null ? { f, p, d: m.ratingDelta } : null; }
    return null;
  }))).then((l) => l.filter(Boolean)).catch(() => []);
  return (match._ctx = Promise.all([pair, rating]).then(([p, l]) => ({ pair: p, rating: l })));
}
export function rivalStrip(match) {
  const id = match.id;
  const el = h('section', { class: 'strip-vs', 'aria-label': 'Their battles', hidden: true });
  battleContext(match).then(({ pair }) => {
    if (!pair) return; const { r, have, i } = pair;
    const to = (b, text) => (b ? h('a', { class: 'btn small', href: `#/match/${encodeURIComponent(b.id)}` }, text) : h('span', { class: 'btn small', 'aria-disabled': 'true' }, text));
    el.append(h('a', { class: 'sv-head', href: rivalHref(r) }, h('span', { class: 'a' }, r.players[0].name), h('b', null, score(r)), h('span', { class: 'b' }, r.players[1].name)),
      ...(r.total > 1 ? [runLine(r, { max: 10, current: id }), h('div', { class: 'sv-do' }, to(have[i - 1], 'Earlier battle'), to(have[i + 1], 'Later battle'))] : [])); el.hidden = false;
  });   // an extra: the replay plays without it
  return el;
}

/** one pair in a list */
export const rivalRow = (r, among) => h('a', { class: 'rv-row', href: rivalHref(r) }, h('span', { class: 'a' + rankCls(r.players[0]) }, ...named(r.players[0], among)), h('b', null, h('i', { class: r.wins[0] > r.wins[1] ? 'lead' : null }, r.wins[0]), '\u2013', h('i', { class: r.wins[1] > r.wins[0] ? 'lead' : null }, r.wins[1])), h('span', { class: 'b' + rankCls(r.players[1]) }, ...named(r.players[1], among)));   // (name colour = rank; the trailing figure is the quieter one)

/** who beats whom: rows and columns are the same players; a cell is the row player's wins and losses against the column player */
export function beatTable(rivals) {
  const by = new Map(), cell = new Map();
  for (const r of rivals) { for (const p of r.players) by.set(p.id, p); const [a, b] = r.players; cell.set(a.id + '|' + b.id, [r, r.wins[0], r.wins[1]]); cell.set(b.id + '|' + a.id, [r, r.wins[1], r.wins[0]]); }
  const ps = []; for (const r of rivals) { const add = r.players.filter((p) => !ps.includes(by.get(p.id))); if (ps.length + add.length <= 8) ps.push(...add.map((p) => by.get(p.id))); }   // whole pairs only: nobody stands here without a score
  ps.sort((a, b) => a.order - b.order);
  return h('div', { class: 'beat-wrap', tabindex: '0', role: 'region', 'aria-label': 'Who beats whom' }, h('table', { class: 'beat' },
    h('thead', null, h('tr', null, h('td', null), ps.map((p) => h('th', { scope: 'col' }, h('span', null, ...named(p, ps)))))),
    h('tbody', null, ps.map((p) => h('tr', null, h('th', { scope: 'row' }, h('a', { href: playerHref(p) }, ...named(p, ps))), ps.map((q) => {
      if (p === q) return h('td', { class: 'self' }); const c = cell.get(p.id + '|' + q.id); if (!c) return h('td', { class: 'none' }, h('span', { class: 'sr-only' }, 'never met'));
      const [r, w, l] = c; return h('td', { class: w > l ? 'up' : w < l ? 'down' : 'even' }, h('a', { href: rivalHref(r), title: `${p.name} against ${q.name}: ${w} won, ${l} lost` }, `${w}\u2013${l}`));
    }))))));
}

/** The ratings over time. First and second place wear the site's two rival colours, the others two more, then the same two dashed; every line carries its player's name at its end. */
export function ratingChart(players, { label = true } = {}) {
  const ps = players.filter((p) => p.history && p.history.length > 1).slice(0, 6); if (!ps.length) return null;
  const times = [...new Set(ps.flatMap((p) => p.history.map((x) => x[0])))].sort((a, b) => a - b), ix = new Map(times.map((t, i) => [t, i]));   // the battles are evenly spaced: they come in bursts, days apart
  const all = ps.flatMap((p) => p.history.map((x) => x[1] + 25)), lo = Math.floor(Math.min(...all) / 5) * 5, hi = Math.max(lo + 5, Math.ceil(Math.max(...all) / 5) * 5);
  const X = (t) => ix.get(t) / Math.max(1, times.length - 1) * 100, Y = (v) => (1 - (v + 25 - lo) / (hi - lo)) * 100, at = (p, t) => { let v = null; for (const x of p.history) if (x[0] <= t) v = x[1]; return v; };
  const step = hi - lo > 25 ? 10 : 5, ticks = []; for (let v = lo; v <= hi; v += step) ticks.push(v);
  const cls = (i) => 'rc-' + i;
  const line = (p) => 'M' + p.history.map(([t, v]) => `${X(t).toFixed(2)} ${Y(v).toFixed(2)}`).join('L') + (label ? `H100` : '');
  const plot = h('div', { class: 'rc-plot', tabindex: '0', role: 'img', 'aria-label': `Ratings after each battle. ${ps.map((p) => `${p.name} ${showRating(p.history[p.history.length - 1][1])}`).join(', ')}` },
    h('span', { html: `<svg viewBox="0 0 100 100" preserveAspectRatio="none" aria-hidden="true">${ps.map((p, i) => `<path class="${cls(i)}" d="${line(p)}"/>`).reverse().join('')}</svg>` }));
  for (const v of ticks) plot.prepend(h('span', { class: 'rc-tick', style: { top: (1 - (v - lo) / (hi - lo)) * 100 + '%' } }, String(v)));
  const cross = h('span', { class: 'rc-cross', hidden: true }), tip = h('div', { class: 'rc-tip', hidden: true }); plot.append(cross, tip);
  // the names at the line ends, pushed apart so that they never lie on each other
  const names = h('div', { class: 'rc-names' }), ends = ps.map((p, i) => ({ p, i, y: Y(p.history[p.history.length - 1][1]) })).sort((a, b) => a.y - b.y);
  const GAP = 11; ends.forEach((e, k) => { if (k) e.y = Math.max(e.y, ends[k - 1].y + GAP); }); for (let k = ends.length - 1, max = 100; k >= 0; k--, max -= GAP) ends[k].y = Math.min(ends[k].y, max);
  if (label) for (const e of ends) names.append(h('a', { class: cls(e.i), href: playerHref(e.p), style: { top: e.y + '%' } }, ...named(e.p, ps)));
  let cur = times.length - 1;
  const show = (i) => {
    cur = Math.max(0, Math.min(times.length - 1, i)); const t = times[cur], x = X(t);
    cross.hidden = tip.hidden = false; cross.style.left = x + '%'; tip.style.left = x + '%'; tip.classList.toggle('left', x > 55);
    tip.replaceChildren(h('b', null, date(t)), ...ps.map((p, k) => [p, k, at(p, t)]).filter((e) => e[2] != null).sort((a, b) => b[2] - a[2]).map(([p, k, v]) => h('span', { class: cls(k) }, p.name, h('em', null, showRating(v)))));
  };
  const hide = () => { cross.hidden = tip.hidden = true; };
  plot.addEventListener('pointermove', (e) => { const b = plot.getBoundingClientRect(); show(Math.round((e.clientX - b.left) / b.width * (times.length - 1))); });
  plot.addEventListener('pointerleave', hide); plot.addEventListener('blur', hide); plot.addEventListener('focus', () => { if (plot.matches(':focus-visible')) show(cur); });
  plot.addEventListener('keydown', (e) => { const d = { ArrowLeft: -1, ArrowRight: 1 }[e.key]; if (d) { e.preventDefault(); show(cur + d); } });
  return h('div', { class: 'ratechart' + (label ? '' : ' solo') }, plot, label ? names : null, h('div', { class: 'rc-x' }, h('span', null, date(times[0])), times.length > 4 && date(times[times.length >> 1]) !== date(times[0]) && date(times[times.length >> 1]) !== date(times[times.length - 1]) ? h('span', { class: 'rc-mid', style: { left: X(times[times.length >> 1]) + '%' } }, date(times[times.length >> 1])) : null, h('span', null, date(times[times.length - 1]))));
}

/** #/rivals/<id>/<id>: the pair's plate and all their battles */
export function rivalryPage(root, a, b) {
  document.title = 'Rivals - Dissidia 012 Spectator';
  const body = h('div', null, spinner('Loading the battles', 'duel'), h('section', { class: 'sec' }, h('h2', null, 'Their battles'), spinner('Loading the battles'))); root.append(body);
  let alive = true, plate = null, seen = '', total = null;
  const load = (silent) => getRivalry(a, b).then((r) => {
    const key = r.total + ':' + r.matches.length; if (!alive || key === seen) return; seen = key; 
    // players rename themselves: on this page both go by the name they have now
    for (const m of r.matches) { const b = r.battles.find((x) => String(x.id) === String(m.id)), hu = m.fighters.filter((f) => f.human); if (b && b.winner >= 0 && hu.length === 2) for (const f of hu) f.player = r.players[f.team === m.result.winner ? b.winner : 1 - b.winner].name; }
    if (plate) plate.stop(); plate = duelPlate(r, { own: true, fresh: total == null ? undefined : Math.max(0, r.total - total) }); total = r.total;
    document.title = `${r.players[0].name} against ${r.players[1].name} - Dissidia 012 Spectator`;
    body.replaceChildren(plate.el, h('section', { class: 'sec' }, h('h2', null, 'Their battles'), r.matches.length ? h('div', { class: 'rows' }, r.matches.map((m) => { const el = matchRow(m), b = r.battles.find((x) => String(x.id) === String(m.id)); if (b && b.winner === 1) el.classList.add('by-b'); return el; })) : emptyState('No replays left', 'The players deleted the replays of these battles. The score still counts them.')));
  }).catch((e) => {
    if (!alive || silent) return;
    body.replaceChildren(e.status === 404 ? emptyState('These two have not met', 'Pick a pair from the ranking.') : emptyState('Could not load the battles', e.status ? e.message : 'Check your connection, then try again.'),
      h('p', { class: 'after-empty' }, e.status === 404 ? h('a', { class: 'btn', href: '#/players' }, 'Players') : h('button', { class: 'btn primary', type: 'button', onclick: () => load() }, 'Retry')));
  });
  load(); const stop = lobbyEvents.on((ev) => { if (ev.type === 'players' || ev.type === 'reconnected') load(true); });
  return () => { alive = false; stop(); if (plate) plate.stop(); };
}
