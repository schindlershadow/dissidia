import { h } from './dom.js';
import { Session } from '../session.js';
import { finishBurst } from '../fx/burstfinish.js';
import { subscribeLive, getMatch, liveState } from '../protocol.js';
import { buildEnd } from './endscreen.js';
import { MatchView } from './matchview.js';
import { settings } from '../settings.js';
import { memory } from '../memory.js';
import { emptyState, openReplayBtn } from './common.js';

/** Watching a live match: WebSocket frames feed the session; a short jitter buffer keeps motion smooth.
 *  Never an endless spinner: no match after ~10 s asks the server what became of the id (finished / ended unsaved / unknown / unreachable). */
export function livePage(root, id) {
  document.title = 'Live match - Dissidia 012 Spectator';
  let view = null, session = null, stop = null, dead = false, to = 0, pollIv = 0, endTimer = 0;
  const show = (...kids) => { if (!dead && !view) root.replaceChildren(...kids); };
  const connecting = () => h('div', { class: 'notice', id: 'connecting', style: { position: 'static', transform: 'none', margin: '60px 0' } }, h('b', null, 'Connecting'), h('small', null, 'joining the match'));
  const retryBtn = () => h('button', { class: 'btn primary', id: 'retry', type: 'button', onclick: () => { start(); } }, 'Retry');
  const resolve = async (known) => {
    if (dead || view) return;
    try {
      const st = known || await liveState(id); if (dead || view) return;
      if (st.state === 'finished' && st.match) {
        stop && stop(); stop = null;
        const m = st.match; document.title = 'Finished match - Dissidia 012 Spectator';
        const sec = h('section', { class: 'stage-wrap finished' }); sec.append(buildEnd(m, m.result, { finished: true, replayHref: '#/match/' + encodeURIComponent(st.id), noResult: !m.result }));
        sec.firstChild.style.position = 'static'; sec.firstChild.style.minHeight = '60vh'; show(h('div', { class: 'page-head' }, h('div', null, h('h1', null, 'This match has finished'))), sec); return;
      }
      if (st.state === 'ended') { stop && stop(); stop = null; show(h('div', { id: 'ended-unsaved' }, emptyState('This match has ended', "It wasn't saved (too short, or deleted)."), h('p', null, h('a', { class: 'btn', href: '#/' }, 'Front page'), ' ', h('a', { class: 'btn', href: '#/history' }, 'All battles')))); return; }
      if (st.state === 'unknown') { stop && stop(); stop = null; show(h('div', { id: 'not-found' }, emptyState('Match not found', 'Check the link, or look in the list of battles.'), h('p', null, h('a', { class: 'btn', href: '#/' }, 'Front page')))); return; }
      show(connecting()); clearTimeout(to); to = setTimeout(resolve, 4000);              // it is live but the stream has not arrived yet: look again shortly
    } catch (e) { stop && stop(); stop = null; show(h('div', { id: 'conn-error' }, emptyState('Cannot reach the server', e.message || 'Connection failed.'), h('p', null, retryBtn()))); }
  };
  const start = () => {
    clearTimeout(to); stop && stop(); show(connecting());
    let lost = 0;
    const live = (m) => {
      if (dead) return;
      if (m.type === 'info') {
        lost = 0;
        if (view) { if (session.grow(m.match)) view.grow(); return; }   // a reserve joined, or a reconnect: keep the running view
        clearTimeout(to);
        root.replaceChildren();
        session = new Session(m.match, { live: true, delay: settings().delay });
        view = new MatchView(root, { match: m.match, session, mode: 'live' });
        document.title = `${m.match.fighters.map((f) => f.name || '').filter(Boolean).slice(0, 2).join(' vs ') || 'Live match'} - Dissidia 012 Spectator`;
      } else if (m.type === 'frame' && session) session.push(m.frame);
      else if (m.type === 'end' && session) {
        session.endSeen = true; view.gotResult(m.result, !m.result || (m.result.winner < 0 && !(m.result.stats && m.result.stats.length)));
        if (stop) { stop(); stop = null; }                              // the match is over: no reconnect loop
        endTimer = setTimeout(() => view && view.showEnd(), 3000);        // the end screen even if the clock never reaches the last frame
        let tries = 0; pollIv = setInterval(async () => {                // once the server has stored it, "Watch replay" opens the stored match
          if (dead || ++tries > 40) return clearInterval(pollIv);
          try { const st = await liveState(id); if (st.state === 'finished') { view.storedId = st.id; clearInterval(pollIv); const b = root.querySelector('#end-replay'); if (b && b.tagName === 'BUTTON') { const a = h('a', { class: 'btn primary', id: 'end-replay', href: '#/match/' + encodeURIComponent(st.id) }, 'Watch replay'); b.replaceWith(a); } } } catch (e) { /* retry */ }
        }, 1500);
      } else if (m.type === 'gone' && view) {   // the end was missed while the connection was down (or the server restarted: then the match comes back)
        const n = ++lost;
        liveState(id).then((st) => { if (stop && lost === n && (st.state === 'finished' || st.state === 'ended' || n >= 10)) live({ type: 'end', result: st.match ? st.match.result : null }); }).catch(() => {});
      } else if (m.type === 'status' && m.state === 'reconnecting' && view) view.stage.dataset.conn = 'reconnecting';
      else if (m.type === 'status' && m.state === 'open' && view) delete view.stage.dataset.conn;
    };
    stop = subscribeLive(id, live);
    to = setTimeout(resolve, 10000);
    // a link to a battle that is over, or that never was, is answered at once and not after the wait for its stream
    liveState(id).then((st) => { if (!dead && !view && st.state !== 'live') { clearTimeout(to); resolve(st); } }).catch(() => {});
  };
  start();
  return () => { dead = true; clearTimeout(to); clearTimeout(endTimer); clearInterval(pollIv); stop && stop(); view && view.dispose(); };
}

export function filePage(root) {
  const f = memory.file;
  if (!f) { root.append(emptyState('No replay loaded', 'Choose a replay file that you saved from a battle on this site.'), h('p', { class: 'after-empty' }, openReplayBtn('btn primary'), ' ', h('a', { class: 'btn', href: '#/history' }, 'All battles'))); return; }
  document.title = `${f.name} - Dissidia 012 Spectator`;
  let view = null, dead = false;
  finishBurst(f.match, f.frames).catch(() => f.frames).then((frames) => {
    if (dead) return; const session = new Session(f.match); session.load(frames);
    view = new MatchView(root, { match: f.match, session, mode: 'replay' });
  });
  return () => { dead = true; view && view.dispose(); };
}

export { getMatch };
