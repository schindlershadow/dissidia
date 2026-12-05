// Debug: FX triggers on a local synthetic match (made in this browser by mock/sim.js, never sent anywhere): buttons inject events into the running viewer the same way
// the stream does (session listeners -> overlay fx, the 3D / 2D viewer, the audio).
import { multiTitle, multiTier } from '../fx/multiko.js';
import { h } from '../ui/dom.js';
import { Session } from '../session.js';
import { MatchView } from '../ui/matchview.js';
import { syntheticReplay } from './sec_protocol.js';
import { charName, MODES } from '../protocol.js';

export default {
  async mount(el, { params }) {
    let view = null, session = null; const stageBox = h('div', { id: 'fx-stage' }), side = h('div', { class: 'dbg-side', id: 'fx-side' });
    const modeSel = h('select', { id: 'fx-mode' }, ['duel', 'tag2', 'ffa'].map((m) => h('option', { value: m, selected: m === (params.get('mode') || 'duel') ? true : null }, MODES[m].name)));
    const srcSel = h('select', { id: 'fx-src' }), dstSel = h('select', { id: 'fx-dst' });
    const emit = (e) => { if (!session) return; e.t = session.clock; e.f = Math.round(session.clock * 30); session.eventLog.push(e); for (const f of session.listeners) f(e); };
    const ev = (k, extra = {}) => () => emit({ k, src: +srcSel.value, dst: +dstSel.value, ...extra });
    const multi = (n) => () => { const att = +srcSel.value, nf = srcSel.options.length, vs = []; for (let i = 1; vs.length < Math.min(n, nf - 1); i++) vs.push((att + i) % nf);
      vs.forEach((v, i) => emit({ k: 'ko', src: att, dst: v, left: 1, ...(i === vs.length - 1 ? { multi: { n: vs.length, victims: vs, att, tier: multiTier(vs.length), title: multiTitle(vs.length) } } : { member: true }) })); };
    const b = (l, f, id) => h('button', { class: 'btn small', type: 'button', id, onclick: f }, l);
    async function load() {
      if (view) { view.dispose(); view = null; } stageBox.replaceChildren();
      const rep = await syntheticReplay(modeSel.value, 5, 2400); session = new Session(rep.match); session.load(rep.frames);
      view = new MatchView(stageBox, { match: rep.match, session, mode: 'replay' });
      const opts = rep.match.fighters.map((f, i) => h('option', { value: i }, `${i} ${charName(f.charId)}`)); srcSel.replaceChildren(...opts); dstSel.replaceChildren(...opts.map((o) => o.cloneNode(true))); dstSel.value = 1;
    }
    side.append(h('label', null, 'Match ', modeSel), b('New synthetic match', load, 'fx-new'), h('label', null, 'Source ', srcSel), h('label', null, 'Target ', dstSel),
      h('div', { class: 'dbg-grid' },
        b('BRV hit', ev('hit', { kind: 'brv', amount: 420 }), 'fx-hit'), b('HP hit', ev('hit', { kind: 'hp', amount: 1800 }), 'fx-hphit'),
        b('HP move (fx)', ev('hpMove', { name: 'Test Move' }), 'fx-hpmove'), b('Omnislash (named)', ev('hpMove', { name: 'Omnislash' }), 'fx-omni'),
        b('Break', ev('brvBreak', { amount: 0 }), 'fx-break'), b('EX Mode on', ev('exOn'), 'fx-exon'), b('EX Burst', ev('exBurst'), 'fx-exburst'), b('EX Burst end', ev('exBurstEnd', { done: true }), 'fx-exbend'),
        b('Chase', ev('chase'), 'fx-chase'), b('Wall rush', ev('wallRush'), 'fx-wall'), b('Summon', ev('summon', { summon: 3 }), 'fx-summon'), b('Assist', ev('assist', { assistChar: 13 }), 'fx-assist'),
        b('KO', ev('ko', { left: 1 }), 'fx-ko'), b('Double KO', multi(2), 'fx-ko2'), b('Triple KO', multi(3), 'fx-ko3'), b('Quadra KO', multi(4), 'fx-ko4')),
      h('p', { class: 'dbg-note' }, 'The match is generated in this browser (mock/sim.js) and plays as a replay; pause it with the replay bar to look at one effect.'));
    el.append(h('div', { class: 'dbg-fx' }, side, stageBox));
    await load();
    return () => { if (view) view.dispose(); };
  },
};
