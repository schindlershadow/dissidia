// A mod character (an id past the retail table): shown by the name the game sent, also after a saved replay is read back; without a name never as a bare number.   node tests/checks_modchar.mjs
import * as P from '../src/protocol.js';
const { fromWireMatch, charName } = P;
let bad = 0; const ok = (c, m) => { console.log((c ? 'ok   ' : 'FAIL ') + m); if (!c) bad++; };
ok(charName(35) === 'Modded fighter' && charName(0) === 'Unknown fighter' && charName(13) === 'Cloud', 'fallback names');
const m = fromWireMatch({ id: 1, mode: 0, fighters: [{ fid: 0, char: 34, char_name: 'Donald' }, { fid: 1, char: 13, char_name: '' }] });
ok(charName(m.fighters[0].charId) === 'Donald' && charName(m.fighters[1].charId) === 'Cloud', 'the sent name is used for the mod character only');
// another install gave the same id to another character: each match shows its own, and where only the id is known there is no name to show
const n = fromWireMatch({ id: 2, mode: 0, fighters: [{ fid: 0, char: 34, char_name: 'Goofy' }, { fid: 1, char: 13 }] });
ok(charName(34) === 'Modded fighter', 'an id with two names is not given either');
ok(P.fighterName && P.fighterName(m.fighters[0]) === 'Donald' && P.fighterName(n.fighters[0]) === 'Goofy' && P.fighterName(n.fighters[1]) === 'Cloud', 'a fighter in a list has the name of his own match');
if (P.nameScope) {
  const closeM = P.nameScope(m); ok(charName(34) === 'Donald', 'an open match page: its own names');
  const closeN = P.nameScope(n); closeM(); ok(charName(34) === 'Goofy', 'the next page opens before the last one closes');
  closeN(); ok(charName(34) === 'Modded fighter', 'closed');
}
process.exit(bad ? 1 : 0);
