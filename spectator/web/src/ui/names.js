import { h } from './dom.js';
import { playerIcon, artOn } from '../art.js';

/** a name with the player's friend-card icon in front of it. With a disc every name gets that place (a crystal with the initial where the player has no icon), so the names of a list line up.
 *  `among` = the players listed together: the id tag is shown only where two of them share the name (not given: always) */
export const named = (p, among) => [playerIcon(p.icon) || (artOn() ? h('span', { class: 'picon pi-none', 'aria-hidden': 'true' }, ([...(p.name || '').trim()][0] || '?').toUpperCase()) : null), p.name,
  p.tag && (!among || among.some((q) => q.id !== p.id && q.name === p.name)) ? h('small', { class: 'pr-tag', title: 'Another player has the same name' }, ` id ${p.tag}`) : null].filter(Boolean);
/** class for a player's rank colour: gold, silver, bronze for ranks 1 to 3, nothing (neutral) for any other or no rank */
export const rankCls = (p) => (p && p.rank >= 1 && p.rank <= 3 ? ' rk' + p.rank : '');
