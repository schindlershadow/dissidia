import { h } from './dom.js';
import { listHistory, CHARS, STAGES, MODES, charName } from '../protocol.js';
import { matchRow, emptyState, spinner } from './common.js';

export function historyPage(root, params) {
  document.title = 'History - Dissidia 012 Spectator';
  const state = { mode: params.get('mode') || '', char: params.get('char') || '', stage: params.get('stage') || '', player: params.get('player') || '', result: params.get('result') || '', sort: params.get('sort') || '', offset: +(params.get('offset') || 0) };
  const LIM = 12;
  const opt = (v, l) => h('option', { value: v }, l);
  const sel = (key, label, opts) => { const s = h('select', { 'aria-label': label }, opts); s.value = state[key]; s.addEventListener('change', () => { state[key] = s.value; state.offset = 0; load(true); }); return h('label', { class: 'field' }, h('span', null, label), s); };
  const player = h('input', { type: 'search', placeholder: 'Any player', 'aria-label': 'Player', value: state.player });
  let t; player.addEventListener('input', () => { clearTimeout(t); t = setTimeout(() => { state.player = player.value; state.offset = 0; load(true); }, 250); });
  const list = h('div', { class: 'rows' }, spinner()), pager = h('div', { class: 'pager' });
  root.append(h('div', { class: 'page-head' }, h('div', null, h('div', { class: 'eyebrow' }, 'Chronicle'), h('h1', null, 'Match History'), h('p', null, 'Every finished battle, with a full replay.'))),
    h('div', { class: 'filters', role: 'search' },
      sel('mode', 'Mode', [opt('', 'All modes'), ...Object.entries(MODES).map(([k, v]) => opt(k, v.name))]),
      sel('char', 'Character', [opt('', 'Any character'), ...Object.keys(CHARS).map(Number).sort((a, b) => charName(a).localeCompare(charName(b))).map((i) => opt(i, charName(i)))]),
      sel('stage', 'Stage', [opt('', 'Any stage'), ...Object.entries(STAGES).map(([k, v]) => opt(k, v))]),
      sel('result', 'Finish', [opt('', 'Any finish'), opt('time', 'Time up')]),
      sel('sort', 'Order', [opt('', 'Newest first'), opt('long', 'Longest first')]),
      h('label', { class: 'field' }, h('span', null, 'Player'), player)), list, pager);
  let alive = true;
  async function load(push) {
    const q = {}; for (const [k, v] of Object.entries(state)) if (v && k !== 'offset') q[k] = v;
    if (push) history.replaceState(null, '', '#/history' + (Object.keys(q).length ? '?' + new URLSearchParams(q) : ''));
    q.offset = state.offset; q.limit = LIM;
    try {
      const r = await listHistory(q); if (!alive) return;
      const filtered = Object.keys(q).some((k) => k !== 'offset' && k !== 'limit');
      list.replaceChildren(...(r.matches.length ? r.matches.map(matchRow) : [filtered ? emptyState('No battles match', 'Try removing a filter.') : h('div', { id: 'history-empty' }, emptyState('No finished battles yet', 'Matches show up here after they end.'))]));
      const pages = Math.ceil(r.total / LIM), cur = Math.floor(state.offset / LIM);
      const go = (d) => { state.offset = Math.max(0, state.offset + d * LIM); load(true); };
      pager.replaceChildren(h('button', { class: 'btn small', disabled: cur === 0, onclick: () => go(-1) }, 'Prev'), `${r.total} matches, page ${cur + 1} of ${Math.max(1, pages)}`, h('button', { class: 'btn small', disabled: cur + 1 >= pages, onclick: () => go(1) }, 'Next'));
    } catch (e) { if (alive) { list.replaceChildren(h('div', { id: 'history-error' }, emptyState('Cannot load history', e.message || 'The request failed.'), h('p', null, h('button', { class: 'btn primary', type: 'button', id: 'retry', onclick: () => { list.replaceChildren(spinner()); load(false); } }, 'Retry')))); pager.replaceChildren(); } }
  }
  load(false);
  return () => { alive = false; };
}
