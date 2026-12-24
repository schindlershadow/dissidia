// Settings panel rows: master / sound effects / voices / music volume (stored in this browser). The "Sound" button in the header stays the on / off switch.
import { h } from '../ui/dom.js';
import { audioPrefs, setAudioPref } from './engine.js';

const toggle = (key, label, title) => {
  const c = h('input', { type: 'checkbox', id: 'opt-' + key, 'aria-label': label }); c.checked = audioPrefs()[key] > 0;
  c.addEventListener('change', () => setAudioPref({ [key]: c.checked ? 1 : 0 }));
  return h('label', { class: 'field', title, style: { flexDirection: 'row', alignItems: 'center', gap: '10px' } }, c, h('span', null, label));
};

export function audioSettingsRows() {
  const row = (key, label, title) => {
    const out = h('output', { style: { minWidth: '3ch', textAlign: 'right' } }, String(Math.round(audioPrefs()[key] * 100)));
    const r = h('input', { type: 'range', min: 0, max: 100, step: 1, value: Math.round(audioPrefs()[key] * 100), 'aria-label': label + ' volume', id: 'vol-' + key, style: { width: '100%' } });
    r.addEventListener('input', () => { out.textContent = r.value; setAudioPref({ [key]: +r.value / 100 }); });
    return h('label', { class: 'field', title }, h('span', null, label), h('span', { style: { display: 'flex', gap: '8px', alignItems: 'center' } }, r, out));
  };
  return [
    row('master', 'Master volume', 'Master volume (the Sound button in the header switches all sound on or off)'),
    row('sfx', 'Sound effects', 'Sound effects: the game\'s own with your disc loaded, otherwise bundled CC0 sounds (synthesised if they cannot load)'),
    row('voice', 'Voice lines', 'Character voice lines (need your disc)'),
    toggle('distance', 'Distance volume', 'Sounds closer to the camera are louder, far ones quieter (music and interface sounds are not affected)'),
    row('music', 'Music', 'Battle music: the game\'s own with your disc loaded, otherwise bundled CC0 battle music'),
  ];
}
