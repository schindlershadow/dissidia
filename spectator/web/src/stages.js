// ONE source of truth for stage ids: the names (from the game's own text: the stage list of mess_pk_chara_select, e.g. "Crystal World", "Edge of Madness") and the map file each id loads
// from the disc (map/<name>.gmo, found by running the game on each stage and logging the PACKAGE.BIN reads: docs/spectator.md, Spectator-5). public/stages/*.json carry no names.
export const STAGES = {
  0: 'Old Chaos Shrine', 1: 'Pandaemonium', 2: 'Pandaemonium (Alt.)', 3: 'World of Darkness', 4: 'Lunar Subterrane', 5: 'The Rift', 6: "Kefka's Tower",
  7: "Planet's Core", 8: "Ultimecia's Castle", 9: 'Crystal World', 10: "Dream's End", 11: 'Edge of Madness', 12: "Order's Sanctuary",
  15: 'Empyreal Paradox', 16: 'Sky Fortress Bahamut', 17: "Orphan's Cradle", 18: 'Phantom Train', 19: 'M.S. Prima Vista', 20: 'Crystal Tower', 21: 'Pandaemonium - Top Floor',
};
/** stage id -> map file. Verified by running the game on every round-dialog list index 0-34 (4 Dec): ids 0, 1, 3-10, 12, 15-21 from the 18 normal entries; id 11 (org00 = Edge of Madness) from the
 *  Omega entry 31 ("Edge of Madness (Omega)"); id 2 (two05, the second Pandaemonium map) is no list entry but real matches use it (stored match 3: the fighters stand on its floor, probably Random).
 *  Ids 13 and 14 come out of NO list entry and have no arena on the disc (the only unaccounted maps, org90 = a sky-only model and zzrrff = not a model, have no floor): UNUSED_STAGE_IDS keep the generated arena. */
export const STAGE_MAP = { 0: 'one00', 1: 'two00', 2: 'two05', 3: 'thr00', 4: 'for00', 5: 'fiv00', 6: 'six00', 7: 'sev00', 8: 'eht00', 9: 'nin00', 10: 'ten00', 11: 'org00', 12: 'org50', 15: 'ele00', 16: 'twe00', 17: 'thn00', 18: 'vsi00', 19: 'vni00', 20: 'vth00', 21: 'vtw00' };
/** ids the game never sent in any measurement and that have no arena file (see above): the viewer keeps the generated arena and the name 'Stage N' */
export const UNUSED_STAGE_IDS = [13, 14];
export const stageName = (id) => STAGES[id] || 'Stage ' + id;
