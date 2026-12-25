// #/debug: a hub for the developer tools (not in the main nav; a small footer link). Every section is its own lazy module (sections.js).
import { h } from '../ui/dom.js';
import { SECTIONS } from './sections.js';
import '../style/debug.css';

export async function debugPage(root, id, params) {
  document.title = 'Debug - Dissidia 012 Spectator';
  const cur = SECTIONS.find((s) => s.id === id) || null;
  const tabs = h('nav', { class: 'dbg-tabs', 'aria-label': 'Debug sections' }, h('a', { href: '#/debug', 'aria-current': cur ? null : 'page' }, 'Overview'),
    SECTIONS.map((s) => h('a', { href: '#/debug/' + s.id, 'data-sec': s.id, 'aria-current': cur && cur.id === s.id ? 'page' : null }, s.title)), h('a', { href: '#/stats' }, 'Admin: site stats'));
  const body = h('div', { class: 'dbg-body', id: 'dbg-body' });
  root.append(h('div', { class: 'page-head dbg-head' }, h('div', null, h('h1', null, cur ? cur.title : 'Debug'))), tabs, body);
  if (!cur) {
    body.append(h('div', { class: 'dbg-cards' }, SECTIONS.map((s) => h('a', { class: 'dbg-card', href: '#/debug/' + s.id }, h('b', null, s.title), h('small', null, s.blurb))),
      h('a', { class: 'dbg-card', href: '#/stats' }, h('b', null, 'Admin: site stats'), h('small', null, 'visits, usage counts and load timings; asks for the server\'s admin key'))),
      h('p', { class: 'dbg-note' }, 'Everything here runs locally in this browser: no request is sent to the spectator server except the normal read-only API calls, nothing from a loaded disc leaves the page.'));
    return () => {};
  }
  body.append(h('div', { class: 'empty', role: 'status' }, h('b', null, 'Loading...')));
  const mod = await cur.load(); body.replaceChildren();
  const dispose = await mod.default.mount(body, { params, root });
  return () => { if (typeof dispose === 'function') dispose(); };
}
