import { h } from './dom.js';
import { Session } from '../session.js';
import { subscribeLive, getMatch } from '../protocol.js';
import { MatchView } from './matchview.js';
import { settings } from '../settings.js';
import { memory } from '../memory.js';
import { emptyState } from './common.js';

/** Watching a live match: WebSocket frames feed the session; a short jitter buffer keeps motion smooth. */
export function livePage(root, id) {
  document.title = 'Live match - Dissidia 012 Spectator';
  let view = null, session = null, stop = null, dead = false;
  root.append(h('div', { class: 'notice', style: { position: 'static', transform: 'none', margin: '60px 0' } }, h('b', null, 'Connecting'), h('small', null, 'joining the match')));
  stop = subscribeLive(id, (m) => {
    if (dead) return;
    if (m.type === 'info') {
      if (view) return;   // reconnect: keep the running view
      root.replaceChildren();
      session = new Session(m.match, { live: true, delay: settings().delay });
      view = new MatchView(root, { match: m.match, session, mode: 'live' });
      document.title = `${m.match.fighters.map((f) => f.name || '').filter(Boolean).slice(0, 2).join(' vs ') || 'Live match'} - Dissidia 012 Spectator`;
    } else if (m.type === 'frame' && session) session.push(m.frame);
    else if (m.type === 'end' && session) { session.endSeen = true; view.match.result = m.result; }
    else if (m.type === 'status' && m.state === 'reconnecting' && view) view.stage.dataset.conn = 'reconnecting';
    else if (m.type === 'status' && m.state === 'open' && view) delete view.stage.dataset.conn;
  });
  const to = setTimeout(() => { if (!view && !dead) root.replaceChildren(emptyState('Match not found', 'It may have ended. Look in the history for its replay.')); }, 8000);
  return () => { dead = true; clearTimeout(to); stop && stop(); view && view.dispose(); };
}

export function filePage(root) {
  const f = memory.file;
  if (!f) { root.append(emptyState('No replay loaded', 'Use "Open replay" in the header to choose a saved replay file.')); return; }
  document.title = `${f.name} - Dissidia 012 Spectator`;
  const session = new Session(f.match); session.load(f.frames);
  const view = new MatchView(root, { match: f.match, session, mode: 'replay' });
  return () => view.dispose();
}

export { getMatch };
