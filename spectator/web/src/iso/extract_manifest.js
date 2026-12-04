// What the viewer extracts from the disc into the browser's private storage (OPFS) so browsers WITHOUT file handles (Firefox, Safari, phones) never keep the whole 1.7 GB image.
// One list for everybody: each group says which disc files it needs, a size estimate (measured on the US disc, MB) and whether it is extracted up front or lazily on first read.
// Other modules add their groups with registerExtractGroup() (the audio module does it from src/audio/disc_files.js, picked up below when that file exists).
// Bump EXTRACT_VERSION when a group's file list changes meaning: the stored archive is then rebuilt (missing pieces are also fetched lazily while the disc is loaded).
import { CHARS } from '../protocol.js';
import { STAGE_MAP } from './stagemodel.js';

export const EXTRACT_VERSION = 1;
const groups = [];
/** group = { id, label, estMB, lazy?: bool, names: () => string[] }; lazy groups are stored on first read (isofs onRead hook), never up front */
export function registerExtractGroup(g) { const i = groups.findIndex((x) => x.id === g.id); if (i >= 0) groups[i] = g; else groups.push(g); }
export const extractGroups = () => groups.slice();

// character rigs: the model of costume 1 for every character (31 + assists use the same files) and each motion table; costumes 2 / 3 are fetched lazily when a match shows them
registerExtractGroup({ id: 'chars', label: 'Characters', estMB: 100, names: () => Object.values(CHARS).flatMap(([, code]) => [`obj/p_${code}_1p.gmo`, `obj/p_${code}.objx`]) });
registerExtractGroup({ id: 'costumes', label: 'Other costumes', estMB: 160, lazy: true, names: () => Object.values(CHARS).flatMap(([, code]) => [`obj/p_${code}_2p.gmo`, `obj/p_${code}_3p.gmo`]) });
// stage maps (the 3D stage and the 2D map render come from these)
registerExtractGroup({ id: 'stages', label: 'Stages', estMB: 11, names: () => [...new Set(Object.values(STAGE_MAP).filter(Boolean))].map((n) => `map/${n}.gmo`) });
// audio: the audio module lists its disc files (SE / voice banks, bgm_entry.bin, music tracks) in src/audio/disc_files.js; music is lazy (extracted on first play), banks up front
const aud = import.meta.glob('../audio/disc_files.js', { eager: true });
for (const m of Object.values(aud)) {
  const list = m.DISC_FILES || m.default || m.files || [];
  const arr = typeof list === 'function' ? list() : list;
  if (Array.isArray(arr)) {
    const mk = (id, label, pick, lazy, estMB) => { const names = arr.map((x) => (typeof x === 'string' ? { name: x } : x)).filter(pick).map((x) => x.name); if (names.length) registerExtractGroup({ id, label, lazy, estMB: m.AUDIO_EST_MB && m.AUDIO_EST_MB[id] || estMB, names: () => names }); };
    mk('audio-banks', 'Sound banks', (x) => !x.music && !/\.at3$/i.test(x.name), false, 40); mk('audio-music', 'Music', (x) => x.music || /\.at3$/i.test(x.name), true, 300);
  }
}
