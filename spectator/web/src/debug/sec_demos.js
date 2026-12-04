// Debug: demo modes, the perf overlay, local test flags and settings (all in this browser's storage; nothing is sent anywhere).
import { h } from '../ui/dom.js';
import { settings, set } from '../settings.js';
import { startPerfHud } from '../perfhud.js';

const FLAGS = [['dissidia-isobanner-never', 'Never show the no-disc banner'], ['dissidia-disc', 'Last disc record (JSON)'], ['dissidia-spectator-settings', 'Viewer settings (JSON)']];
export default {
  mount(el) {
    const flags = h('div', { id: 'demo-flags' }), sets = h('pre', { id: 'demo-settings', class: 'dbg-note' });
    const draw = () => {
      flags.replaceChildren(h('table', { class: 'dbg-table' }, h('tr', null, h('th', null, 'Key'), h('th', null, 'Meaning'), h('th', null, 'Value'), h('th', null, '')),
        FLAGS.map(([k, label]) => { let v = null; try { v = localStorage.getItem(k); } catch (e) { /* private */ } return h('tr', null, h('td', null, k), h('td', null, label), h('td', null, v == null ? '-' : v.slice(0, 120)), h('td', null, h('button', { class: 'btn small', type: 'button', onclick: () => { localStorage.removeItem(k); draw(); } }, 'Clear'))); })));
      sets.textContent = JSON.stringify(settings(), null, 1);
    };
    const link = (href, label, sub) => h('a', { class: 'dbg-card', href }, h('b', null, label), h('small', null, sub));
    el.append(h('h2', null, 'Demo modes'), h('div', { class: 'dbg-cards' },
      link('#/players?demo=1', 'Players demo', '25 made-up players, rank change simulation, podium with stand-ins / real models'),
      link('#/debug/fx', 'Synthetic match', 'a local match generated in this browser, with FX trigger buttons'),
      link('#/debug/standins?mode=gallery&anim=idle', 'Stand-in gallery', 'every character at once'),
      link('?perf=1' + location.hash.replace(/^#/, '#'), 'Perf overlay (?perf=1)', 'fps / frame time / draw calls on every page')),
      h('h2', null, 'Perf overlay'), h('div', { class: 'dbg-row' }, h('button', { class: 'btn small', type: 'button', id: 'demo-perf', onclick: () => startPerfHud() }, 'Show the perf overlay now')),
      h('h2', null, 'Viewer settings'), h('div', { class: 'dbg-row' }, ['3d', '2d'].map((r) => h('button', { class: 'btn small', type: 'button', onclick: () => { set({ renderer: r }); draw(); } }, 'Renderer ' + r)), ['full', 'calm', 'off'].map((f) => h('button', { class: 'btn small', type: 'button', onclick: () => { set({ fx: f }); draw(); } }, 'FX ' + f))), sets,
      h('h2', null, 'Local test flags'), flags);
    draw(); return () => {};
  },
};
