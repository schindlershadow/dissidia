// "Upload a replay" on My matches: the game's own Battle Replay saves. The page only picks the save's files out of what was chosen (a folder, files, a .zip);
// the server has a copy of the game play the save and answers with the match (psprecomp/tools/spectate_server/replay_jobs.py).
import { h, fmtAgo } from './dom.js';
import { apiJSON } from '../protocol.js';

const NAMES = ['REPLAY.BIN', 'PARAM.SFO', 'WALK.BIN'], MAX_FILE = 524288, MAX_ZIP = 64 << 20, MAX_AT_ONCE = 5;
const WHY = {
  inexact: 'This replay does not play back the way the fight went, so it was not added. That happens with battles of more than two fighters, with replays saved before the fight was over, and with fights walked with the stick in an older version of this game.',
  timeout: 'Converting it took too long, so it was stopped.', too_short: 'The fight is too short to be shown.',
  failed: 'The game could not play this replay. It has to be a Battle Replay save of the US version (ULUS10566).',
};
const REFUSED = { 400: 'That is not a Battle Replay save.', 401: 'You are signed out. Reload the page and sign in again.', 413: 'That file is too large to be a Battle Replay save.', 429: 'You have uploaded many replays. Try again in a while.', 503: 'Too many replays are waiting. Try again when yours are done.' };

/** the entries of a .zip that belong to a replay save: [{path, data}] (stored and deflated entries; anything else is skipped) */
export async function zipEntries(buf) {
  const v = new DataView(buf), out = []; let e = buf.byteLength - 22;
  while (e >= 0 && e > buf.byteLength - 65558 && v.getUint32(e, true) !== 0x06054b50) e--;
  if (e < 0 || v.getUint32(e, true) !== 0x06054b50) return out;
  let p = v.getUint32(e + 16, true);
  for (let n = v.getUint16(e + 10, true); n > 0 && p + 46 <= buf.byteLength && v.getUint32(p, true) === 0x02014b50; n--) {
    const method = v.getUint16(p + 10, true), packed = v.getUint32(p + 20, true), size = v.getUint32(p + 24, true), nl = v.getUint16(p + 28, true), at = v.getUint32(p + 42, true);
    const path = new TextDecoder().decode(new Uint8Array(buf, p + 46, nl)); p += 46 + nl + v.getUint16(p + 30, true) + v.getUint16(p + 32, true);
    if (!NAMES.includes(path.split('/').pop().toUpperCase()) || size > MAX_FILE || at + 30 > buf.byteLength) continue;
    const from = at + 30 + v.getUint16(at + 26, true) + v.getUint16(at + 28, true); if (from + packed > buf.byteLength) continue;
    const raw = new Uint8Array(buf, from, packed);
    if (method === 0) out.push({ path, data: raw });
    else if (method === 8) {
      const rd = new Blob([raw]).stream().pipeThrough(new DecompressionStream('deflate-raw')).getReader(), data = new Uint8Array(size); let got = 0;
      for (;;) { const { done, value } = await rd.read(); if (done) break; if (got + value.length > size) { rd.cancel(); got = -1; break; } data.set(value, got); got += value.length; }
      if (got === size) out.push({ path, data });
    }
  }
  return out;
}
/** chosen files -> replay saves: [{REPLAY.BIN, PARAM.SFO, WALK.BIN?}], one per folder */
export async function findSaves(files) {
  const all = [];
  for (const { path, file } of files) {
    if (/\.zip$/i.test(path)) { if (file.size <= MAX_ZIP) for (const x of await zipEntries(await file.arrayBuffer())) all.push({ path: path + '/' + x.path, data: x.data }); }
    else if (NAMES.includes(path.split('/').pop().toUpperCase()) && file.size <= MAX_FILE) all.push({ path, data: new Uint8Array(await file.arrayBuffer()) });
  }
  const dirs = new Map();
  for (const { path, data } of all) { const i = path.lastIndexOf('/'), d = path.slice(0, Math.max(i, 0)); if (!dirs.has(d)) dirs.set(d, {}); dirs.get(d)[path.slice(i + 1).toUpperCase()] = data; }
  return [...dirs.values()].filter((s) => s['REPLAY.BIN'] && s['PARAM.SFO']);
}
const b64 = (u8) => { let s = ''; for (let i = 0; i < u8.length; i += 32768) s += String.fromCharCode(...u8.subarray(i, i + 32768)); return btoa(s); };
async function dropped(dt) {   // files and whole folders dropped on the panel
  const out = [], walk = async (e, dir) => {
    if (out.length > 2000) return;
    if (e.isFile) out.push({ path: dir + e.name, file: await new Promise((ok, no) => e.file(ok, no)) });
    else if (e.isDirectory) { const r = e.createReader(); for (;;) { const l = await new Promise((ok, no) => r.readEntries(ok, no)); if (!l.length) break; for (const x of l) await walk(x, dir + e.name + '/'); } }
  };
  for (const e of [...dt.items].map((i) => i.webkitGetAsEntry && i.webkitGetAsEntry()).filter(Boolean)) await walk(e, '');
  return out;
}

/** {el, stop}; `onNew` is called when an upload has become a match (My matches then loads its list again) */
export function uploadPanel(first, onNew) {
  let timer = 0, alive = true, busy = false, known = new Set(first.filter((u) => u.state === 'done').map((u) => u.id));
  const msg = h('p', { class: 'me-note', id: 'up-msg', role: 'status' }), list = h('ul', { class: 'me-devs', id: 'up-list' });
  const files = h('input', { type: 'file', multiple: true, hidden: true, id: 'up-files', onchange: () => take([...files.files].map((f) => ({ path: f.name, file: f })), files) });
  const folder = h('input', { type: 'file', webkitdirectory: true, hidden: true, id: 'up-folder', onchange: () => take([...folder.files].map((f) => ({ path: f.webkitRelativePath || f.name, file: f })), folder) });
  const canFolder = 'webkitdirectory' in folder && !matchMedia('(pointer: coarse)').matches;
  const line = (u) => h('li', { 'data-up': u.id, 'data-state': u.state }, h('span', null, fmtAgo(u.at)), ' ',
    u.state === 'done' ? h('a', { class: 'btn small', href: '#/match/' + encodeURIComponent(u.match) }, h('span', null, 'Watch')) : null,
    h('span', null, u.state === 'queued' ? (u.ahead ? `Waiting: ${u.ahead} ahead of it` : 'Waiting to start') : u.state === 'converting' ? 'The game is playing it back. This takes a few minutes; you can leave this page.'
      : u.state === 'done' ? (u.duplicate ? 'This fight was on the site already.' : 'Ready') : WHY[u.error] || WHY.failed));
  function draw(ups) {
    list.replaceChildren(...ups.map(line)); clearTimeout(timer);
    if (alive && ups.some((u) => u.state === 'queued' || u.state === 'converting')) timer = setTimeout(poll, 3000);
    if (ups.some((u) => u.state === 'done' && !known.has(u.id))) onNew();
  }
  async function poll() { try { const r = await apiJSON('/api/me/replays'); if (alive) draw(r.uploads); } catch (e) { if (alive && e.status !== 401) timer = setTimeout(poll, 10000); } }
  async function take(chosen, input) {
    if (busy || !chosen.length) return; busy = true; msg.textContent = 'Reading...';
    try {
      const saves = await findSaves(chosen);
      if (!saves.length) { msg.textContent = 'No Battle Replay save in there. It is a folder such as ULUS10566Replay00, with REPLAY.BIN and PARAM.SFO in it.'; return; }
      let sent = 0; await apiJSON('/api/me/replays');   // (signed out meanwhile: the server would refuse the large body before it says why)
      for (const s of saves.slice(0, MAX_AT_ONCE)) {
        msg.textContent = `Uploading ${sent + 1} of ${Math.min(saves.length, MAX_AT_ONCE)}...`;
        const r = await apiJSON('/api/me/replays', { method: 'POST', body: { files: Object.fromEntries(Object.entries(s).map(([n, d]) => [n, b64(d)])) } }); sent++; if (alive) draw(r.uploads);
      }
      msg.textContent = saves.length > MAX_AT_ONCE ? `Uploaded the first ${sent} of ${saves.length} replays.` : sent > 1 ? `Uploaded ${sent} replays.` : 'Uploaded.';
    } catch (e) { msg.textContent = REFUSED[e.status] || 'The upload did not work. Try again.'; } finally { busy = false; if (input) input.value = ''; }
  }
  const el = h('div', { class: 'plate', id: 'me-upload' }, h('div', { class: 'plate-in', style: { display: 'grid', gap: '10px' } },
    h('h2', null, 'Upload a replay'),
    h('p', null, 'Add a Battle Replay you saved in the game, on a PSP, in PPSSPP or here. Everyone can watch it. The fighters are shown as Player 1 and Player 2, and it does not count for rankings.'),
    h('p', { class: 'me-hint' }, 'Choose the save folder (PSP/SAVEDATA/ULUS10566Replay00 or a higher number), a .zip of it, or drop either here. If the folder has a WALK.BIN, it is needed too. Only fights between two fighters work.'),
    h('div', { class: 'me-tools' }, canFolder ? h('button', { class: 'btn', type: 'button', id: 'up-pick-folder', onclick: () => folder.click() }, h('span', null, 'Choose the folder')) : null,
      h('button', { class: canFolder ? 'btn small' : 'btn', type: 'button', id: 'up-pick', onclick: () => files.click() }, h('span', null, 'Choose a .zip or files')), files, folder), msg, list));
  el.addEventListener('dragover', (e) => { e.preventDefault(); el.classList.add('drop'); });
  el.addEventListener('dragleave', () => el.classList.remove('drop'));
  el.addEventListener('drop', async (e) => { e.preventDefault(); e.stopPropagation(); el.classList.remove('drop'); const d = e.dataTransfer; try { take(await dropped(d)); } catch { msg.textContent = 'Those files could not be read.'; } });
  draw(first);
  return { el, stop: () => { alive = false; clearTimeout(timer); } };
}
