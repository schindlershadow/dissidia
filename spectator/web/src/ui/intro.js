// The match intro: both sides' eye strips and names (the select screen's lettering) over the stage for a few seconds when a match is opened (refs #179).
import { h } from './dom.js';
import { charName, fighterColor } from '../protocol.js';
import { artOn, nameArt, stripArt, playerBits } from '../art.js';
import { sidesOf } from './common.js';

const SHOW_MS = 3600;

export function matchIntro(stage, frame, match) {
  if (!artOn() || match.fighters.length < 2) return;
  const one = (f) => h('div', { class: 'intro-f', style: { '--tc': fighterColor(match, f) } }, stripArt(f.charId), nameArt(f.charId, charName(f.charId)) || h('b', null, charName(f.charId)),
    h('small', null, ...(f.human && f.player ? playerBits(f) : ['CPU'])));
  const sides = sidesOf(match).slice(0, 4), many = sides.length > 2;   // 3 or 4 sides: a 2 x 2 block, a column of them would not fit
  const el = h('div', { class: 'intro' + (many ? ' many' : ''), 'aria-hidden': 'true' }, sides.flatMap((s, i) => [i && !many ? h('b', { class: 'intro-vs' }, 'VS') : null, h('div', { class: 'intro-team' }, s.fs.slice(0, 4).map(one))]));
  const done = () => { clearTimeout(t); el.remove(); frame.removeEventListener('pointerdown', done); frame.removeEventListener('keydown', done); };
  const t = setTimeout(done, SHOW_MS);
  frame.addEventListener('pointerdown', done); frame.addEventListener('keydown', done);   // any touch or key skips it
  stage.append(el);
}
