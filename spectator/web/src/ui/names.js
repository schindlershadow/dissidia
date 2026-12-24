import { h } from './dom.js';
import { playerIcon } from '../art.js';

/** a name with the player's friend-card icon in front of it */
export const named = (p) => [playerIcon(p.icon), p.name, p.tag ? h('small', { class: 'pr-tag', title: 'Another player has the same name' }, ` id ${p.tag}`) : null].filter(Boolean);
