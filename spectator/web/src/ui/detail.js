import { h, fmtNum, fmtClock } from './dom.js';
import { getReplay, charName } from '../protocol.js';
import { Session } from '../session.js';
import { finishBurst } from '../fx/burstfinish.js';
import { MatchView } from './matchview.js';
import { emptyState, spinner } from './common.js';

/** Match detail page = replay player. */
export function detailPage(root, id) {
  document.title = 'Replay - Dissidia 012 Spectator';
  root.append(h('a', { class: 'btn small', href: '#/history', style: { marginBottom: '14px' } }, 'History'), h('div', { id: 'det' }, spinner('Loading replay')));
  let view = null, dead = false;
  getReplay(id).then(async ({ match, frames }) => { frames = await finishBurst(match, frames).catch(() => frames);
    if (dead) return;
    const holder = root.querySelector('#det'); holder.replaceChildren();
    const session = new Session(match); session.load(frames);
    view = new MatchView(holder, { match, session, mode: 'replay' });
    document.title = `${match.fighters.slice(0, 2).map((f) => charName(f.charId)).join(' vs ')} - Replay - Dissidia 012 Spectator`;
    session.paused = false;
  }).catch((e) => { if (!dead) root.querySelector('#det').replaceChildren(emptyState('Replay not available', e.message)); });
  return () => { dead = true; view && view.dispose(); };
}
