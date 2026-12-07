// The viewer's music choice (kept in this browser): 'auto' = what the match played (with a disc) / the match's bundled track, 'off',
// 'disc:<bgm_entry id>' = a track of the viewer's own disc (needs it; behaves like 'auto' without), 'cc:<id>' = one of the bundled CC0 tracks.
import { h } from '../ui/dom.js';
import { isoState, onDisc } from '../iso/state.js';
import { bgmFiles, isoAudioAvailable } from './isoaudio.js';
import { MUSIC, MUSIC_IDS } from './samplemap.js';

const KEY = 'dissidia-music-pick', subs = new Set();
let pick = 'auto';
try { pick = localStorage.getItem(KEY) || 'auto'; } catch { /* private mode */ }
export const musicPick = () => pick;
export const onMusicPick = (f) => { subs.add(f); return () => subs.delete(f); };
export function setMusicPick(v) { pick = v; try { localStorage.setItem(KEY, v); } catch { /* ok */ } subs.forEach((f) => f(v)); }

const ROMAN = ['I', 'II', 'III', 'IV', 'V', 'VI', 'VII', 'VIII', 'IX', 'X', 'XI', 'XII', 'XIII'];
const cap = (s) => (s ? s[0].toUpperCase() + s.slice(1) : s);
/** a readable name for a disc track from its file name (the disc's table carries no titles); null = a jingle, not offered */
export function discTitle(file) {
  const n = file.replace(/\.at3$/i, ''); let m;
  if (/^(Win_|Lose_|Install|R_clear)/i.test(n) || !n) return null;
  if ((m = /^u_(\d\d)(.+)$/i.exec(n)) && ROMAN[m[1] - 1]) return `FF ${ROMAN[m[1] - 1]} original: ${cap(m[2])}`;
  if ((m = /^BS(\d\d)$/i.exec(n)) && ROMAN[m[1] - 1]) return `FF ${ROMAN[m[1] - 1]} boss theme, arranged`;
  if ((m = /^B(0\d|10)_(\d\d)$/i.exec(n)) && ROMAN[m[1] - 1]) return `FF ${ROMAN[m[1] - 1]} battle ${+m[2]}, arranged`;
  return n.replace(/^u_/, '').replace(/_/g, ' ');
}

// list order: the games I to XIII, then the other files
const rank = (t) => { const m = /^FF (\w+) /.exec(t); return m ? ROMAN.indexOf(m[1]) : ROMAN.length; };

/** the picker row under the match viewer: returns { el, note(text), dispose } */
export function musicPicker() {
  const sel = h('select', { id: 'music-pick', 'aria-label': 'Music' }), msg = h('span', { class: 'music-note', id: 'music-note', role: 'status' });
  const el = h('div', { class: 'music-row' }, h('label', { class: 'field' }, h('span', null, 'Music'), sel), msg);
  let gen = 0;
  const opt = (v, l) => h('option', { value: v }, l);
  const fill = async () => {
    const my = ++gen; let disc = [];
    if (isoState.ready && isoAudioAvailable()) {
      try { disc = [...await bgmFiles()].map(([id, f]) => [id, discTitle(f)]).filter(([, t]) => t).sort((a, b) => rank(a[1]) - rank(b[1]) || a[1].localeCompare(b[1], 'en', { numeric: true })); } catch (e) { console.warn('music list', e.message); }
    }
    if (my !== gen) return;
    sel.replaceChildren(...[opt('auto', 'Match music'), opt('off', 'No music'),
      disc.length ? h('optgroup', { label: 'From your disc' }, disc.map(([id, t]) => opt('disc:' + id, t))) : null,
      h('optgroup', { label: 'Bundled' }, MUSIC_IDS.map((id) => opt('cc:' + id, MUSIC[id].title)))].filter(Boolean));
    sel.value = pick; if (sel.selectedIndex < 0) sel.value = 'auto';   // (a disc track is remembered while no disc is loaded)
  };
  sel.addEventListener('change', () => setMusicPick(sel.value));
  const off = onDisc(fill);   // never on progress notices: rebuilding an open list makes Firefox on phones reopen it again and again
  fill();
  return { el, note(t) { if (msg.textContent !== t) msg.textContent = t; }, dispose() { off(); } };
}
