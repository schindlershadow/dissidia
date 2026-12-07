// A mod character (an id past the retail table): shown by the name the game sent, also after a saved replay is read back; without a name never as a bare number.   node tests/checks_modchar.mjs
import { fromWireMatch, charName } from '../src/protocol.js';
let bad = 0; const ok = (c, m) => { console.log((c ? 'ok   ' : 'FAIL ') + m); if (!c) bad++; };
ok(charName(35) === 'Modded fighter' && charName(0) === 'Unknown fighter' && charName(13) === 'Cloud', 'fallback names');
const m = fromWireMatch({ id: 1, mode: 0, fighters: [{ fid: 0, char: 34, char_name: 'Donald' }, { fid: 1, char: 13, char_name: '' }] });
ok(charName(m.fighters[0].charId) === 'Donald' && charName(m.fighters[1].charId) === 'Cloud', 'the sent name is used for the mod character only');
process.exit(bad ? 1 : 0);
