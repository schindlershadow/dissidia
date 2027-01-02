import { h } from './dom.js';
import { listHistory, listPlayers, listFilters, CHARS, STAGES, MODES, charName, isChar } from '../protocol.js';
import { matchRow, faceIcon, emptyState, spinner, openReplayBtn } from './common.js';
import { lobbyEvents } from '../alerts.js';
import { backdrop } from '../art.js';

/** what a battle can be filtered by: the server's HISTORY_EVENTS (tools/spectate_server/schema.py) */
const EVENTS = [['exb_start', 'EX Burst'], ['ex_mode_start', 'EX Mode'], ['assist_call', 'Assist'], ['summon', 'Summon'], ['chase', 'Chase'], ['tag_in', 'Tag in'], ['brv_break', 'BRV Break']];

export function historyPage(root, params) {
  document.title = 'Battles - Dissidia 012 Spectator';
  const state = { mode: params.get('mode') || '', char: params.get('char') || '', stage: params.get('stage') || '', player: params.get('player') || '', event: params.get('event') || '', sort: params.get('sort') || '', offset: +(params.get('offset') || 0) };
  const LIM = 12;
  const opt = (v, l) => h('option', { value: v }, l);
  const sel = (key, label, opts) => { const s = h('select', { 'aria-label': label }, opts); s.value = state[key]; s.addEventListener('change', () => { state[key] = s.value; state.offset = 0; load(true); }); return h('label', { class: 'field' }, h('span', null, label), s); };
  const filters = h('div', { class: 'filters', role: 'search', id: 'filters' }), filtBtn = h('button', { class: 'btn filt-btn', type: 'button', 'aria-expanded': 'false', 'aria-controls': 'filters', onclick: () => filtBtn.setAttribute('aria-expanded', String(filters.classList.toggle('open'))) });   // (phones: the filters are folded behind it)
  const countFilters = () => { const n = Object.keys(q0()).length; filtBtn.textContent = n ? `Filters (${n})` : 'Filters'; filtBtn.classList.toggle('on', n > 0); };
  const player = h('input', { type: 'search', placeholder: 'Any player', 'aria-label': 'Player', value: state.player });
  let t; player.addEventListener('input', () => { clearTimeout(t); t = setTimeout(() => { state.player = player.value; state.offset = 0; load(true); }, 250); });
  const list = h('div', { class: 'rows' }, spinner('Loading the battles', 'rows', 12)), picks = h('nav', { class: 'picks', 'aria-label': 'Most picked fighters' }), pill = h('button', { class: 'newpill', type: 'button', hidden: true, id: 'newpill' }), pager = h('div', { class: 'pager' });
  root.append(h('div', { class: 'page-head' }, h('div', null, h('h1', null, 'Battles'), h('p', null, 'Every finished battle, with a full replay.')), h('div', { class: 'ph-acts' }, openReplayBtn(), h('a', { class: 'btn small', id: 'up-link', href: '#/me?upload=1' }, h('span', null, 'Upload a replay')))), picks, filtBtn, filters, pill, list, pager);
  // a menu only offers what some stored battle has (and what the address asks for); a menu without a choice is not shown
  const choice = {};
  const fillFilters = (f) => {
    const fill = (key, any, all, have) => { const s = choice[key].querySelector('select'), l = all.filter(([k]) => have.includes(k) || k === state[key]); s.replaceChildren(opt('', any), ...l.map(([k, n]) => opt(k, n))); s.value = state[key]; choice[key].hidden = !l.length; };
    fill('mode', 'All modes', Object.entries(MODES).map(([k, v]) => [k, v.name]), f.modes);
    fill('char', 'Any character', [...new Set([...f.chars.map(String), state.char])].filter(Boolean).map((c) => [c, charName(+c)]).sort((a, b) => a[1].localeCompare(b[1])), f.chars.map(String));
    fill('stage', 'Any stage', Object.entries(STAGES), f.stages.map(String));
    fill('event', 'Any event', EVENTS, f.events);
  };
  const loadFilters = () => listFilters().then((f) => { if (alive) { fillFilters(f); setBg(); } }).catch(() => {});   // on an error the menus stay as they are
  filters.append(
      ...['mode', 'char', 'stage', 'event'].map((k) => (choice[k] = sel(k, { mode: 'Mode', char: 'Character', stage: 'Stage', event: 'Event' }[k], []))),
      sel('sort', 'Order', [opt('', 'Newest first'), opt('long', 'Longest first')]),
      h('label', { class: 'field' }, h('span', null, 'Player'), player));
  fillFilters({ modes: Object.keys(MODES), chars: Object.keys(CHARS), stages: Object.keys(STAGES), events: EVENTS.map(([k]) => k) });
  const bg = backdrop(root), setBg = () => bg.set(state.char ? [+state.char] : []);   // the filtered fighter, else random ones (again once the filters' answer has named an added one)
  // the most picked fighters, one press away from their battles
  const markPick = () => picks.querySelectorAll('a').forEach((a) => { if (a.dataset.char === state.char) a.setAttribute('aria-current', 'true'); else a.removeAttribute('aria-current'); });
  listPlayers({ sort: 'rank', limit: 100 }).then((r) => {
    if (!alive) return; const n = new Map(); for (const p of r.players) for (const [c, k] of Object.entries(p.chars || {})) if (+c) n.set(+c, (n.get(+c) || 0) + k);
    const top = [...n].sort((a, b) => b[1] - a[1] || a[0] - b[0]).slice(0, 8); if (!top.length) { picks.hidden = true; return; }
    picks.replaceChildren(h('span', null, 'Most picked'), ...top.map(([c]) => h('a', { class: 'pick', href: `#/history?char=${c}`, 'data-char': String(c) }, faceIcon(c, 1), charName(c)))); markPick();
  }).catch(() => { picks.hidden = true; });
  // newest first: the first battle of a day carries the day
  const markDays = () => { let prev = ''; for (const el of list.children) { const t = el.querySelector && el.querySelector('time'); if (!t) continue; const d = new Date(t.dateTime).toLocaleDateString(undefined, { weekday: 'long', month: 'long', day: 'numeric' }); if (state.sort !== 'long' && d !== prev) el.dataset.day = d; else delete el.dataset.day; prev = d; } list.classList.toggle('by-day', state.sort !== 'long'); };
  let alive = true, total = 0; const rowEls = new Map();      // match id -> row element: updates reuse rows (diff), never rebuild the whole list
  const q0 = () => { const q = {}; for (const [k, v] of Object.entries(state)) if (v && k !== 'offset') q[k] = v; return q; };
  const clear = () => { for (const k of Object.keys(state)) state[k] = k === 'offset' ? 0 : ''; player.value = ''; filters.querySelectorAll('select').forEach((s) => { s.value = ''; }); load(true); };
  const drawPager = () => {
    const pages = Math.ceil(total / LIM), cur = Math.floor(state.offset / LIM);
    if (pages <= 1) return pager.replaceChildren(total ? `${total} ${total === 1 ? 'battle' : 'battles'}` : '');   // (one page: nothing to turn)
    const go = (d) => { state.offset = Math.max(0, state.offset + d * LIM); load(true); };
    pager.replaceChildren(h('button', { class: 'btn small', disabled: cur === 0, onclick: () => go(-1) }, 'Prev'), `${total} battles, page ${cur + 1} of ${Math.max(1, pages)}`, h('button', { class: 'btn small', disabled: cur + 1 >= pages, onclick: () => go(1) }, 'Next'));
  };
  const rowFor = (m) => { let el = rowEls.get(m.id); if (!el) { el = matchRow(m); rowEls.set(m.id, el); } return el; };
  const drawRows = (matches, filtered) => {
    if (!matches.length) { rowEls.clear(); const none = filtered ? emptyState('No battles match', 'No stored battle fits all of these filters.') : null; if (none) none.firstChild.append(h('p', null, h('button', { class: 'btn', type: 'button', id: 'clear-filters', onclick: clear }, 'Clear filters')));
      list.replaceChildren(none || h('div', { id: 'history-empty' }, emptyState('No finished battles yet', 'Matches show up here after they end.'))); return; }
    if (list.firstChild && !list.firstChild.classList.contains('hrow')) list.replaceChildren();
    const keep = new Set(matches.map((m) => m.id));
    for (const [id, el] of rowEls) if (!keep.has(id)) { el.remove(); rowEls.delete(id); }
    matches.forEach((m, i) => { const el = rowFor(m); if (list.children[i] !== el) list.insertBefore(el, list.children[i] || null); }); markDays();
  };
  async function load(push, silent) {
    if (push) { held.length = 0; pill.hidden = true; }
    setBg();
    const q = q0(); countFilters(); markPick();
    if (push) history.replaceState(null, '', '#/history' + (Object.keys(q).length ? '?' + new URLSearchParams(q) : ''));
    q.offset = state.offset; q.limit = LIM;
    try {
      const r = await listHistory(q); if (!alive) return;
      const filtered = Object.keys(q).some((k) => k !== 'offset' && k !== 'limit');
      total = r.total; drawRows(r.matches, filtered); drawPager();
    } catch (e) { if (alive && !silent) { rowEls.clear(); list.replaceChildren(h('div', { id: 'history-error' }, emptyState('Cannot load history', e.message || 'The request failed.'), h('p', null, h('button', { class: 'btn primary', type: 'button', id: 'retry', onclick: () => { list.replaceChildren(spinner()); load(false); } }, 'Retry')))); pager.replaceChildren(); } }
  }
  // live: a finished match pushed over /ws/lobby is added at the top without a reload (when it passes the filters), the rest of the list is untouched
  const passes = (m) => (!state.mode || m.mode === state.mode) && (!state.char || m.fighters.some((f) => isChar(f, +state.char))) && (!state.stage || m.stage === +state.stage)
    && (!state.player || m.fighters.some((f) => (f.player || '').toLowerCase().includes(state.player.toLowerCase()))) && (!state.event || m.eventKinds.includes(state.event));
  const stopEv = lobbyEvents.on((ev) => {
    if (!alive) return;
    if (ev.type === 'reconnected' || (ev.type === 'history' && (ev.reload || !ev.match))) { load(false, true); return; }
    if (ev.type !== 'history') return;
    const m = ev.match; loadFilters();
    if (rowEls.has(m.id)) { const old = rowEls.get(m.id), el = matchRow(m); old.replaceWith(el); rowEls.set(m.id, el); markDays(); return; }
    if (!passes(m)) return;
    total++;
    if (state.offset === 0 && state.sort !== 'long') {
      // batching: a live insert never moves rows under a scrolling finger. At the top of the page it goes in at once; scrolled down it is held behind a "N new matches" pill
      if (scrollY > 60) { held.push(m); showPill(); } else insertNow(m);
    }
    drawPager();
  });
  const held = [];
  const showPill = () => { pill.hidden = false; pill.textContent = held.length === 1 ? '1 new battle' : `${held.length} new battles`; };
  const insertNow = (m) => {
    if (!list.firstChild || !list.firstChild.classList.contains('hrow')) { list.replaceChildren(); rowEls.clear(); }
    if (rowEls.has(m.id)) return;
    const el = rowFor(m); el.classList.add('fresh'); list.insertBefore(el, list.firstChild);
    while (list.children.length > LIM) { const last = list.lastChild; for (const [id, e2] of rowEls) if (e2 === last) rowEls.delete(id); last.remove(); }
    markDays();
  };
  pill.addEventListener('click', () => { const ms = held.splice(0); pill.hidden = true; ms.forEach(insertNow); scrollTo({ top: 0, behavior: 'auto' }); });
  load(false); loadFilters();
  return () => { alive = false; stopEv(); };
}
