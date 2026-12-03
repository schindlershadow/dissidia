// "My matches": sign in (one-time code from the game, or the recovery code), then delete / anonymise own data, rotate the game's token.
import { h } from './dom.js';
import { apiJSON, fromWireMatch, modeName, stageName, charName, teamColor } from '../protocol.js';
import { emptyState, spinner } from './common.js';
import { fmtAgo, fmtClock } from './dom.js';

const MEANING = 'Deleting removes your data from a battle. If you were the only player who shared it, the whole battle is deleted. If other players also shared it, the battle stays and your name becomes "Player N" (your slot number) there.';

export function mePage(root, params) {
  document.title = 'My matches - Dissidia 012 Spectator';
  let alive = true;
  const box = h('div', { class: 'me' }, spinner());
  root.append(h('div', { class: 'page-head' }, h('div', null, h('div', { class: 'eyebrow' }, 'Privacy'), h('h1', null, 'My matches'),
    h('p', null, 'Battles you shared from your game. You can remove your data from any of them.'))), box);
  const show = (...kids) => { if (alive) box.replaceChildren(...kids); };

  async function start() {
    const code = params.get('code');
    if (code) {                                   // one-time link from the game: exchange it, then take it out of the URL
      history.replaceState(null, '', '#/me');
      try { await apiJSON('/api/session', { method: 'POST', body: { code } }); } catch (e) { return signIn(e.status === 429 ? 'Too many attempts. Try again later.' : 'That link has expired or was already used. Create a new one in the game.'); }
    }
    try { return await signedIn(await apiJSON('/api/me')); } catch (e) { if (e.status === 401) return signIn(); show(emptyState('Cannot load your matches', e.message)); }
  }

  function signIn(msg) {
    const input = h('input', { type: 'text', 'aria-label': 'Recovery code', placeholder: 'XXXX-XXXX-XXXX-XXXX-XXXX', autocomplete: 'off', spellcheck: 'false' });
    const err = h('p', { class: 'me-err', role: 'alert' }, msg || '');
    const go = async () => {
      try { await apiJSON('/api/session', { method: 'POST', body: { recovery_code: input.value } }); start(); }
      catch (e) { err.textContent = e.status === 429 ? 'Too many attempts. Try again later.' : 'That recovery code is not valid.'; }
    };
    input.addEventListener('keydown', (e) => { if (e.key === 'Enter') go(); });
    show(h('div', { class: 'plate' }, h('div', { class: 'plate-in', style: { display: 'grid', gap: '12px' } },
      h('h2', null, 'Sign in'),
      h('p', null, 'In the game open Settings, Network, Spectator and choose "Manage my matches on the web". It shows a link and a QR code that sign you in here for ten minutes, once.'),
      h('p', null, 'No game at hand? Enter the recovery code you were shown when the game registered.'),
      h('label', { class: 'field' }, h('span', null, 'Recovery code'), input), err,
      h('div', null, h('button', { class: 'btn', type: 'button', id: 'me-signin', onclick: go }, h('span', null, 'Sign in'))))));
  }

  function confirmBar(text, label, action, host) {
    const bar = h('div', { class: 'me-confirm', role: 'group' }, h('span', null, text),
      h('button', { class: 'btn small danger', type: 'button', 'data-act': 'confirm', onclick: async () => { bar.querySelectorAll('button').forEach((b) => { b.disabled = true; }); await action(); } }, h('span', null, label)),
      h('button', { class: 'btn small', type: 'button', 'data-act': 'cancel', onclick: () => bar.remove() }, h('span', null, 'Cancel')));
    host.append(bar); bar.querySelector('[data-act=confirm]').focus();
  }

  async function signedIn(me, msg) {
    const refresh = async (message) => signedIn(await apiJSON('/api/me'), message);
    const note = h('div', { class: 'me-note', role: 'status' }, msg || '');
    const tools = h('div', { class: 'me-tools' });
    const list = h('div', { class: 'rows' });
    const rows = me.matches.map(fromWireMatch).map((m) => {
      const slot = m.mySlot != null && m.mySlot >= 0 ? m.mySlot + 1 : null;
      const text = m.others === 0 ? 'Only you shared this battle, so it will be deleted.' : `${m.others} other player${m.others > 1 ? 's' : ''} also shared this battle: it stays, and your name becomes "Player ${slot || 'N'}".`;
      const host = h('div', { class: 'me-actions' });
      const row = h('div', { class: 'plate me-row', 'data-id': m.id }, h('div', { class: 'plate-in' },
        h('div', { class: 'when' }, h('b', { style: { color: 'var(--gold-1)', fontFamily: 'var(--font-display)', letterSpacing: '.08em' } }, modeName(m.mode)), h('br'), fmtAgo(m.startedAt)),
        h('div', { class: 'when' }, stageName(m.stage), h('br'), fmtClock(m.duration || 0)),
        h('div', { class: 'sides' }, [...new Set(m.fighters.map((f) => f.team))].map((t) => h('span', { class: 'side', style: { '--tc': teamColor(t) } }, m.fighters.filter((f) => f.team === t).map((f) => charName(f.charId)).join(' / ')))),
        h('a', { class: 'btn small', href: `#/match/${encodeURIComponent(m.id)}` }, h('span', null, 'Replay')),
        h('button', { class: 'btn small', type: 'button', 'data-act': 'delete', onclick: () => { if (!host.querySelector('.me-confirm')) confirmBar(text, 'Delete', async () => { await apiJSON('/api/me/matches/' + encodeURIComponent(m.id), { method: 'DELETE' }); refresh(); }, host); } }, h('span', null, 'Delete')),
        host));
      return row;
    });
    list.append(...(rows.length ? rows : [emptyState('Nothing shared yet', 'Matches you play online with sharing on will appear here.')]));
    const bar = h('div', { class: 'me-bar' });
    tools.append(
      h('button', { class: 'btn small', type: 'button', id: 'me-delete-all', disabled: !rows.length, onclick: () => { if (!bar.querySelector('.me-confirm')) confirmBar('Remove your data from all ' + rows.length + ' battles? ' + MEANING, 'Delete all', async () => { const r = await apiJSON('/api/me/delete-all', { method: 'POST' }); await refresh(`Done: ${r.deleted} deleted, ${r.anonymised} anonymised.`); }, bar); } }, h('span', null, 'Delete all my matches')),
      h('button', { class: 'btn small', type: 'button', id: 'me-rotate', onclick: () => { if (!bar.querySelector('.me-confirm')) confirmBar('Rotate my token? The game stops being able to publish until you reconnect it with the new recovery code shown next.', 'Rotate token', async () => {
        const r = await apiJSON('/api/me/rotate', { method: 'POST' });
        note.replaceChildren(h('b', null, 'Your new recovery code: '), h('code', { id: 'me-newcode' }, r.recovery_code), h('p', null, 'Write it down. In the game choose "Reconnect with recovery code" and enter it. The old token no longer works.'));
        bar.querySelector('.me-confirm')?.remove();
      }, bar); } }, h('span', null, 'Rotate my token')),
      h('button', { class: 'btn small', type: 'button', id: 'me-signout', onclick: async () => { try { await apiJSON('/api/session/logout', { method: 'POST' }); } catch {} signIn('Signed out.'); } }, h('span', null, 'Sign out')));
    show(h('p', { class: 'me-hint' }, MEANING), tools, bar, note, list);
  }
  start();
  return () => { alive = false; };
}
