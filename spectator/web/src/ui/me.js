// "My matches": sign in (one-time code from the game, or the recovery code), then delete / anonymise own data, rotate the game's token.
import { h } from './dom.js';
import { apiJSON, fromWireMatch, modeName, stageName, fighterName, fighterColor, showRating } from '../protocol.js';
import { emptyState, spinner } from './common.js';
import { fmtAgo, fmtClock } from './dom.js';
import { stageArt, playerIcon, backdrop } from '../art.js';
import { faceIcon } from './common.js';
import { cardLine } from './players.js';
import { uploadPanel } from './upload.js';

const KEPT = 'Match results used for rankings are kept without your name or replays: deleting matches removes your replays and your name from them, but your rating and rank stay attached to your player. "Erase my player profile" removes them too.';
const MEANING = 'Deleting removes your data from a battle. If you were the only player who shared it, the whole battle is deleted. If other players also shared it, the battle stays and your name becomes "Player N" (your slot number) there.';

/** the Discord sign-in (OAuth implicit grant, scope identify): Discord sends the browser back to the site root with #token_type=...&access_token=..., main.js hands it to finishDiscordLink */
export function discordAuthURL(clientId, mode = 'link') {   // mode 'link': attach Discord to the signed-in player; 'login': sign in as the player that linked it (a new player when nobody has)
  const st = Array.from(crypto.getRandomValues(new Uint8Array(12)), (b) => b.toString(16).padStart(2, '0')).join('');
  // (localStorage: on a phone the Discord app may hand the answer to a new tab)
  try { localStorage.setItem('dissidia-discord-state', st); localStorage.setItem('dissidia-discord-mode', mode); } catch (e) { /* no storage: the sign-in fails safely */ }
  const redirect = location.origin + location.pathname;
  const p = { response_type: 'token', client_id: clientId, scope: 'identify', redirect_uri: redirect, state: st };
  if (mode === 'link') p.prompt = 'none';   // (a first-time login may need Discord's consent screen)
  return 'https://discord.com/oauth2/authorize?' + new URLSearchParams(p);
}
/** called with the URL fragment Discord returned; -> 'ok' | 'fail' for a link, 'login-ok' | 'login-fail' for a sign-in */
export async function finishDiscordLink(frag) {
  const q = new URLSearchParams(frag.replace(/^#/, '')); let want = null, mode = 'link';
  try { want = localStorage.getItem('dissidia-discord-state'); mode = localStorage.getItem('dissidia-discord-mode') || 'link'; localStorage.removeItem('dissidia-discord-state'); localStorage.removeItem('dissidia-discord-mode'); } catch (e) { /* ignore */ }
  const tok = q.get('access_token'), login = mode === 'login'; if (!tok || !want || q.get('state') !== want) return login ? 'login-fail' : 'fail';
  try {
    if (login) await apiJSON('/api/session', { method: 'POST', body: { discord_token: tok } });
    else await apiJSON('/api/me/discord', { method: 'POST', body: { access_token: tok } });
    return login ? 'login-ok' : 'ok';
  } catch (e) { return login ? 'login-fail' : 'fail'; }
}

let pending = null;      // a one-time code still waiting for the viewer's yes (the page can be rebuilt meanwhile)
export function mePage(root, params) {
  document.title = 'My matches - Dissidia 012 Spectator';
  let alive = true, linkNote = '', stopUploads = () => {};
  const box = h('div', { class: 'me' }, spinner());
  const bg = backdrop(root);
  root.append(h('div', { class: 'page-head' }, h('div', null, h('h1', null, 'My matches'),
    h('p', null, 'Battles you shared from your game. You can remove your data from any of them.'))), box);
  const show = (...kids) => { if (alive) box.replaceChildren(...kids.filter(Boolean)); };

  async function start() {
    const code = params.get('code') || pending;
    if (params.get('discord')) {
      const d = params.get('discord'); history.replaceState(null, '', '#/me');
      linkNote = { ok: 'Discord linked.', fail: 'Discord could not be linked (the sign-in was cancelled or rejected).', 'login-ok': '',
        'login-fail': 'The Discord sign-in was cancelled or rejected.' }[d] ?? '';
    }
    if (code) {                                   // one-time link from the game: exchange it, then take it out of the URL
      history.replaceState(null, '', '#/me');
      pending = code; const yes = await askSignIn(); pending = null;
      if (!yes) return signIn(linkNote);      // a link somebody else sent would sign this browser in as their player
      try { await apiJSON('/api/session', { method: 'POST', body: { code } }); } catch (e) { return signIn(e.status === 429 ? 'Too many attempts. Try again later.' : 'That link has expired or was already used. Create a new one in the game.'); }
    }
    try {
      const me = await apiJSON('/api/me');
      // the game's "Link My Discord" link. Ask first, never go to Discord by itself: a link somebody else sent would tie this Discord account to their player
      if (params.get('link') === 'discord' && me.discord && me.discord.client_id && !me.discord.linked) return askLink(me);
      return await signedIn(me, linkNote);
    } catch (e) { if (e.status === 401) return signIn(linkNote); bg.set([]); show(emptyState('Cannot load your matches', e.message)); }
  }

  const askSignIn = () => new Promise((done) => show(h('div', { class: 'plate' }, h('div', { class: 'plate-in', style: { display: 'grid', gap: '12px', justifyItems: 'start' } },
    h('h2', null, 'Sign in'),
    h('p', null, 'This link signs this browser in as the player whose game made it. Only go on if that was your own game.'),
    h('button', { class: 'btn', type: 'button', id: 'me-signin-now', onclick: () => done(true) }, h('span', null, 'Sign in')),
    h('button', { class: 'btn small', type: 'button', id: 'me-signin-no', onclick: () => done(false) }, h('span', null, 'Not now'))))));

  function askLink(me) {
    show(h('div', { class: 'plate' }, h('div', { class: 'plate-in', style: { display: 'grid', gap: '12px', justifyItems: 'start' } },
      h('h2', null, 'Link your Discord'),
      h('p', null, 'This ties your Discord account to the game that showed you this link. Only go on if that was your own game.'),
      h('a', { class: 'btn', id: 'me-link-now', href: discordAuthURL(me.discord.client_id) }, h('span', null, 'Link my Discord')),
      h('button', { class: 'btn small', type: 'button', onclick: () => signedIn(me, '') }, h('span', null, 'Not now')))));
  }

  function signIn(msg) {
    stopUploads();
    bg.set([]);
    const input = h('input', { type: 'text', 'aria-label': 'Recovery code', placeholder: 'XXXX-XXXX-XXXX-XXXX-XXXX', autocomplete: 'off', spellcheck: 'false' });
    const err = h('p', { class: 'me-err', role: 'alert' }, msg || ''), dcBox = h('div', { style: { display: 'grid', gap: '8px', justifyItems: 'start' } });
    const go = async () => {
      try { await apiJSON('/api/session', { method: 'POST', body: { recovery_code: input.value } }); start(); }
      catch (e) { err.textContent = e.status === 429 ? 'Too many attempts. Try again later.' : 'That recovery code is not valid.'; }
    };
    input.addEventListener('keydown', (e) => { if (e.key === 'Enter') go(); });
    show(h('div', { class: 'plate me-signin' }, h('div', { class: 'plate-in', style: { display: 'grid', gap: '12px' } },
      h('h2', null, 'Sign in'),
      h('p', { id: 'me-why' }, 'Signed in, you can remove your data from the battles you shared, and upload a Battle Replay: a fight you saved with the game\'s own replay feature, on a PSP, in PPSSPP or in this port.'),
      h('p', null, 'In the game open Settings, Network, Spectator and choose "Manage my matches on the web". It shows a link and a QR code that sign you in here for ten minutes, once.'),
      h('p', null, 'No game at hand? Enter the recovery code you were shown when the game registered.'),
      h('label', { class: 'field' }, h('span', null, 'Recovery code'), input), err,
      h('div', null, h('button', { class: 'btn', type: 'button', id: 'me-signin', onclick: go }, h('span', null, 'Sign in'))),
      dcBox)));
    apiJSON('/api/discord/client').then((c) => { if (c && c.client_id && alive) dcBox.append(h('p', null, 'Or sign in with Discord. If you have no player here yet, this makes one. Only your Discord user id is read, and it is stored hashed.'), h('a', { class: 'btn', id: 'me-discord-login', href: discordAuthURL(c.client_id, 'login') }, h('span', null, 'Sign in with Discord'))); }).catch(() => {});
  }

  function confirmBar(text, label, action, host) {
    const bar = h('div', { class: 'me-confirm', role: 'group' }, h('span', null, text),
      h('button', { class: 'btn small danger', type: 'button', 'data-act': 'confirm', onclick: async () => { const all = bar.querySelectorAll('button'); all.forEach((b) => { b.disabled = true; });
        try { await action(); } catch (e) { bar.querySelector('span').textContent = 'That did not work. ' + (navigator.onLine === false ? 'You are offline.' : 'Try again in a moment.'); all.forEach((b) => { b.disabled = false; }); } } }, h('span', null, label)),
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
        h('div', { class: 'when stage-cell' }, stageArt(m.stage), h('span', null, stageName(m.stage), h('br'), fmtClock(m.duration || 0))),
        h('div', { class: 'sides' }, [...new Set(m.fighters.map((f) => f.team))].map((t) => h('span', { class: 'side', style: { '--tc': fighterColor(m, m.fighters.find((f) => f.team === t)) } }, m.fighters.filter((f) => f.team === t).flatMap((f, i) => [i ? ' / ' : '', h('span', null, faceIcon(f.charId, f.costume, false, f.charName), fighterName(f))])))),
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
    // ---- player identity: devices linked to this player, linking another device, erasing the profile
    const pl = me.player, devs = me.devices || [];
    bg.set(pl ? (pl.top_costume ? [pl.top_costume.char] : []).concat(pl.top_chars || []) : me.matches.map(fromWireMatch).flatMap((m) => m.fighters.filter((f) => f.slot === m.mySlot).map((f) => f.charId)));
    const linkInput = h('input', { type: 'text', id: 'link-code', 'aria-label': 'Code of the other device', placeholder: "XXXXX-XXXXX or the other device's recovery code", autocomplete: 'off', spellcheck: 'false' });
    const linkMsg = h('p', { class: 'me-note', id: 'link-msg', role: 'status' }, '');
    const link = async () => {
      const v = linkInput.value.trim(); if (!v) return;
      const body = /^[A-Z0-9]{5}-[A-Z0-9]{5}$/i.test(v) ? { code: v } : { recovery_code: v };
      try { await apiJSON('/api/me/link', { method: 'POST', body }); refresh('Device linked. Both installs now count as one player.'); }
      catch (e) { linkMsg.textContent = e.status === 429 ? 'Too many attempts. Try again later.' : e.status === 400 ? 'That is this device.' : 'That code is not valid (a sign-in code works once and for ten minutes).'; }
    };
    linkInput.addEventListener('keydown', (e) => { if (e.key === 'Enter') link(); });
    const unlinkBtn = (d) => h('button', { class: 'btn small', type: 'button', 'data-act': 'unlink', 'data-dev': d.id, onclick: async () => {
      try { const r = await apiJSON('/api/me/unlink', { method: 'POST', body: { device: d.id } }); refresh(r.may_relink ? 'Unlinked. It links again by itself if that install still has the same save identity.' : 'Unlinked.'); } catch (e) { linkMsg.textContent = 'Could not unlink: ' + e.message; } } }, h('span', null, 'Unlink'));
    const via = (d) => d.via.length ? 'linked by ' + d.via.join(', ') : (devs.length > 1 ? '' : 'only device');
    const eraseHost = h('div', { class: 'me-actions' });
    const who = h('div', { class: 'plate', id: 'me-player' }, h('div', { class: 'plate-in', style: { display: 'grid', gap: '10px' } },
      h('h2', null, 'Your player'),
      pl ? h('p', null, playerIcon(pl.icon, 'picon big'), h('b', null, pl.name), ` \u00b7 ${pl.rank ? 'rank #' + pl.rank + ' (rating ' + showRating(pl.rating.score) + ')' : 'unranked'} \u00b7 ${pl.matches} matches, ${pl.wins}W ${pl.losses}L`) : h('p', null, 'No rated matches yet.'),
      pl ? cardLine(pl) : null,
      h('h3', null, 'Discord'),
      h('p', { id: 'me-discord' }, me.discord && me.discord.linked ? 'Your Discord account is linked. To add another device to this player, use Link My Discord in the game there once.' : 'Not linked. Link your Discord account so all your installs count as one player (only your Discord user id is read, and it is stored hashed).'),
      me.discord && me.discord.client_id ? h('div', null, h('a', { class: 'btn small', id: 'me-discord-link', href: discordAuthURL(me.discord.client_id) }, h('span', null, me.discord.linked ? 'Link a different Discord account' : 'Link my Discord'))) : null,
      (me.names || []).length > 1 ? h('div', { id: 'me-names' }, h('h3', null, 'Player names from your saves'), h('ul', { class: 'me-devs' }, me.names.map((n) => h('li', null, h('b', null, n.name), h('span', null, (n.this ? 'this device' : 'device ' + n.device) + ' \u00b7 ' + fmtAgo(n.at)))))) : null,
      h('p', { class: 'me-hint', id: 'me-kept' }, KEPT),
      h('h3', null, 'Devices'),
      h('ul', { class: 'me-devs', id: 'me-devs' }, devs.map((d) => h('li', { 'data-dev': d.id }, h('span', null, (d.this ? 'This device' : 'Device ' + d.id) + ' \u00b7 last seen ' + fmtAgo(d.last_seen) + (via(d) ? ' \u00b7 ' + via(d) : '')), d.this ? null : unlinkBtn(d)))),
      h('div', { style: { display: 'grid', gap: '8px' } }, h('label', { class: 'field' }, h('span', null, 'Link another device'), linkInput),
        h('div', null, h('button', { class: 'btn small', type: 'button', id: 'link-go', onclick: link }, h('span', null, 'Link')), ' ', h('small', { style: { color: 'var(--dim)' } }, 'Use the one-time code from that device ("Manage my matches on the web") or its recovery code.')), linkMsg),
      h('div', null, h('button', { class: 'btn small danger', type: 'button', id: 'me-erase', onclick: () => { if (!eraseHost.querySelector('.me-confirm')) confirmBar('Erase your player profile? Your ratings, your name, your Discord link and device links are removed, your matches are deleted as above and the ranking is recomputed. This cannot be undone.', 'Erase my player profile', async () => { await apiJSON('/api/me/erase-profile', { method: 'POST' }); refresh('Your player profile was erased.'); }, eraseHost); } }, h('span', null, 'Erase my player profile')), eraseHost)));
    stopUploads(); const up = me.uploads ? uploadPanel(me.uploads, () => refresh('')) : null; stopUploads = up ? up.stop : () => {};
    if (params.get('upload') && !up && !msg) note.textContent = 'Replays cannot be uploaded on this server.';   // (came by "Upload a replay": never a silent dead end)
    show(up && up.el, h('p', { class: 'me-hint' }, MEANING), who, tools, bar, note, list);
  }
  start();
  return () => { alive = false; stopUploads(); };
}
