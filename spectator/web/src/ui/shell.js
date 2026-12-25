import { analyticsOff, setAnalyticsOff } from '../analytics.js';
import { h, $, icon, logoSvg, flip } from './dom.js';
import { discKnown } from '../art.js';
import { settings, set } from '../settings.js';
import { readReplayFile } from '../protocol.js';
import { audioSettingsRows } from '../audio/settingsui.js';
import { audioUrl } from '../audio/samples.js';
import { feed, bellButton, askNotify, notifyState, onSoundChange } from '../alerts.js';
import { isoState, pickIso, isoSupported, keepCopy, canKeepCopy, useSavedDisc, forgetDisc } from '../iso/state.js';

const links = [['#/', 'Rivals', /^#\/((live|rivals)\/.*)?$/], ['#/history', 'Battles', /^#\/(history|match)/], ['#/players', 'Players', /^#\/player/], ['#/me', 'My matches', /^#\/me/]];
export function buildShell(root, { onReplayFile }) {
  const nav = h('nav', { class: 'nav', 'aria-label': 'Main' }, links.map(([href, label]) => h('a', { href }, label)));
  const liveN = h('span', { class: 'badge live nav-live', hidden: true }); nav.firstChild.append(liveN);
  feed.on((list) => { liveN.hidden = !list.length; liveN.textContent = `${list.length} live`; });
  const fileIn = h('input', { type: 'file', accept: '.json,.gz,.json.gz,application/json', hidden: true, id: 'replay-file', 'aria-label': 'Open a replay file' });
  fileIn.addEventListener('change', async () => {
    const f = fileIn.files[0]; if (!f) return;
    try { onReplayFile(await readReplayFile(f), f.name); } catch (e) { alert(e.message); }
    fileIn.value = '';
  });
  const isoBtn = h('button', { class: 'btn small', type: 'button', id: 'iso-btn', 'data-t0': 'Show real models from your own Dissidia 012 ISO. The file stays in your browser.', title: 'Show real models from your own Dissidia 012 ISO. The file stays in your browser.' }, h('span', { html: icon.file }), h('span', { class: 'lbl' }, 'Game ISO'));
  const refreshIso = () => { isoBtn.classList.toggle('on', !!isoState.ready); isoBtn.querySelector('.lbl').textContent = isoState.progress >= 0 ? `Saving ${Math.round(isoState.progress * 100)}%` : isoState.ready ? ((isoState.musicMissing || isoState.banterMissing) ? (isoState.musicMissing ? (isoState.banterMissing ? 'Music and voices missing' : 'Music missing') : 'Battle voices missing') + ': pick the ISO again' : 'Disc loaded') : isoState.busy ? 'Reading...' : 'Game ISO'; isoBtn.title = isoState.extractStatus || (isoState.extractBytes ? `Saved in this browser: ${(isoState.extractBytes / 1048576).toFixed(0)} MB` : isoBtn.dataset.t0 || ''); };
  const choose = async () => { try { await pickIso(); } catch (e) { if (e.name !== 'AbortError') alert(e.message); } };
  const offerKeep = (file) => {
    const status = h('p', { id: 'iso-keep-status', 'aria-live': 'polite' });
    const yes = h('button', { class: 'btn primary', type: 'button', id: 'iso-keep' }, 'Keep a copy'), no = h('button', { class: 'btn', type: 'button', id: 'iso-keep-no' }, 'No thanks');
    const close = () => back.remove();
    yes.addEventListener('click', async () => {
      yes.disabled = no.disabled = true; status.textContent = 'Copying...';
      const un = isoState.on(() => { if (isoState.progress >= 0) status.textContent = `Copying... ${Math.round(isoState.progress * 100)}%`; });
      try { await keepCopy(file); status.textContent = 'Saved. Next time the disc loads by itself.'; setTimeout(close, 1500); } catch (e) { status.textContent = e.message; yes.hidden = true; no.disabled = false; no.textContent = 'Close'; }
      un();
    });
    no.addEventListener('click', close);
    const back = h('div', { class: 'modal-back', id: 'iso-keep-dlg' }, h('div', { class: 'plate modal', role: 'dialog', 'aria-modal': 'true' }, h('div', { class: 'plate-in' },
      h('h2', null, 'Remember this disc?'),
      h('p', null, `Your browser cannot remember a file by itself. You can keep a copy of the whole disc image (${(file.size / 1048576).toFixed(0)} MB) in this site's private browser storage, so you do not have to pick it again.`),
      h('ul', null, h('li', null, 'The copy stays in your browser. Nothing is uploaded.'), h('li', null, 'It uses that much storage on this device. Settings > Forget saved disc removes it.')),
      status, h('div', { class: 'modal-btns' }, yes, no))));
    trap(back); document.body.append(back); yes.focus();
  };
  // a dialog keeps the Tab key inside itself
  const trap = (back) => back.addEventListener('keydown', (e) => { if (e.key !== 'Tab') return; const f = [...back.querySelectorAll('button:not([disabled]):not([hidden])')]; if (!f.length) return; const i = f.indexOf(document.activeElement); e.preventDefault(); f[e.shiftKey ? (i <= 0 ? f.length - 1 : i - 1) : (i + 1) % f.length].focus(); });
  const HELP_KEY = 'dissidia-spectator-isohelp';
  const helpSeen = () => { try { return localStorage.getItem(HELP_KEY) === '1'; } catch (e) { return false; } };
  const isoHelp = () => {
    const prev = document.activeElement;
    const close = () => { back.remove(); removeEventListener('keydown', esc); try { localStorage.setItem(HELP_KEY, '1'); } catch (e) { /* private mode */ } if (prev && prev.focus) prev.focus(); };
    const esc = (e) => { if (e.key === 'Escape') close(); };
    const go = h('button', { class: 'btn primary', type: 'button', id: 'iso-choose' }, 'Choose file');
    const no = h('button', { class: 'btn', type: 'button', id: 'iso-notnow' }, 'Not now');
    go.addEventListener('click', () => { close(); choose(); }); no.addEventListener('click', close);
    const back = h('div', { class: 'modal-back', id: 'iso-help' }, h('div', { class: 'plate modal', role: 'dialog', 'aria-modal': 'true', 'aria-labelledby': 'iso-help-t' },
      h('div', { class: 'plate-in' },
        h('h2', { id: 'iso-help-t' }, 'Real characters (optional)'),
        h('p', null, 'Load your own Dissidia 012 disc image to see the real characters and models instead of stand-in figures, and to hear the game\'s own sound effects, voices and music (without a disc the viewer plays original sounds).'),
        h('ul', null,
          h('li', null, 'It stays in your browser. Nothing is uploaded. The disc is remembered in this browser so you do not need to pick it again (Settings can forget it).'),
          h('li', null, 'Pick an uncompressed .iso file (a .cso compressed image is not supported).'),
          h('li', null, 'On phones, pick the file from your phone storage.'),
          h('li', null, 'You can skip this: matches play fine with stand-ins.')),
        h('div', { class: 'modal-btns' }, go, no))));
    back.addEventListener('click', (e) => { if (e.target === back) close(); });
    trap(back); addEventListener('keydown', esc); document.body.append(back); go.focus();
  };
  isoBtn.addEventListener('click', () => {
    const touch = matchMedia('(pointer: coarse)').matches;
    if (!isoState.ready && !isoState.busy && (touch || !helpSeen())) isoHelp(); else choose();
  });
  const savedBtn = h('button', { class: 'btn small primary', type: 'button', id: 'iso-saved', hidden: true }, h('span', { html: icon.file }), h('span', { class: 'lbl' }, 'Use saved disc'));
  savedBtn.addEventListener('click', async () => { try { await useSavedDisc(); } catch (e) { alert(e.message); } });
  const forget = h('button', { class: 'btn small', type: 'button', id: 'iso-forget', hidden: true }, 'Forget saved disc');
  forget.addEventListener('click', () => forgetDisc());
  const refreshSaved = () => { savedBtn.hidden = !(isoState.saved && !isoState.ready); if (!savedBtn.hidden) savedBtn.title = 'Use your saved disc (' + isoState.saved.name + ')'; forget.hidden = !(isoState.via || isoState.saved || isoState.extractBytes); forget.textContent = isoState.extractBytes ? `Forget saved disc (${(isoState.extractBytes / 1048576).toFixed(0)} MB)` : 'Forget saved disc'; };
  isoState.on(refreshIso); isoState.on(refreshSaved); refreshIso(); refreshSaved();
  const sel = (key, opts) => { const s = h('select', { 'aria-label': key }, opts.map(([v, l]) => h('option', { value: v }, l))); s.value = settings()[key]; s.addEventListener('change', () => set({ [key]: s.value })); return s; };
  const gearTools = h('div', { class: 'gear-tools' });   // narrow screens: the header's buttons, with their names
  const gear = h('div', { class: 'plate settings', hidden: true, role: 'dialog', 'aria-label': 'Settings' },
    h('div', { class: 'plate-in' }, gearTools,
      h('h3', null, 'Picture'),
      h('label', { class: 'field' }, h('span', null, 'Viewer'), sel('renderer', [['auto', 'Automatic (3D if available)'], ['3d', '3D'], ['2d', '2D top-down']])),
      h('label', { class: 'field' }, h('span', null, 'Effects'), sel('fx', [['full', 'Full'], ['calm', 'Calm (no shake / slow-mo / particles)'], ['off', 'Off']])),
      h('label', { class: 'field', title: 'Full: the real stage from your own disc. Reduced: the same stage with fewer things (no added glow, fewer see-through parts, no moving surfaces, far scenery trimmed). Simple: the generated stage, nothing from the disc is drawn (fastest). Changes apply at once, in 3D and 2D.' }, h('span', null, 'Stage detail'), sel('stageDetail', [['full', 'Full (your disc)'], ['lite', 'Reduced (faster)'], ['simple', 'Simple (generated, fastest)']])),
      h('label', { class: 'field', title: 'Auto lowers the resolution and effects when the picture stutters and raises them again when it is smooth. High is the full look. Low is the lightest.' }, h('span', null, 'Performance'), sel('quality', [['auto', 'Auto'], ['high', 'High'], ['low', 'Low']])),
      h('label', { class: 'field' }, h('span', null, 'Live delay'), sel('delay', [['0.25', '0.25 s (lowest)'], ['0.4', '0.4 s'], ['0.8', '0.8 s (smoothest)']])),
      h('h3', null, 'Sound'),
      ...audioSettingsRows(),
      h('h3', null, 'Site'),
      notifyState() === 'default' ? h('button', { class: 'btn small', type: 'button', id: 'notify-me', onclick: async (e) => { await askNotify(); e.target.remove(); } }, 'Notify me when a match starts') : null,
      forget,
      h('label', { class: 'field', title: 'Anonymous counts of which pages are opened and how fast they load: no cookies, no names, no address stored. Off when your browser asks sites not to track you.' },
        h('span', null, 'Usage statistics'), (() => { const c = h('select', { 'aria-label': 'analytics' }, h('option', { value: 'on' }, 'Share anonymous counts'), h('option', { value: 'off' }, 'Off'));
          c.value = analyticsOff() ? 'off' : 'on'; c.addEventListener('change', () => setAnalyticsOff(c.value === 'off')); return c; })()),
      isoSupported() ? null : h('small', { style: { color: 'var(--dim)' } }, 'Your browser reads the ISO through a file input.')));
  gear.querySelector('select[aria-label=delay]').addEventListener('change', (e) => set({ delay: +e.target.value }));
  const gearBtn = h('button', { class: 'btn small', type: 'button', 'aria-expanded': 'false', 'aria-label': 'Settings' }, h('span', { html: icon.gear }), h('span', { class: 'lbl' }, 'Settings'));
  // more settings below the fold of the panel: its lower edge fades until the end is reached
  const gearIn = gear.firstChild, more = () => gear.classList.toggle('more', gearIn.scrollTop + gearIn.clientHeight < gearIn.scrollHeight - 4);
  gearIn.addEventListener('scroll', more, { passive: true }); addEventListener('resize', more);
  gearBtn.addEventListener('click', () => { gear.hidden = !gear.hidden; gearBtn.setAttribute('aria-expanded', String(!gear.hidden)); more(); });
  addEventListener('keydown', (e) => { if (e.key === 'Escape') { gear.hidden = true; gearBtn.setAttribute('aria-expanded', 'false'); } });
  // a press anywhere outside the panel (and its button) closes it; so does leaving the page
  const closeGear = () => { if (!gear.hidden) { gear.hidden = true; gearBtn.setAttribute('aria-expanded', 'false'); } };
  document.addEventListener('pointerdown', (e) => { if (!gear.hidden && !gear.contains(e.target) && !gearBtn.contains(e.target)) closeGear(); }, true);
  addEventListener('hashchange', closeGear);
  const toolBtns = [bellButton(), savedBtn, isoBtn];   // (a saved replay file is opened from the Battles page: common.js openReplayBtn)
  const tools = h('div', { class: 'tools' }, gearBtn);
  const header = h('header', { class: 'top' }, h('div', { class: 'top-in' },
    h('a', { class: 'logo', href: '/', 'aria-label': 'Dissidia 012 home page' }, h('span', { html: logoSvg }), h('span', null, h('b', null, 'DISSIDIA'), h('small', null, 'SPECTATOR'))),
    nav, h('span', { class: 'top-sp' }),
    tools, fileIn), gear);
  const narrow = matchMedia('(max-width: 900px)'), place = () => { gearTools.append(...toolBtns); if (!narrow.matches) tools.prepend(savedBtn, isoBtn); };   // (a phone keeps only the settings button)
  narrow.addEventListener('change', place); place();
  const main = h('main', { id: 'main', tabindex: '-1' });
  const foot = h('footer', { class: 'foot' }, 'Fan-made viewer \u00b7 ', h('a', { href: audioUrl('CREDITS.txt'), target: '_blank', rel: 'noopener' }, 'Credits'), ' \u00b7 ', h('a', { href: '#/debug', class: 'foot-dbg', title: 'Developer tools' }, 'debug'));
  // s7: no disc loaded = reduced experience: a slim banner under the header (never over a match). Shown only after the saved disc had its chance to load; hidden the moment a disc is ready.
  const BAN_NEVER = 'dissidia-isobanner-never', BAN_SESSION = 'dissidia-isobanner-hide';
  const banHidden = () => { try { return localStorage.getItem(BAN_NEVER) === '1' || sessionStorage.getItem(BAN_SESSION) === '1'; } catch (e) { return false; } };
  // same banner as the homepage's (deploy/homepage): one line, gold heading, gold load button, plain "Not now" (hides it for this browser session)
  const never = { checked: false };   // an earlier "Don't show again" (BAN_NEVER) is still honoured
  const banLoad = h('button', { class: 'ib-btn', type: 'button', id: 'iso-banner-load' }, 'Load your disc');
  const banNo = h('button', { class: 'ib-btn no', type: 'button', id: 'iso-banner-no' }, 'Not now');
  const banner = h('div', { class: 'iso-banner', id: 'iso-banner', role: 'region', 'aria-label': 'Game disc', hidden: true },
    h('div', { class: 'iso-banner-in' },
      h('p', null, h('b', null, 'Have the game? '), h('span', { class: 'ib-long' }, 'Load your Dissidia 012 ISO to see the real characters, stages, sounds and music. It is read in this browser only, never uploaded.'), h('span', { class: 'ib-short' }, 'Have the game? It is never uploaded.')),
      banLoad, banNo));
  // no disc known in this browser: nothing to wait for, the banner is there from the first paint. When it comes or goes later, the page slides instead of jumping.
  const refreshBanner = () => { const hide = !((isoState.restored || !discKnown()) && !isoState.ready && !isoState.busy && !banHidden()); if (hide !== banner.hidden) flip([main, foot], () => { banner.hidden = hide; }); tools.classList.toggle('ban', !hide); };   // (while the banner asks for the disc, the header's button does not ask too)
  banLoad.addEventListener('click', () => isoHelp());
  banNo.addEventListener('click', () => { try { if (never.checked) localStorage.setItem(BAN_NEVER, '1'); else sessionStorage.setItem(BAN_SESSION, '1'); } catch (e) { /* private mode */ } refreshBanner(); });
  isoState.on(refreshBanner); refreshBanner();
  // saving the disc data takes a while and phones show only icons in the header: say what is going on, when it is safe to leave, and what failed
  const saveText = h('span'), savePick = h('button', { class: 'btn small primary', type: 'button', id: 'iso-save-pick', onclick: () => choose() }, 'Pick ISO');
  const saveShut = h('button', { class: 'btn small', type: 'button', id: 'iso-save-close' }, 'Close');
  const saveBar = h('div', { class: 'iso-save', id: 'iso-save', role: 'status', hidden: true }, saveText, savePick, saveShut);
  let saving = false, doneUntil = 0, shut = '';
  const refreshSave = () => {
    const busy = isoState.progress >= 0;
    if (saving && !busy && !isoState.error) { doneUntil = Date.now() + 6000; setTimeout(refreshSave, 6100); }
    saving = busy;
    const text = busy ? `Saving disc data ${Math.round(isoState.progress * 100)}%. Keep this page open until it finishes.`
      : isoState.error ? `Disc data problem: ${isoState.error}`
      : isoState.partial ? 'The disc data was only partly saved. Pick your ISO again to finish.'
      : Date.now() < doneUntil ? 'Disc data saved. It loads by itself next time.' : '';
    if (saveText.textContent !== text) saveText.textContent = text;
    saveBar.hidden = !text || text === shut; savePick.hidden = busy || !isoState.partial; saveShut.hidden = busy;
  };
  saveShut.addEventListener('click', () => { shut = saveText.textContent; refreshSave(); });
  addEventListener('beforeunload', (e) => { if (isoState.progress >= 0) { e.preventDefault(); e.returnValue = ''; } });
  isoState.on(refreshSave); refreshSave();
  // (the page's addresses are #/..., so the link must not change the address: it only moves the focus)
  root.append(h('a', { class: 'skip', href: '#main', onclick: (e) => { e.preventDefault(); main.focus(); } }, 'Skip to content'), header, banner, main, foot, saveBar);
  const mark = () => { const hash = location.hash || '#/'; nav.querySelectorAll('a').forEach((a, i) => { if (links[i][2].test(hash)) a.setAttribute('aria-current', 'page'); else a.removeAttribute('aria-current'); }); };
  return { main, mark };
}
