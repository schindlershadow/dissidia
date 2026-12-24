import { h, icon } from './dom.js';
import { getReplay, charName } from '../protocol.js';
import { Session } from '../session.js';
import { finishBurst } from '../fx/burstfinish.js';
import { MatchView } from './matchview.js';
import { emptyState, spinner } from './common.js';

/** Match detail page = replay player. */
export function detailPage(root, id) {
  document.title = 'Replay - Dissidia 012 Spectator';
  const back = h('a', { class: 'btn small', href: '#/history', 'aria-label': 'All battles' }, h('span', { html: icon.back }), h('span', { class: 'bk' }, 'Battles'));
  root.append(back, h('div', { id: 'det' }, spinner('Loading replay', 'stage')));
  let view = null, dead = false;
  getReplay(id).then(async ({ match, frames }) => { frames = await finishBurst(match, frames).catch(() => frames);
    if (dead) return;
    const holder = root.querySelector('#det'); holder.replaceChildren();
    const session = new Session(match); session.load(frames);
    view = new MatchView(holder, { match, session, mode: 'replay', stored: true });
    view.title.prepend(back);   // one line: the way back, the battle, who fought
    document.title = `${match.fighters.slice(0, 2).map((f) => charName(f.charId)).join(' vs ')} - Replay - Dissidia 012 Spectator`;
    session.paused = false;
  }).catch((e) => { if (!dead) root.querySelector('#det').replaceChildren(e.status === 404 ? emptyState('This replay is gone', 'It was deleted, or never saved: very short battles are not kept.') : emptyState('The replay did not load', e.message)); });
  return () => { dead = true; view && view.dispose(); };
}
