import '@fontsource/cinzel/400.css'; import '@fontsource/cinzel/700.css'; import '@fontsource/cinzel/900.css';
import '@fontsource/eb-garamond/400.css'; import '@fontsource/eb-garamond/500.css'; import '@fontsource/eb-garamond/700.css';
import './style/theme.css'; import './style/match.css'; import './style/hud2.css'; import './style/hud_layout.css'; import './style/cine.css'; import './style/banter.css'; import './style/rivals.css';
import { API, apiBase } from './protocol.js';
import { buildShell } from './ui/shell.js';
import { useIsoFile, restoreIso, isoState, keepCopy } from './iso/state.js';
import * as persist from './iso/persist.js';
import { lobbyPage } from './ui/lobby.js';
import { historyPage } from './ui/history.js';
import { detailPage } from './ui/detail.js';
import { playersPage, playerPage } from './ui/players.js';
import { memory } from './memory.js';
import { mePage, finishDiscordLink } from './ui/me.js';
import { startFeed, alerts } from './alerts.js';
import { wantPerf, startPerfHud } from './perfhud.js';
import { rivalryPage } from './ui/rivals.js';
import { discKnown } from './art.js';
import { loadCachedMenuArt, buildMenuArt, clearMenuArt, menuArtReady, menuArtCurrent, onMenuArt } from './menuart.js';
import { isoGet } from './iso/isofs.js';
import { pageView, timing } from './analytics.js';
import { reducedMotion } from './settings.js';
import { emptyState } from './ui/common.js';
import { h } from './ui/dom.js';
import { loadPart } from './loadpart.js';

// back from Discord's sign-in (#token_type=Bearer&access_token=..., in any order): link the account, then show My matches
if (/^#(?!\/)(.*&)?(access_token|error)=/.test(location.hash)) { const frag = location.hash; history.replaceState(null, '', location.pathname + location.search + '#/me'); finishDiscordLink(frag).then((res) => { location.hash = '#/me?discord=' + res; }); }
const q = new URLSearchParams(location.search);
API.base = apiBase(location.search, import.meta.env.DEV);
const { main, mark } = buildShell(document.getElementById('app'), {
  onReplayFile: (rep, name) => { memory.file = { ...rep, name }; location.hash = '#/file'; },
});
// test hook only: lets the Playwright suite hand an ISO File to the viewer (nothing is bundled or committed)
window.__spectator = { useIsoFile, alerts, isoState, persist, keepCopy, restoreIso };
startFeed();
// the saved disc is opened once the first page is up (it can take a moment: a handle's permission, or ~300 MB of saved data), not before it
let restoring = null;
const restoreLater = () => { if (restoring) return; restoring = restoreIso().then(() => timing('disc', { via: isoState.ready ? isoState.via || 'file' : 'none' })); };
setTimeout(restoreLater, 3000);   // (a page that fails to render must not keep the disc away)
if (wantPerf()) startPerfHud(); addEventListener('hashchange', () => { if (wantPerf()) startPerfHud(); });

const routes = [
  [/^#\/?$/, (m, r) => lobbyPage(r)],
  [/^#\/live\/(.+)$/, (m, r) => loadPart(() => import('./ui/match.js')).then((x) => x.livePage(r, decodeURIComponent(m[1])))],
  [/^#\/history(?:\?(.*))?$/, (m, r) => historyPage(r, new URLSearchParams(m[1] || ''))],
  [/^#\/match\/(.+)$/, (m, r) => detailPage(r, decodeURIComponent(m[1]))],
  [/^#\/players(?:\?(.*))?$/, (m, r) => playersPage(r, new URLSearchParams(m[1] || ''))],
  [/^#\/player\/(.+)$/, (m, r) => playerPage(r, decodeURIComponent(m[1]))],
  [/^#\/rivals\/([^/]+)\/([^/]+)$/, (m, r) => rivalryPage(r, decodeURIComponent(m[1]), decodeURIComponent(m[2]))],
  [/^#\/me(?:\?(.*))?$/, (m, r) => mePage(r, new URLSearchParams(m[1] || ''))],
  [/^#\/stats(?:\?(.*))?$/, (m, r) => loadPart(() => import('./ui/stats.js')).then((x) => x.statsPage(r, new URLSearchParams(m[1] || '')))],
  [/^#\/file$/, (m, r) => loadPart(() => import('./ui/match.js')).then((x) => x.filePage(r))],
  [/^#\/debug(?:\/([a-z]+))?(?:\?(.*))?$/, (m, r) => loadPart(() => import('./debug/index.js')).then((x) => x.debugPage(r, m[1], new URLSearchParams(m[2] || '')))],
];
let dispose = null, token = 0, shown = null, fade = null, st = 0, old = null;
// a page that is only rebuilt (a disc became known) stays on screen until its successor has its data: no placeholder in between
const endSwap = () => { if (!old) return; const o = old; old = null; o.mo.disconnect(); clearTimeout(o.t); try { if (o.dispose) o.dispose(); } catch (e) { console.error(e); } o.nodes.forEach((x) => x.remove()); delete main.dataset.swap; };
const fresh = () => [...main.childNodes].filter((x) => !old.nodes.includes(x));
const swapWhenReady = () => { if (old && fresh().length && !fresh().some((x) => x.nodeType === 1 && (x.matches('.sk') || x.querySelector('.sk')))) endSwap(); };
// every history entry remembers how far it was scrolled: Back and Forward return there, a new page starts at the top
history.scrollRestoration = 'manual';
addEventListener('scroll', () => { clearTimeout(st); st = setTimeout(() => history.replaceState({ ...history.state, y: scrollY }, ''), 120); }, { passive: true });
async function route() {
  const my = ++token;
  const hash = location.hash || '#/';
  if (hash === shown && main.firstChild && !old) {
    old = { dispose, nodes: [...main.childNodes], mo: new MutationObserver(swapWhenReady), t: setTimeout(endSwap, 3000) }; dispose = null;
    old.nodes.forEach((x) => { if (x.nodeType === 1) x.dataset.old = ''; }); main.dataset.swap = ''; old.mo.observe(main, { childList: true, subtree: true });
  } else {
    if (hash !== shown) endSwap();
    if (dispose) { try { dispose(); } catch (e) { console.error(e); } dispose = null; }
    if (old) fresh().forEach((x) => x.remove()); else main.replaceChildren();   // (rebuilt twice in a row: the first successor is dropped, the page on screen stays)
  }
  mark();
  if (hash !== shown) {   // (not when the same page is only rebuilt)
    shown = hash; clearTimeout(st); if (fade) fade.cancel();
    const y = (history.state && history.state.y) || 0; main.style.minHeight = y ? y + innerHeight + 'px' : ''; scrollTo(0, y);   // (tall enough to return to the place before the data is back)
    if (y) setTimeout(() => { if (my === token) main.style.minHeight = ''; }, 3000);
    // the new page comes in over 180 ms while it loads: nothing waits for it, and a faster click simply starts over. A battle keeps its place (no transform on its stage).
    fade = main.animate(reducedMotion() || /^#\/(live|file|match)/.test(hash) ? { opacity: [0, 1] } : { opacity: [0, 1], transform: ['translateY(8px)', 'none'] }, { duration: 180, easing: 'cubic-bezier(.16,1,.3,1)' });
  }
  for (const [re, fn] of routes) {
    const m = re.exec(hash); if (!m) continue;
    let d;
    try { d = await fn(m, main); } catch (e) {
      console.error(e); if (my !== token) return;
      main.replaceChildren(emptyState('This page could not be loaded', 'The site may have been updated, or the connection was lost.'), h('p', { class: 'after-empty' }, h('button', { class: 'btn', type: 'button', id: 'load-again', onclick: () => location.reload() }, 'Load again'))); return;
    }
    if (my !== token) { if (d) d(); return; } dispose = d || null; swapWhenReady();
    if (!/^#\/(live|file)/.test(hash)) document.title = 'Dissidia 012 Spectator';
    pageView(hash, { disc: isoState.ready ? isoState.via || 'file' : '' });
    (window.requestIdleCallback || setTimeout)(restoreLater);
    return;
  }
  document.title = 'Page not found - Dissidia 012 Spectator';
  main.append(emptyState('Page not found', 'This address leads nowhere on this site.'), h('p', { class: 'after-empty' }, h('a', { class: 'btn', href: '#/' }, 'Front page'), ' ', h('a', { class: 'btn', href: '#/history' }, 'All battles')));
}
addEventListener('hashchange', route);
// a disc loaded or forgotten switches the game's pictures on or off (src/art.js): rebuild the page, except a match being watched (its viewer follows the disc itself)
const rebuild = () => { if (!/^#\/(live|file|match)/.test(location.hash)) route(); };
{ let known = discKnown(); isoState.on(() => { const k = discKnown(); if (k === known) return; known = k; if (!k) clearMenuArt(); rebuild(); }); }
// the select-screen pictures come from the viewer's own disc (src/menuart.js): from this browser's copy at once, and read from the disc when one is loaded (once per disc)
onMenuArt(rebuild);
{ let built = ''; const want = () => { const k = isoState.ready ? isoState.name : ''; if (!k || k === built || (!built && menuArtCurrent())) return; built = k;   // (a copy of the current set is already saved: not again on every visit)
  const go = (n) => buildMenuArt(isoGet).catch((e) => { if (n < 3) return new Promise((r) => setTimeout(r, 1500 * (n + 1))).then(() => go(n + 1)); console.warn('menu pictures not read from the disc', e); if (!menuArtReady()) built = ''; });
  go(0); };   // retried: a read can fail while the viewer is busy copying the disc into this browser
  loadCachedMenuArt().then(() => { isoState.on(want); want(); }); }
export { main };
route();
