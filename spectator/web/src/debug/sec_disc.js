// Debug: the viewer's disc. ISO state, the extracted OPFS archive (size, files, disc record), the extract manifest groups, and the lookups the viewer does.
import { h, fmtNum } from '../ui/dom.js';
import { isoState, pickIso, extractNow, forgetDisc } from '../iso/state.js';
import { ISO, isoHas } from '../iso/isofs.js';
import { extractGroups, EXTRACT_VERSION } from '../iso/extract_manifest.js';
import { storeOpen } from '../iso/extract.js';
import { CHARS, charName } from '../protocol.js';
import { faceIcon } from '../ui/common.js';

export default {
  async mount(el) {
    const kv = h('div', { class: 'dbg-kv', id: 'disc-kv' }), man = h('div', { id: 'disc-manifest' }), chars = h('div', { id: 'disc-chars' });
    const row = (k, v) => [h('b', null, k), h('span', null, v)];
    async function draw() {
      const st = await storeOpen().catch(() => null), est = navigator.storage && navigator.storage.estimate ? await navigator.storage.estimate().catch(() => null) : null;
      kv.replaceChildren(...row('Disc ready', String(isoState.ready)), ...row('Name', isoState.name || '-'), ...row('Via', isoState.via || '-'), ...row('Busy / progress', `${isoState.busy} / ${isoState.progress}`), ...row('Error', isoState.error || '-'),
        ...row('Remembered', isoState.saved ? JSON.stringify(isoState.saved) : '-'), ...row('ISO index entries', ISO.index ? fmtNum(ISO.index.size) : '-'), ...row('Extract archive', st ? `v${EXTRACT_VERSION}: ${fmtNum(st.count())} files, ${(st.size() / 1048576).toFixed(1)} MB, disc ${st.disc ? st.disc.name : '?'}` : 'none'),
        ...row('Browser storage', est ? `${((est.usage || 0) / 1048576).toFixed(1)} MB used of ${((est.quota || 0) / 1073741824).toFixed(1)} GB` : '-'), ...row('Extract status', isoState.extractStatus || '-'));
      man.replaceChildren(h('table', { class: 'dbg-table' }, h('tr', null, h('th', null, 'Group'), h('th', null, 'Files'), h('th', null, 'Est.'), h('th', null, 'Lazy'), h('th', null, 'On this disc')),
        extractGroups().map((g) => { const names = g.names(); return h('tr', null, h('td', null, g.label), h('td', null, String(names.length)), h('td', null, g.estMB + ' MB'), h('td', null, g.lazy ? 'yes' : ''), h('td', null, ISO.index ? `${names.filter((n) => isoHas(n)).length} / ${names.length}` : '-')); })));
      chars.replaceChildren(h('table', { class: 'dbg-table' }, h('tr', null, h('th', null, 'Id'), h('th', null, 'Character'), h('th', null, 'Code'), h('th', null, 'Model 1p / 2p / 3p / manikin'), h('th', null, 'Moveset')),
        Object.entries(CHARS).map(([id, [, code]]) => h('tr', null, h('td', null, id), h('td', null, [1, 2, 3].map((cs) => faceIcon(+id, cs)), charName(+id)), h('td', null, code), h('td', null, ISO.index ? ['1p', '2p', '3p', 'zako'].map((c) => (isoHas(`obj/p_${code}_${c}.gmo`) ? c : '-')).join(' ') : '-'), h('td', null, ISO.index ? (isoHas(`obj/p_${code}.objx`) ? 'yes' : 'no') : '-')))));
    }
    const btn = (l, f, id) => h('button', { class: 'btn small', type: 'button', id, onclick: async () => { try { await f(); } catch (e) { alert(e.message); } draw(); } }, l);
    el.append(h('div', { class: 'dbg-row' }, btn('Load disc...', pickIso, 'disc-load'), btn('Extract now (OPFS)', extractNow, 'disc-extract'), btn('Forget disc + archive', forgetDisc, 'disc-forget'), btn('Refresh', () => {}, 'disc-refresh')),
      h('h2', null, 'State'), kv, h('h2', null, 'Extract manifest'), man, h('h2', null, 'Per character'), chars);
    await draw(); const off = isoState.on(() => draw());
    return () => off();
  },
};
