// What a stage shows at a moment: layouts, breaks, crystals that grow back, World of Darkness' switches, the game's own list.   node tests/s24_stage_state.mjs   (with ISO=<your disc>: also every stage's real files)
import { StageLayout } from '../src/iso/stagelayout.js';
import { StageTime } from '../src/iso/stagetime.js';
import { visibleIndex } from '../src/iso/stagemodel.js';
import { StageTracker } from '../src/fx/stagestate.js';
import { fromWireEvent, toWireEvent } from '../src/protocol.js';
let bad = 0; const ok = (c, m) => { console.log((c ? 'PASS ' : 'FAIL ') + m); if (!c) bad++; };
const names = (L, gone) => [...gone].map((i) => L.points[i].name).sort().join();
const pt = (name, x) => ({ name, pos: [x, 0, 0], rot: [0, 0, 0], scale: [1, 1, 1] }), row = (point, flags = 0, regrow = 0) => ({ point, type: 0, flags, regrow });
// a pillar and its stump (either / or), a crystal that grows back, a rail that needs the pillar
const L = new StageLayout([pt('pillar', 0), pt('stump', 0.001), pt('crystal', 10), pt('rail', 20), pt('extra', 30)],
  { types: [{ obj: 1, breaks: 1 }], rows: [row(0), row(1, 2), row(2, 0, 5), row(3), row(4, 2)], groups: [[0]], pairs: [[[0, 0], [0, 1]]], conds: [{ target: [0, 3], on: [[1, 0]], off: [] }] });
ok(names(L, L.hidden()) === 'extra,stump', 'start: the stump and the extra layout are out, the tied rail is in');
ok(names(L, L.hidden(new Set([0]))) === 'extra,pillar,rail', 'pillar broken: its stump comes, the rail goes');
const frame = (t, ents, ev = [], fighters = []) => ({ t, f: t * 30, ents, ev, fighters }), obj = (x) => ({ kind: 6, type: 1000, x, y: 0, z: 0 });
let log = new StageTracker(); [frame(1, []), frame(2, [obj(10)]), frame(3, [obj(10)]), frame(4, [])].forEach((f) => log.push(f, { stage: 9 }));
let T = new StageTime({ groups: [] }, L); const at = (t) => { T.set(log, t); return names(L, T.gone); };
ok(at(1) === 'extra,stump' && at(2.5) === 'crystal,extra,stump' && at(7.5) === 'crystal,extra,stump' && at(8.5) === 'extra,stump' && at(2.5) === 'crystal,extra,stump', 'a crystal breaks, grows back after 5 s, and seeking back breaks it again');
ok(log.breaks.length === 1, 'one break while the actor stands there');
{ const run = (a, b) => { const l = new StageTracker(); for (let i = 30; i < 1500; i++) { const t = i / 30, x = frame(t, a(t) ? [obj(10)] : [], [], [{ exBurst: b(t) }]); l.push(x, { stage: 9 }); } return l.breaks.map((q) => q.t0.toFixed(0) + '-' + q.t1.toFixed(0)).join(); }, burst = (t) => t > 20 && t < 35;
  ok(run((t) => (t > 10 && t < 11) || (t > 40 && t < 41), burst) === '10-11,40-41', 'broken again after it grew back, with a burst in between: two breaks');
  ok(run((t) => (t > 19 && t <= 20) || (t >= 35 && t < 37), burst) === '19-37', 'a burst in the middle of a break: one break'); }
{ const mk = (rows) => ({ types: [{ obj: 1, breaks: 1 }], rows, groups: [], pairs: [], conds: [] }), C = new StageLayout([pt('base', 0), pt('more', 10)], mk([row(0, 2, 5), row(1, 2, 5)]), [], mk([row(0), row(1, 2)])), one = (x) => { const l = new StageTracker(); [frame(1, []), frame(2, [obj(x)]), frame(3, [])].forEach((f) => l.push(f, { stage: 9 })); return l; }, q = new StageTime({ groups: [] }, C);
  q.set(one(10), 1); const omega = names(C, q.gone); q.set(one(0), 1); ok(omega === '' && names(C, q.gone) === 'more', 'the next match on the stage gets its own answer to Omega or normal'); }
// Crystal World: a fixed set of crystals in a normal fight, which stays broken; one that only an Omega fight has tells that all of them can be there and grow back
{ const C = new StageLayout([pt('base', 0), pt('more', 10)], { types: [{ obj: 1, breaks: 1 }], rows: [row(0, 2, 5), row(1, 2, 5)], groups: [], pairs: [], conds: [] }, [], { types: [{ obj: 1, breaks: 1 }], rows: [row(0), row(1, 2)], groups: [], pairs: [], conds: [] });
  const play = (x, t) => { const l = new StageTracker(); [frame(1, []), frame(2, [obj(x)]), frame(3, []), frame(30, [])].forEach((f) => l.push(f, { stage: 9 })); const q = new StageTime({ groups: [] }, C); q.set(l, t); return names(C, q.gone); };
  ok(names(C, C.hidden()) === 'more' && play(0, 2.5) === 'base,more' && play(0, 29) === 'base,more', 'normal Crystal World: only its own crystals, and a broken one stays broken');
  ok(play(10, 2.5) === 'more' && play(10, 29) === '', 'Omega Crystal World: told by the crystal that broke, it grows back'); }
// a normal fight starts from its own table, an Omega fight from the other; a part's untouched conditions do not change the start
{ const t = [{ obj: 1, breaks: 1 }], c = [{ target: [0, 1], on: [[0, 0]], off: [] }], tab = (rows) => ({ types: t, rows, groups: [], pairs: [], conds: c }), N = new StageLayout([pt('wall', 0), pt('late', 5), pt('sky', 9)], tab([row(0), row(1), row(2, 2)]), [], tab([row(0), row(1, 2), row(2, 2)]), (n) => n === 'sky');
  ok(names(N, N.hidden()) === 'late' && names(N, N.hidden(new Set(), 0, true)) === '', 'the normal and the Omega table give their own start, and a part the game always draws stays'); ok(names(N, N.hidden(new Set([0]))) === 'late,wall' && names(N, N.hidden(new Set([0]), 0, true)) === 'late,wall', 'a break takes what hangs on it along'); }
// the game's own list wins over what was derived
const bits = (a) => { let s = ''; for (let k = 0; k < Math.ceil(a.length / 6); k++) { let v = 0; for (let j = 0; j < 6; j++) if (a[k * 6 + j]) v |= 1 << j; s += String.fromCharCode(48 + v); } return s; };
const wire = { q: 1, t: 60, k: 'stage_state', a: 255, b: 0, v: 5, x: bits([0, 1, 1, 0, 1]) }, ev = fromWireEvent(wire);
ok(ev && ev.k === 'stageState' && ev.n === 5, 'STAGE_STATE is read'); const w2 = toWireEvent(ev); ok(w2.k === 'stage_state' && w2.x === wire.x && w2.v === 5 && w2.a === 255, 'and written back the same');
ok(fromWireEvent({ ...wire, v: 9 }) === null && fromWireEvent({ ...wire, x: undefined }) === null, 'a list of the wrong length is dropped');
log = new StageTracker(); [frame(1, [obj(10)]), frame(2, [], [ev]), frame(3, [], [ev])].forEach((f) => log.push(f, { stage: 9 })); T = new StageTime({ groups: [] }, L);
ok(at(1.5) === 'crystal,extra,stump' && at(2.5) === 'pillar,rail' && log.states.length === 1, 'the game\'s list is used from the moment it is there');
ok(L.hiddenBy({ n: 4, has: () => true }) === null, 'a list for another stage is not used');
// World of Darkness: both lead fighters land on the fixed spots in one frame
const f = (x, y, z) => ({ x, y, z }), run = [frame(1, [], [], [f(20, 0, 20), f(-9, 0, 4)]), frame(2, [], [], [f(0, 4, 0), f(-2, 4, 6)]), frame(3, [], [], [f(0, 0, 0), f(-2, 0, 6)]), frame(30, [], [], [f(9, 0, 9), f(8, 0, 8)]), frame(31, [], [], [f(0, 4, 0), f(-2, 4, 6)])];
log = new StageTracker(); run.forEach((x) => log.push(x, { stage: 3 })); ok(log.warps.length === 2 && log.warpsAt(1.5) === 0 && log.warpsAt(2) === 1 && log.warpsAt(40) === 2, 'two switches seen, none from normal movement');
log = new StageTracker(); run.forEach((x) => log.push(x, { stage: 9 })); ok(log.warps.length === 0, 'other stages have no such switch');
if (process.env.ISO) {
  const { needIso } = await import('./iso_node.mjs'); await needIso(); const { loadStageData } = await import('../src/iso/stageload.js'), { STAGE_MAP } = await import('../src/stages.js');
  for (const id of Object.keys(STAGE_MAP).map(Number)) {
    const { data, layout, objects } = await loadStageData(id), gone = layout && layout.hidden(), n = layout ? layout.points.length : 0;
    const tris = data.groups.reduce((s, g) => s + visibleIndex(g, gone || new Set()).length / 3, 0); let models = 0, err = 0; if (layout) for (const r of layout.fobx.rows) { if (r.type < 0) continue; try { const b = objects.breaking(r.point); if (b) { models++; b.dispose(); } } catch { err++; } }
    ok(n > 0 && n <= 192 && tris > 1000 && err === 0, `stage ${id} ${STAGE_MAP[id]}: ${n} points, ${gone && gone.size} out at the start, ${tris} triangles shown of ${data.tris}, ${models} break models`);
    if (id === 3) { const P = layout.phases; ok(P.length === 3 && P.every((p, k) => [0, 1, 2].every((ph) => layout.hidden(new Set(), ph).has(p) === (ph !== k))), 'World of Darkness: exactly one of its three layouts stands in each phase');
      const shown = [0, 1, 2].map((ph) => { const g = layout.hidden(new Set(), ph); return data.groups.map((q) => visibleIndex(q, g).length).join(); }); ok(new Set(shown).size === 3, 'and the three look different'); }
  }
}
if (process.env.ISO) {   // how Edge of Madness is drawn: the fog of the map, glow added on top, moving surfaces, and distant swords that reach below the far ground
  const { loadStageData } = await import('../src/iso/stageload.js'), { data } = await loadStageData(11), e = data.env;
  ok(e.fog && e.fog.far === 350 && e.fog.near === 20 && e.clear, 'Edge of Madness: fog and clear colour come from the map'); ok(data.groups.some((g) => g.alphaFlag) && data.groups.some((g) => g.scroll && e.scroll.includes(g.scroll)), 'it has added light and scrolling surfaces with a speed of their own');
  ok(data.groups.every((g, i) => !i || g.order >= data.groups[i - 1].order), 'parts are in the order the game draws them');
}
// a stream that never stops inventing parts and lists does not grow the history for ever
{ const T2 = new StageTracker(); for (let i = 0; i < 6000; i++) T2.push(frame(i / 30, [obj(i * 2)], [{ k: 'stageState', n: 1, bits: String(i) }]), { stage: 9 }); ok(T2.breaks.length <= 1000 && T2.states.length <= 5000, `breaks and lists are limited (${T2.breaks.length}, ${T2.states.length})`); }
console.log(bad ? bad + ' FAILED' : 'all fine'); process.exit(bad ? 1 : 0);
