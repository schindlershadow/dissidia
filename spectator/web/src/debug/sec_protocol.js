// Debug: protocol / event inspector for a replay (a file, the replay open in this tab, or a synthetic match made here): header, fighters, entities, the event timeline,
// and each fighter's script runs (script id, length, max motion time: what drives the stand-in animation and the real rigs).
import { h, fmtClock } from '../ui/dom.js';
import { readReplayFile, charName, modeName, stageName, EVENT_KINDS } from '../protocol.js';
import { memory } from '../memory.js';
import { EK } from '../fx/entstyle.js';

const KCOL = { hit: '#ffd04a', brvBreak: '#ff5f6d', ko: '#ff2a2a', exOn: '#c58bff', exOff: '#7a5ab0', exBurst: '#ff9a4a', summon: '#5fe0a0', assist: '#4ae3e3', tagIn: '#7fd8ff', wallRush: '#e8eefc', chase: '#f58bd0', exCore: '#b0ffb0', end: '#fff', hpMove: '#ff7aa0', exBurstEnd: '#a06030' };
export async function syntheticReplay(mode = 'duel', seed = 7, maxFrames = 1500) {
  const [{ simulate, header }, P] = await Promise.all([import('../../mock/sim.js'), import('../protocol.js')]);
  const { info, frames } = simulate({ mode, seed, id: 'debug-' + mode + '-' + seed }, maxFrames), hdr = { ...header(info), duration: info.duration }, model = P.fromWireMatch(hdr);
  return P.parseReplay({ format: P.REPLAY_FORMAT, version: 1, match: hdr, frames: frames.map((f) => P.toWireTick(f, model, info.id)) });
}
export default {
  mount(el) {
    let rep = null; const out = h('div', { id: 'pi-out' }), filt = new Set(EVENT_KINDS.filter((k) => k !== 'end'));
    const fileIn = h('input', { type: 'file', id: 'pi-file', accept: '.json,.gz,application/json', onchange: async () => { if (fileIn.files[0]) { show(await readReplayFile(fileIn.files[0]), fileIn.files[0].name); } } });
    const btn = (l, f, id) => h('button', { class: 'btn small', type: 'button', id, onclick: f }, l);
    function show(r, name) {
      rep = r; const m = r.match, F = r.frames, dur = F.length ? F[F.length - 1].t : 0, ev = F.flatMap((f) => f.ev.map((e) => ({ ...e, t: f.t })));
      // entities: unique ids with life span
      const ents = new Map(); for (const f of F) for (const e of f.ents || []) { const x = ents.get(e.id) || { id: e.id, kind: e.kind, type: e.type, owner: e.owner, t0: f.t, t1: f.t, n: 0 }; x.t1 = f.t; x.n++; ents.set(e.id, x); }
      // script runs per fighter
      const runs = m.fighters.map(() => new Map()), cur = [];
      for (const f of F) f.fighters.forEach((s, i) => { const c = cur[i]; if (c && c.s === s.script) { c.n++; c.mt = Math.max(c.mt, s.mt || 0); return; } if (c) { const r2 = runs[i].get(c.s) || { s: c.s, k: 0, tot: 0, mt: 0 }; r2.k++; r2.tot += c.n; r2.mt = Math.max(r2.mt, c.mt); runs[i].set(c.s, r2); } cur[i] = { s: s.script, n: 1, mt: s.mt || 0 }; });
      const kn = Object.entries(EK).reduce((o, [k, v]) => ((o[v] = k), o), {}), tick = F.length > 1 ? (F[F.length - 1].t - F[0].t) / (F.length - 1) : 1 / 30;
      const tl = h('div', { class: 'dbg-tl', id: 'pi-tl' }, ev.filter((e) => filt.has(e.k)).map((e) => h('i', { title: `${e.t.toFixed(2)} ${e.k}`, style: { left: (e.t / Math.max(0.01, dur) * 100).toFixed(2) + '%', background: KCOL[e.k] || '#888', top: (EVENT_KINDS.indexOf(e.k) % 7) * 9 + 'px', height: '12px' } })));
      out.replaceChildren(
        h('div', { class: 'dbg-kv' }, h('b', null, 'Match'), h('span', null, `${name} · id ${m.id} · ${modeName(m.mode)} · ${stageName(m.stage)} · ${fmtClock(dur)} · ${F.length} frames · ${ev.length} events`)),
        h('div', { class: 'dbg-row' }, btn('Open in the viewer', () => { memory.file = { ...rep, name }; location.hash = '#/file'; }, 'pi-open')),
        h('h2', null, 'Fighters'), h('table', { class: 'dbg-table', id: 'pi-fighters' }, h('tr', null, ['Slot', 'Character', 'Costume', 'Team', 'Player', 'HP', 'BRV'].map((x) => h('th', null, x))),
          m.fighters.map((f) => h('tr', null, h('td', null, f.slot), h('td', null, `${f.charId} ${charName(f.charId)}`), h('td', null, f.costume), h('td', null, f.team), h('td', null, f.human ? f.player : 'CPU'), h('td', null, f.hpMax), h('td', null, f.brvMax)))),
        h('h2', null, 'Event timeline'), h('div', { class: 'dbg-row' }, EVENT_KINDS.map((k) => { const c = h('input', { type: 'checkbox', checked: filt.has(k) ? true : null, onchange: () => { if (c.checked) filt.add(k); else filt.delete(k); show(rep, name); } }); return h('label', { class: 'dbg-chk', style: { color: KCOL[k] } }, c, ' ', `${k} (${ev.filter((e) => e.k === k).length})`); })), tl,
        h('div', { class: 'dbg-scroll' }, h('table', { class: 'dbg-table', id: 'pi-events' }, h('tr', null, ['t', 'kind', 'src', 'dst', 'value'].map((x) => h('th', null, x))),
          ev.filter((e) => filt.has(e.k)).slice(0, 600).map((e) => h('tr', null, h('td', null, e.t.toFixed(2)), h('td', null, e.k + (e.kind ? ' ' + e.kind : '')), h('td', null, e.src ?? ''), h('td', null, e.dst ?? ''), h('td', null, String(e.amount ?? e.name ?? e.summon ?? e.assistChar ?? '')))))),
        h('h2', null, `Entities (${ents.size})`), h('div', { class: 'dbg-scroll' }, h('table', { class: 'dbg-table', id: 'pi-ents' }, h('tr', null, ['id', 'kind', 'type', 'owner', 'from', 'to', 'frames'].map((x) => h('th', null, x))),
          [...ents.values()].slice(0, 400).map((x) => h('tr', null, h('td', null, x.id), h('td', null, kn[x.kind] || x.kind), h('td', null, x.type), h('td', null, x.owner), h('td', null, x.t0.toFixed(2)), h('td', null, x.t1.toFixed(2)), h('td', null, x.n))))),
        h('h2', null, 'Script runs (per fighter)'), h('div', { class: 'dbg-cards', id: 'pi-runs' }, m.fighters.map((f, i) => h('div', { class: 'dbg-card' }, h('b', null, `${f.slot}: ${charName(f.charId)}`),
          h('table', { class: 'dbg-table' }, h('tr', null, ['script', 'runs', 'avg s', 'max mt'].map((x) => h('th', null, x))), [...runs[i].values()].sort((a, b) => a.s - b.s).filter((r2) => r2.s >= 100).slice(0, 40).map((r2) => h('tr', null, h('td', null, r2.s), h('td', null, r2.k), h('td', null, (r2.tot / r2.k * tick).toFixed(2)), h('td', null, r2.mt))))))));
    }
    el.append(h('div', { class: 'dbg-row' }, h('label', null, 'Replay file ', fileIn), btn('Use the replay open in this tab', () => { if (memory.file) show(memory.file, memory.file.name); else alert('No replay open (use "Open replay" in the header).'); }, 'pi-mem'),
      btn('Make a synthetic match here', async () => show(await syntheticReplay('tag2', 11), 'synthetic tag 2v2'), 'pi-synth')),
      h('p', { class: 'dbg-note' }, 'Everything is parsed in this browser; nothing is uploaded.'), out);
    return () => {};
  },
};
