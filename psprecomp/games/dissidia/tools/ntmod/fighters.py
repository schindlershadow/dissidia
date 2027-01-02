"""NT fighters 012 has not, as added fighters (tools/nt_fighter.py): what NT's files do not say. Not in cast.CAST: the installer would offer them in the
place of a retail fighter.

like: (code, charId) of the 012 fighter whose rig and common moves it starts from. moves: {012 command: (ability, name, help, NT combo[, extra ability fields])};
an ability 012's fighter has not needs `copy`, its command is made. warp: (ground, air) NT combos of the skill on L + R with uses, seconds a use, uses at the start.
aimed: projectiles the player throws with the stick (not those of a command that is itself given with the stick away from the foe).
gear: the kinds of equipment he can wear (GEAR).
floor: clips of moves from the floor that end in a fall in NT; 012 leaves him on the floor, so they end with a landing. own: moves NT has not. box: the number of his game and the colours (edge, middle, ends) of the plate behind the names of his HP attacks, which its fighters share: 1-13 are 012's own, 14 FFXIV, 15 FFXV (the blue plate
of its screens), 16 FFXVI, 17 Type-0, 18 Tactics, up to 62. weapons: {NT's weapon number: 012's part}. faces: {NT's expression (1 attack, 2 damage, 3 guard): (eye, mouth) pattern number of
the 012 rig}; the recipe's `patterns` says what a pattern shows whose name does not. armiger: HP percent of the second set of attacks.
looks: his outfits when they are not LOOKS. ring: the arms round him, and the burst of them (armring, crystal, burst). box with the code of a 012 fighter instead of colours: that one's plate. hold: {clip that waits: the most ticks he can hold the button}, longer than NT's.
companion: the pet that fights beside him (companion.py); rush: NT's actions, floor and air, of the attack she makes from where she waits. without: projectiles left out with all links to them. raise: {projectile: metres it begins higher}. not_steps: NT actions left out of their strings. at_foe: his straight shots go up and down at the foe as well, and so do these {projectile: metres above the foe's middle}. goes_on: clips whose blow starts the next step when it lands (NT's HP attacks of two steps).
form: his second form (docs/roster.md "Forms"): key, names, drain (formdrain=), the bones shown / hidden in it, motions {012's script: (a free one, his clip of this form)}, ends: clips that take him out of it. An ability's `forms`: 1 the first has it, 2 the second"""
from . import build, cast

# the kinds of equipment of 012 (system.bin 'item' +13; roster.txt gear=)
GEAR = {'sword': 0, 'dagger': 1, 'greatsword': 2, 'katana': 3, 'spear': 4, 'axe': 5, 'rod': 6, 'staff': 7, 'thrown': 8, 'fist': 9, 'instrument': 10, 'gun': 26, 'pole': 27,
        'parrying': 11, 'shield': 12, 'bangle': 13, 'gauntlet': 14, 'heavy shield': 28, 'hat': 15, 'hairpin': 16, 'helm': 17, 'ribbon': 18, 'headband': 29,
        'clothing': 19, 'robe': 20, 'light armour': 21, 'heavy armour': 22, 'chest plate': 30}

NOCTIS = {
    **build.NT_RIG, 'name': 'Noctis', 'package': 'character/p_fit100_1p1c/p_fit100_1p1c.gmpk', 'g1m': {'skeleton': 0, 'body': 1, 'extra': [2]},
    'grip': {'fingers': [0, 55, 35], 'thumb': [0, 25],                   # (half of the thumb's turn to 012's place taken back: laid along the fingers it had a notch at its root)
             'adjust': {'RightHand': {'thumb': [-8, 14, 8, 0]}, 'LeftHand': {'thumb': [-8, -14, -8, 0]}}}, 'double_sided': [22, 23, 24, 25], 'drop': [5, 18, 20, 26, 27, 28, 29, 100, 200],
    'hair': {'texture': 26, 'tint': [0.075, 0.080, 0.095]}, 'cards': {25: [0.075, 0.080, 0.095]},     # NT's are near black (0.16 0.17 0.21 came out grey violet)
    'tex_gain': {0: 3.4}, 'black': {0: [0.96, 0.99, 1.06]},              # the clothes: 14 of 255 in game, 63 in NT's own picture; as Kain's undersuit, but his are black, not brown
    'straight': [{'part': k, 'down': 12} for k in (9, 10, 11, 12)],      # the belt's straps
    'pin': {**{k: {'hip': 0.5, '%s_femur' % s: 0.5} for k, s in ((9, 'l'), (10, 'l'), (11, 'r'), (12, 'r'))}, **{k: {'l_tibia': 1.0} for k in (13, 14, 15)}, **{k: {'chest': 1.0} for k in (31, 32)}},
    'face': {'texture': 21, 'part': 4, 'keep': []}, 'lashes': [21],
    'lids': {'caps': [17, 19], 'line': 0.6, 'ink': 0.35, 'lift': 0.9}, 'tags': {}, 'rebind': {}, 'cape': None, 'tex': 4096, 'skin': 'nt',
    'coat': {'parts': (8, 30), 'top': 1.10}, 'apart': (0,),              # the coat and the shirt under it are one part
    'tuck': ({'parts': (0,), 'between': (0.3, 1.50), 'under': (0, 8, 30)},     # shirt and trousers under the coat
             {'parts': (4,), 'between': (0.3, 1.90), 'under': (0,), 'by': 0.01, 'reach': 0.05, 'top': 9., 'follow': True}),      # his chest under the collar
    'scene_events': {1100: (('10000',), ('30000',))},
    'unused': ('pad',),                                                  # Bartz's shoulder pad: it swings
    'patterns': {'EX000': 'EYE_PAIN', 'EX010': 'LIP_PAIN', 'LIP_SMILE': 'LIP_OPEN'},      # what Bartz's own moves use them for: 3 and 6 when he is hurt, 7 when he shouts
    'weapons': {'one_sheet': True, 'items': {k: 'item/w_fit100_%s.gmpk' % n for k, n in (('sword', '00'), ('great', '01'), ('lance', '02'), ('dagger', '03'), ('dagger_l', '04'))},
                'slots': [('hold', part, item, hand, None, 0.0097) for part, item, hand in (
                    ('wep7', 'sword', 'r_wep'), ('wep0', 'great', 'r_wep'), ('wep1', 'lance', 'r_wep'), ('wep5', 'dagger', 'r_wep'), ('wep14', 'dagger_l', 'l_wep'))]
                + [('empty', 'wep%d' % i) for i in (6, 2, 3, 4, 10, 11, 12, 13, 15, 16, 17, 18)]}}


def royal_arms(warp, blows, last):
    """Noctis' EX Mode attack, made here (NT has no EX Mode), after the Armiger of FFXV: he calls the arms, warps to STOP m from the foe at tick `warp` (WAY m at most) and lands; then he cuts
    with the sword while the arms that circle him go through the foe one after another, each twice with a high circle between (roster.txt `ringstrike=`), from the first of the ticks `blows` to
    `last`, the blow of the greatsword. His own cuts land at 72, 102, 132 and 168: the splice below is made for those ticks.
    It hits hard, so it is hard to land: 32 ticks from his arrival to the first blow; the hits stay at the place he warped for, as wide as a step to the side; he is open for
    another 40 ticks after the last one, hit or miss. NT's clips, the hits of Bird of Prey (held where the arms meet) and Steel Pirouette, a volume of our own"""
    STOP, WAY = 1.8, 4.
    f, sound = lambda v: {'f': float(v)}, lambda at, *a: {'frame': at, 'op': '0x082F', 'args': [*a, 0, 2, 1, 4294967295, 0]}
    hit = lambda at, n: {'start': at - 2, 'end': at + 2, 'op': '0x0221', 'args': [n, 900]}
    return {'script': 10900, 'clip': 170, 'name': '900S', 'blows': (*blows, last), 'volumes': [(900, 4, 0, 1, 0., 0., 100 * STOP, *[0.] * 6, 150., 150., 0.)],
            'hits': {15900: (15019, {'hold_forward': STOP, 'held_at': STOP, 'sounds': (35 * 128 + 2,)})},        # (NT's heavy cut: its light one, 15019's, cannot be heard under the swing of his own sword)
            'mute': {(31, 40), (31, 41), (694, 0)},
            # the call 890A, the landing of 460A, Triple Slice 600A-C (its cuts at 16, 14, 17), the second blow of Cumbersome Swing 620B (41)
            'splice': [(83, 0, warp), (31, 64, 80), (39, 0, 34), (40, 2, 32), (41, 5, 26), (45, 14, 149)],
            'keyed': [{'frame': warp, 'op': '0x0A09', 'args': [f(40), f(2), 0, f(STOP), f(WAY), f(-1), f(2), f(40), 0, 0]},
                      {'frame': 4, 'op': '0x082F', 'args': [695, 0, 6553600 + 70, 0, 2, 12, 4294967295, 0]},       # (a line no other attack says by itself)
                      sound(warp, 31, 0, 6553644), sound(warp, 694, 0, 6553635), *[sound(t - 5, 31, 0, 6553635) for t in blows], sound(last - 3, 694, 0, 6553674)],
            'ranged': [{'start': 0, 'end': 65535, 'op': '0x0001', 'args': []}, {'start': 0, 'end': warp + 6, 'op': '0x092B', 'args': [f(90), 0, 1, 0, 0, 0, 1, 0, 0]},
                       {'start': warp - 3, 'end': warp, 'op': '0x033D', 'args': [0, 0, 0]}, {'start': last + 40, 'end': 65535, 'op': '0x080D', 'args': [1, 1, 1, 1, 1, 1, 0, 0]},
                       *[hit(t, 15900) for t in blows], hit(last, 15030)]}

FIGHTERS = {'noctis': {
    'style': '[Armiger]\n\u3000Warps to his foe and strikes with\n\u3000an arsenal of phantom weapons.',
    # Customization > EX Mode: his EX Burst, then up to three abilities (Regen and Critical Boost, which all have, come by themselves). At most 6 lines of 32 characters; the codes are 012's colour and button signs
    'ex_mode': [
        ('Armiger Unleashed', 'Every royal arm strikes at once,\nled by the king himself.\n\x1e\u2801\x1e\u2901\x1e\u2a01\x1e\u2b01\u2015when a weapon of\nthe wheel lights up, press\nits direction.'),
        ('Royal Arms', '[\x10\u0141\uff41Activate with \x1e\u2d01+\x1e\u3001\x1b]\nWarps to the foe and cuts while\nthe royal arms strike one after\nanother. Ends with an HP attack.'),
        ('Armiger', '[Activates when combo hits]\nThe royal arms rise, then dive\nat the foe, dealing additional\nbravery damage.'),
        ('Swift Warp', '[Always active while in EX Mode]\nUsed warps come back four times\nas fast.')],
    'nt': 'fit100', 'like': ('fiv100', 9), 'code': 'nct200', 'bank': 36000, 'recipe': NOCTIS,
    'character': {'name': 'Noctis', 'full_name': 'Noctis Lucis Caelum', 'series': 'FINAL FANTASY XV'},
    'weapons': {0: 'wep7', 1: 'wep0', 2: 'wep1', 3: 'wep5', 4: 'wep14'}, 'faces': {1: (2, 7), 2: (3, 6), 3: (2, 5)}, 'armiger': 0, 'ring': True,
    'scene_ring': (1200, 258),                                 # victory: NT's `phantom_01_loop`, the royal arms round him; `phantom_02_out` and its sound at frame 129 (30 a second)
    # long banter: NT's own of four that goes: his sword flies in alone, he warps to it, later it comes into his hand out of crystals. `scene_warp`: the frames (30 a second) he is there and the sword comes,
    # from NT's records `shift_particle` (10000) and `sword` (30000, behind the 75 frames of 10000)
    'scene_warp': (8, 75 + 21),
    # lines of NT with three recordings (his Armiger's) get others that say much the same; `calls`: a line the game itself calls (its slot in the bank of `like`), EX Mode's start: "Time to get serious!", "Grant me your powers!"; his comeback
    'mix': {34: (34, 70), 40: (40, 45), 42: (42, 40, 45), 43: (43, 40, 45)}, 'calls': {38: (44, 35), 70: (4,)},       # (NT: at 22 % of his HP; the user wants it in EX Mode only)
    # the help texts are worded as 012's: a range tag, what he does, what is special about it, two lines of at most 35 characters. 012's tags by how far off a first hit lands: brave [Close] to 8 m, [Mid] to 16, HP [Close] to 8, [Mid] to 18, then [Long];
    # [Dive] goes down. These are measured (docs/nt-fighter-guide.md). The line of the wall rush or chase comes from the hits (moves.extra)
    # 'learn': the level an attack comes at (at most three a level; roster.txt learns=level). The others keep that of the 012 attack they stand for: 4, 9, 16, 23, 29, or are his from the start
    'moves': {
        0xA3: ('01', 'Triple Slice', '[Close] Three sword slashes.\nShort reach, but quick strike.', 15000),
        0xA4: ('02', 'Reckless Abandon', '[Close] Charge with lance, then\nthrust. Hits foe in succession.', 15001),
        0xA5: ('03', 'Dagger Toss', '[Long] Throw pair of daggers.\nSlow start, but long range.', 15006),
        0xA2: ('0C', 'Cumbersome Swing', '[Close] Swing greatsword twice.\nLaunches foe high into the air.', 15002),
        0xAA: ('05', 'Aerial Assault', '[Mid] Close in on foe with\nthree sword slashes.', 15003),
        0xA9: ('0D', 'Noble Charge', '[Mid] Charge with lance, then\nstrike. Closes in from afar.', 15004),
        0xAB: ('06', 'Heavy Hand', '[Dive] Plunge with greatsword.\nShock wave on landing.', 15005),
        0xAC: ('07', 'Bird of Prey', '[Mid] Rush in with daggers.\nMany hits, closes in from afar.', 15007, {'type': 'brave', 'phase': 'midair', 'after': None, 'learn': 12}),
        0xA6: ('0E', 'Warp-strike', '[Mid] Throw sword and warp.\nSteals bravery, then HP attack.', 15016),
        0xA7: ('08', 'Steel Pirouette', '[Mid] Throw greatsword and warp.\nCharge with button hold.', 15020),
        0xB2: ('12', 'Plunge', '[Mid] Throw dagger, warp, attack.\nCan aim with the analog stick.', 15022, {'copy': '0E', 'type': 'hp', 'phase': 'ground', 'learn': 36}),
        0xAD: ('0F', 'Warp-strike', '[Mid] Throw sword and warp.\nSteals bravery, then HP attack.', 15017),
        0xAE: ('0B', 'Shooting Star', '[Long] Throw lance up and warp,\nthen plunge down on foe.', 15019),
        0xB3: ('13', 'Plunge', '[Mid] Throw dagger, warp, attack.\nCan aim with the analog stick.', 15023, {'copy': '0F', 'type': 'hp', 'phase': 'midair', 'learn': 36}),
        0xB0: ('10', 'Shooting Star', '[Long] Throw lance up and warp,\nthen plunge down on foe.', 15018, {'copy': '0E', 'type': 'hp', 'phase': 'ground', 'learn': 29}),
        0xB1: ('11', 'Steel Pirouette', '[Mid] Throw greatsword and warp.\nCharge with button hold.', 15021, {'copy': '0F', 'type': 'hp', 'phase': 'midair', 'learn': 9}),
        # the attack of EX Mode, floor and air: no ability of its own. The last value: the entry of `own` it plays
        0xA8: (None, 'Royal Arms', '', 0), 0xAF: (None, 'Royal Arms', '', 0)},
    'own': [royal_arms(40, (72, 86, 102, 116, 132, 148), 168)],
    # how often the computer picks a move: as the 012 move of its kind. It never opens with the ones that have the weights of 0xA7 and 0xAE, as with 012's long HP attacks
    'weights': {0xB0: 0xA6, 0xB2: 0xA7, 0xAE: 0xAD, 0xB1: 0xAE, 0xB3: 0xAE, 0xAB: 0xAA, 0xAC: 0xAA},
    # clips that NT's data does not turn to the foe's height or stop short of the foe (roster.txt tokens): the dive ends beside the foe, Plunge and the last blow of Steel Pirouette go down or up to the foe
    'homing': {'650A': 'warp=%d,2.845,1.2,-1,0', '731A': 'vtrack=%d,22,50,10', '721C': 'vtrack=%d,15,34,10'},
    # clips that turn to the foe longer than in NT: (from, to, degrees a tick). Plunge's warp is 5.5 m long whatever the distance: on top of the foe the game pushes him aside after his turn has ended, and his dash went past it
    'aim': {'730A': (42, 49, 16), '731A': (42, 49, 16)},
    # 012's chase attacks (script: straight, up, down, HP) with his clips: {script: (clip, the tick its blow lands at)}. Ticks, hits and dash stay 012's
    # which attacks have a wall rush or a chase: of NT's eight of ten wall rushes, three bravery (Triple Slice, Reckless Abandon, Noble Charge) and two HP attacks (Steel Pirouette, Plunge) keep it, as many as 012's fighters have.
    # Aerial Assault gets the launch and chase of Cumbersome Swing; those that reach far and are safe (Dagger Toss, Bird of Prey, Warp-strike, Shooting Star) have nothing (moves.retuned)
    'flight': {15010: 15007, 15016: None, 15021: None, 15025: None, 15026: None, 15027: None},
    'chase': {810: ('630C', 24), 811: ('640B', 29), 812: ('620B', 41), 813: ('730A', 50)},
    # what he can wear: FFXV's swords, daggers, greatswords, polearms, firearms and shields; bangles, hats, headbands, clothing, light armour, chest plates
    'gear': ('sword', 'dagger', 'greatsword', 'spear', 'gun', 'shield', 'bangle', 'hat', 'headband', 'clothing', 'light armour', 'chest plate'),
    'warp': (15024, 15025, 3, 27.5, 1, 4, 6.6), 'aimed': (15002, 15004, 15006), 'floor': ('730A',),
    'box': (15, (144, 170, 216), (31, 47, 80), (101, 120, 163))}}

# Angel Wing's attacks: abilities and commands of their own, NT's numbers for the same attack in Combine are others. Ranges as above: Firaga and Blizzaga 30 m, Waterga 35, Holy 30, Thundaga 20, Flare 30, Tornado 30
_ANGEL = {
    0x2C5: ('13', 'Firaga', '[Long] Cast fire up to three\ntimes. Flies straight and fast.', 8220, {'copy': '02', 'type': 'brave', 'phase': 'ground', 'learn': 1}),
    0x2C6: ('14', 'Waterga', '[Long] Four orbs of water that\nturn after the foe.', 8221, {'copy': '02', 'type': 'brave', 'phase': 'ground', 'learn': 3}),
    0x2C7: ('15', 'Holy', '[Long] A pillar of light rises\nwhere the foe stands.', 8222, {'copy': '02', 'type': 'brave', 'phase': 'ground', 'learn': 14}),
    0x2C8: ('16', 'Tornado', '[Long] Send out a whirlwind.\nDraws in the foe it catches.', 8226, {'copy': '02', 'type': 'brave', 'phase': 'ground', 'learn': 24}),
    0x2C9: ('17', 'Blizzaga', '[Long] Cast ice up to three\ntimes. Flies straight and fast.', 8223, {'copy': '06', 'type': 'brave', 'phase': 'midair', 'learn': 1}),
    0x2CA: ('18', 'Thundaga', '[Mid] Call lightning on the foe.\nOne strong blow.', 8224, {'copy': '06', 'type': 'brave', 'phase': 'midair', 'learn': 6}),
    0x2CB: ('19', 'Flare', '[Long] Five sparks close in on\nthe foe and burst.', 8225, {'copy': '06', 'type': 'brave', 'phase': 'midair', 'learn': 16}),
    0x2CC: ('1A', 'Tornado', '[Long] Send out a whirlwind.\nDraws in the foe it catches.', 8227, {'copy': '06', 'type': 'brave', 'phase': 'midair', 'learn': 30}),
    0x2BD: ('1B', 'Meltdown', '[Long] Fire a wave of heat.\nHold button to delay attack.', 8228, {'copy': '09', 'type': 'hp', 'phase': 'ground', 'learn': 1}),
    0x2BE: ('1C', 'Apocalypse', '[Long] Magic falls on the foe,\nthen all around the spot.', 8232, {'copy': '09', 'type': 'hp', 'phase': 'ground', 'learn': 9}),
    0x2BF: ('1D', 'Meteor', '[Long] Meteors fall in a row,\ncloser and closer to the foe.', 8230, {'copy': '09', 'type': 'hp', 'phase': 'ground', 'learn': 20}),
    # NT charges on the second step here and 012 on a first one only: Combine's steps (NT's second is the same), with the pose of this form
    0x2C0: ('1E', 'Wishing Star', '[Mid] Charge with Angelo.\nThe charge ends Angel Wing.', 8216, {'copy': '09', 'type': 'hp', 'phase': 'ground', 'learn': 37}),
    0x2C1: ('1F', 'Meltdown', '[Long] Fire a wave of heat.\nHold button to delay attack.', 8229, {'copy': '0A', 'type': 'hp', 'phase': 'midair', 'learn': 1}),
    0x2C2: ('20', 'Apocalypse', '[Long] Magic falls on the foe,\nthen all around the spot.', 8233, {'copy': '0A', 'type': 'hp', 'phase': 'midair', 'learn': 10}),
    0x2C3: ('21', 'Meteor', '[Long] Meteors fall in a row,\ncloser and closer to the foe.', 8231, {'copy': '0A', 'type': 'hp', 'phase': 'midair', 'learn': 21}),
    0x2C4: ('22', 'Wishing Star', '[Mid] Charge with Angelo.\nThe charge ends Angel Wing.', 8217, {'copy': '0A', 'type': 'hp', 'phase': 'midair', 'learn': 38})}
RINOA_FORM = 8232, 8261                                                  # NT's actions of Rinoa's Angel Wing (moves.forms)
_BLACK = [0.072, 0.060, 0.057]
_CLOTH = ['lb_cloth1_c', 'lb_cloth1', 'l_cloth_c', 'l_cloth', 'b_cloth_c', 'b_cloth', 'l_cuffs_c', 'l_cuffs', 'rb_cloth1_c', 'rb_cloth1']      # Yuna's sleeves and skirt: the duster's ten bones (coat.py), from her right round to her left
_HAIR_BONES = ['bone_%d' % n for n in (452, 453, 454, *range(1000, 1027), *range(1079, 1088))]
_BACK = {'nt': _HAIR_BONES, 'chain': ['chain', 'ribon'], 'tip': (0, 1.05, -0.155), 'top': 0.3}
RINOA_RIG = {
    'bones': {**{b: ('hip', (0, 1.02, 0), (0, -1, 0)) for b in _CLOTH},
              'chain_c': ('head', (0, 1.44, -0.115), (0, -1, -0.06)), 'chain': ('chain_c', (0, 1.44, -0.115), (0, -1, -0.06)), 'ribon_c': ('chain', (0, 1.28, -0.125), (0, -1, -0.06)), 'ribon': ('ribon_c', (0, 1.28, -0.125), (0, -1, -0.06))},
    'springs': [('chain', 0.16, (0, 90, -30, 30)), ('ribon', 0.24, (-180, 180, -180, 180))], 'hits': [('chest', 0.05, 0.0, 0.0, 0.13), ('head', 0.02, 0.0, 0.0, 0.12)],
    'slots': ('wep1', 'wep2', 'wep3'),                                   # the launcher, the wings, the wings in EX Mode (wep0: the blade)
    'wings': {'draw': 'wep2', 'gain': (1.75, 1.78, 2.1), 'glow': {'draw': 'wep3', 'gain': (2.9, 2.85, 3.2)}, 'on': 'chest', 'in': .015, 'parts': {'1p': 18, '2p': 12, '3p': 15}, 'bones': tuple(n for n in range(401, 443) if n not in (403, 404, 435, 436, 439, 440))}}
RINOA = {
    **build.NT_RIG, 'name': 'Rinoa', 'package': 'character/p_eht110_1p1c/p_eht110_1p1c.gmpk', 'g1m': {'skeleton': 0, 'body': 1, 'extra': [2]},
    'grip': {'fingers': [0, 55, 35], 'thumb': [0, 25]}, 'double_sided': [24, 25, 26], 'drop': [16, 18, 21, 23, 27, 100, 200],      # 18 (2p: 12, 3p: 15): her wings (wings.py)
    'hair': {'texture': 36, 'tint': _BLACK, 'peak': 0.4}, 'face': {'texture': 32, 'part': 13, 'keep': []}, 'lashes': [], 'lids': {'caps': [20, 22], 'line': 0.6, 'ink': 0.35, 'lift': 0.6},
    'tags': {}, 'rebind': {}, 'cape': None, 'coat': {'parts': (19,), 'top': 0.98, 'bones': _CLOTH, 'gap': 0.035, 'feet': True}, 'hang': [{'part': 24, **_BACK}], 'unused': _CLOTH, 'tex_gain': {0: 1.5, 4: 1.25},
    'tuck': ({'parts': (12,), 'between': (0.80, 1.55), 'under': (1, 2, 19), 'by': 0.012}, {'parts': (1,), 'between': (0.90, 1.45), 'under': (2, 19), 'by': 0.008},      # her back came through shirt and duster
             {'parts': (4, 5, 10, 11), 'between': (0.55, 1.15), 'under': (19,), 'by': 0.025, 'small': True}),      # shorts, belt and skirt, and the thighs in them
    'beneath': {'parts': (1, 4, 5, 10, 11, 12)},                 # drawn a little deeper: no move brings them through the duster
    'tex': 4096, 'skin': 'nt', 'rig_plan': RINOA_RIG,
    'scene_events': {1100: (('10100',), ('30100',))},          # NT's intro with Angelo: she runs up, then "Together, we can win"
    # both on her left forearm, just above the wrist (NT: bone_308). Looks 2 to 5 of the blade are w_eht110_00_2p1c..5p1c
    'weapons': {'one_sheet': True, 'items': {'blade': 'item/w_eht110_00.gmpk', 'launcher': 'item/w_eht110_01.gmpk'},
                'slots': [('on', 'wep0', 'blade', 'l_foarm', (.2053, 0, 0), .01026), ('on', 'wep1', 'launcher', 'l_foarm', (.2053, 0, 0), .01026), ('empty', 'wep2'), ('empty', 'wep3')],
                'costumes': {c: {'items': {'blade': 'item/w_eht110_00_%s1c.gmpk' % c}} for c in ('2p', '3p')}}}

FIGHTERS['rinoa'] = {
    # shortcut: the two texts about Angel Wing say what it will do; word them again when it, Angelo and the burst are in the game
    'style': '[Combine]\n\u3000Fights from afar with her blaster\n\u3000edge and her dog Angelo.',
    'ex_mode': [('Angel Wing', 'White wings open on her back:\nher attacks become spells.\nDrains her HP.')],
    'nt': 'eht110', 'like': ('ten110', 28), 'code': 'rin200', 'bank': 36700, 'recipe': RINOA, 'looks': ('1p', '2p', '3p'),
    'character': {'name': 'Rinoa', 'full_name': 'Rinoa Heartilly', 'series': 'FINAL FANTASY VIII'},
    'weapons': {0: 'wep0', 5: 'wep1'},                         # the blade and the launcher, each shown when the rig has the slot
    # Yuna's numbers for attacks of the same kind. The range of a tag is how far NT's shot flies (speed * lifetime): Harpy Shoot 29 m, Vega Blast 29, Angelo Cannon 28, Angelo Strike 29, Angelic Shot 15,
    # Meltdown 24, Meteor 24, Apocalypse finds a foe up to 20 m off, Wishing Star's dash is 9 m; Call Angelo stays in front of her
    'moves': {
        0x2A5: ('02', 'Harpy Shoot', '[Long] Launch the blaster edge.\nThree shots, quick and safe.', 8200),
        0x2AD: ('04', 'Vega Blast', '[Long] Launch four magic blades.\nThey turn sharply after the foe.', 8201),
        0x2B3: ('0E', 'Call Angelo', '[Close] Angelo leaps up at foe.\nLaunches foe high into the air.', 8203, {'copy': '02', 'type': 'brave', 'phase': 'ground', 'learn': 4}),
        0x2A7: ('03', 'Angelo Strike', '[Long] Angelo charges at foe.\nKeeps hitting where he arrives.', 8208),
        0x2B0: ('06', 'Harpy Shoot', '[Long] Launch the blaster edge.\nThree shots, quick and safe.', 8204),
        0x2B2: ('0D', 'Angelic Shot', '[Mid] Fire all blades at once.\nFast shot that flies straight.', 8205),
        0x2AE: ('05', 'Angelo Cannon', '[Long] Launch Angelo at foe.\nLaunches foe high into the air.', 8207),
        0x2B4: ('0F', 'Angelo Strike', '[Long] Angelo charges at foe.\nKeeps hitting where he arrives.', 8209, {'copy': '06', 'type': 'brave', 'phase': 'midair', 'learn': 27}),
        0x2B9: ('09', 'Meltdown', '[Long] Fire a wave of heat.\nHold button to delay attack.', 8210),
        0x2B8: ('08', 'Apocalypse', '[Long] Magic falls on the foe,\nthen all around the spot.', 8214),
        0x2B5: ('10', 'Meteor', '[Long] Meteors fall in a row,\ncloser and closer to the foe.', 8212, {'copy': '09', 'type': 'hp', 'phase': 'ground', 'learn': 19}),
        0x2B6: ('11', 'Wishing Star', '[Mid] Charge with Angelo. If it\nhits, they strike as a star.', 8216, {'copy': '09', 'type': 'hp', 'phase': 'ground', 'learn': 36}),
        0x2BA: ('0A', 'Meltdown', '[Long] Fire a wave of heat.\nHold button to delay attack.', 8211),
        0x2BB: ('0B', 'Meteor', '[Long] Meteors fall in a row,\ncloser and closer to the foe.', 8213),
        0x2BC: ('0C', 'Wishing Star', '[Mid] Charge with Angelo. If it\nhits, they strike as a star.', 8217),
        0x2B7: ('12', 'Apocalypse', '[Long] Magic falls on the foe,\nthen all around the spot.', 8215, {'copy': '0A', 'type': 'hp', 'phase': 'midair', 'learn': 8})},
    # the computer picks a new command as often as Yuna's of its kind (bravery / HP, floor / air)
    'weights': {0x2B3: 0x2A7, 0x2B4: 0x2B2, 0x2B5: 0x2B8, 0x2B6: 0x2B9, 0x2B7: 0x2BC,
                0x2C5: 0x2A5, 0x2C6: 0x2AD, 0x2C7: 0x2A7, 0x2C8: 0x2A7, 0x2C9: 0x2B0, 0x2CA: 0x2B2, 0x2CB: 0x2AE, 0x2CC: 0x2B2,
                0x2BD: 0x2B9, 0x2BE: 0x2B8, 0x2BF: 0x2B8, 0x2C0: 0x2B9, 0x2C1: 0x2BA, 0x2C2: 0x2BC, 0x2C3: 0x2BB, 0x2C4: 0x2BC},
    # drain: NT takes 16 and, after 15 s, 24 of her 3500 HP every 36 ticks. ends: NT takes Angel Wing away as Wishing Star's dash begins
    'form': {'key': 'always', 'names': ('Combine', 'Angel Wing'), 'drain': (5, 7, 36, 900), 'shown': ('wep2',), 'hidden': ('wep0', 'wep1'), 'glow': ('wep3',), 'ends': ('730C', '731C'),
             'motions': {1: (11, 'ex1_000A'), 2: (12, 'ex1_010B'), 100: (110, 'ex1_020A'), 101: (111, 'ex1_021A')}},
    # the end of Angelo's wait (8414, 8436), and the wait itself (8410, 8413, 8423: 20 s unseen, then the blow of his rush, 8411, with no dog there). 8409 and 8422 stay: where he sits down after Call Angelo and the Cannon
    'without': (8414, 8436, 8410, 8413, 8423),
    # 012's upright volumes are flat at the ends, NT's round: Call Angelo's begins 2 m up with a radius of 1.8 and would pass over a standing foe. What it leaves stays in NT's place.
    # Holy's column rises from the foe's feet: 012 has the foe's middle where NT has the floor, it began over his head
    'raise': {8407: -1.8, 8409: 1.8, 8450: -5.0},
    'not_steps': (8262, 8263),                                 # Angelo's rush is no step: the button held while she waits starts it (`companion`)
    'companion': {'rush': (8262, 8263)},                       # ntmod/companion.py
    'goes_on': ('730C', '731C'),
    'at_foe': {8466: 1.0, 8485: 1.0},                                   # from the air too, 012's own way ahead is level. Meteor in the air flies as high over the foe as the one on the floor, its stones fall 2.5 m
    'hold': {'700A': 88, '701A': 88},                          # NT: 53 ticks in Combine, 53 to 88 in Angel Wing
    # these start with the pose NT waits in (012 asks no button in a bravery attack): its turn to the foe on the first tick comes with them
    'aim': {k: (0, 2, 180) for k in ('620B', '650B', '620C', '650C')},
    # of her 8 bravery attacks three keep their wall rush (Vega Blast, Angelic Shot, the air Harpy Shoot) and two that are slow get a launch with a chase (Call Angelo, Angelo Cannon). Nothing for the ground Harpy Shoot
    # (quick, far and safe) and Angelo Strike (holds the foe). HP: Meltdown and Wishing Star keep it; Meteor and Apocalypse come down from above and reach anywhere
    # Angel Wing: a wall rush for Waterga, the third Blizzaga and Thundaga, a launch for Holy, nothing for the rest; Flare's sparks leave him where he is, the first one threw him out of the other four
    'flight': {8302: None, 8305: (7.5, 1.75), 8311: (7.5, 1.75), 8306: None, 8315: None, 8316: None, 8322: None, 8326: (7.5, 1.75), 8331: 'flinch', 8333: None},
    # her shots in the air, one a direction; the HP blow is Meteor's cast, its throw near 012's tick (59 and 56)
    'chase': {810: ('630B', 21), 811: ('630C', 20), 812: ('640A', 35), 813: ('711A', 59)},
    # what she wears: a thrown blade; a sorceress' rods, staffs, hats, hairpins, ribbons and robes; clothing and light armour for Combine
    'gear': ('thrown', 'rod', 'staff', 'bangle', 'hat', 'hairpin', 'ribbon', 'clothing', 'robe', 'light armour'),
    'box': (8, 'eht100')}
FIGHTERS['rinoa']['moves'] = {**{c: (*x[:4], {**(x[4] if len(x) > 4 else {}), 'forms': 1}) for c, x in FIGHTERS['rinoa']['moves'].items()}, **{c: (*x[:4], {**x[4], 'forms': 2}) for c, x in _ANGEL.items()}}

# NT's outfits 2 (royal raiment, half a cape) and 3 (coat with a skirt), for 012's 2p and 3p; from `python -m ntmod.survey fit100_2p`
_HAIR = [0.075, 0.080, 0.095]
LOOKS = ('1p', '2p', '3p', '4p')                                          # his outfits; one behind 012's three gets its files and its rows from nt_fighter.more_looks
cast.OUTFIT['fit100_2p'] = {
    'package': 'character/p_fit100_2p1c/p_fit100_2p1c.gmpk', 'g1m': {'skeleton': 0, 'body': 1, 'extra': [2]},
    'double_sided': [12, 18, 19, 20, 21], 'drop': [9, 14, 16, 22, 23, 24, 25, 200],
    'hair': {'texture': 26, 'tint': _HAIR}, 'cards': {25: _HAIR}, 'black': {0: [2.3, 2.35, 2.45], 4: [2.7, 2.75, 2.85]},      # (lighter too: 21 of 255, 33 in NT's own picture; no tex_gain, hands and gold are on these)
    'face': {'texture': 21, 'part': 8, 'keep': []}, 'lashes': [17], 'lids': {'caps': [13, 15], 'line': 0.6, 'ink': 0.35, 'lift': 0.9},
    'cape': {'parts': [12], 'chain': [], 'top': 0.15}, 'cloth': [12], 'loose_from': ('wep16', 'wep17'), 'cords': {100: (6, 12)}, 'tags': {}, 'rebind': {}}
cast.OUTFIT['fit100_3p'] = {
    'package': 'character/p_fit100_3p1c/p_fit100_3p1c.gmpk', 'g1m': {'skeleton': 0, 'body': 1, 'extra': [2]},
    'double_sided': [12, 13, 20, 21, 22, 23, 28], 'drop': [8, 16, 18, 24, 25, 26, 27, 100, 200],
    'hair': {'texture': 42, 'tint': _HAIR}, 'cards': {41: _HAIR}, 'tex_gain': {4: 1.8, 8: 1.9, 12: 2., 16: 2., 20: 2.}, 'black': {k: [0.96, 0.99, 1.06] for k in (4, 8)},      # (more, and the pattern on his shoulders is loud)
    'face': {'texture': 37, 'part': 7, 'keep': []}, 'lashes': [19], 'lids': {'caps': [15, 17], 'line': 0.6, 'ink': 0.35, 'lift': 0.9},
    'cape': None, 'coat': {'parts': (12, 13, 28), 'top': 1.09}, 'tags': {}, 'rebind': {}}
# the black suit with waistcoat and tie (NT's downloadable look, one colour only), a fourth outfit 012 has none for
cast.OUTFIT['fit100_4p'] = {
    'package': 'character/p_fit100_ex3p1c/p_fit100_ex3p1c.gmpk', 'g1m': {'skeleton': 0, 'body': 1, 'extra': [2]},
    'double_sided': [13, 14, 15, 16], 'own_backs': [13, 14, 15, 16], 'drop': [5, 9, 11, 17, 18, 19, 20, 100, 200],
    'hair': {'texture': 34, 'tint': _HAIR}, 'cards': {33: _HAIR}, 'tex_gain': {k: 2.4 for k in (0, 4, 8)}, 'black': {k: [0.96, 0.99, 1.06] for k in (0, 4, 8)},
    'face': {'texture': 29, 'part': 4, 'keep': []}, 'lashes': [12], 'lids': {'caps': [8, 10], 'line': 0.6, 'ink': 0.35, 'lift': 0.9},
    # NT has this look in one colour: two of ours, the red and the pale grey of his outfits 3 and 2, on suit, waistcoat and trousers (the shirt stays)
    'dyes': {c: {0: (gain, (0, 0, 1, 1)), 4: (gain, (.58, .47, 1, 1)), 8: (gain, (.1, 0, 1, .75))} for c, gain in ((2, (1.5, .4, .45)), (3, (3., 3., 3.25)))},
    'covered': {4: ('chest', 0, 1.476)},                                 # his chest under shirt and waistcoat: it came out between them and the lapel
    # no `coat`: that sheet is open at the front, a buttoned jacket was torn into a spike by it. Hip and thighs carry it, as the trousers under it
    'cape': None, 'tags': {}, 'rebind': {}}
cast.OUTFIT['eht110_2p'] = {                                             # the white party dress
    'package': 'character/p_eht110_2p1c/p_eht110_2p1c.gmpk', 'g1m': {'skeleton': 0, 'body': 1, 'extra': [2]},
    'double_sided': [18, 19], 'drop': [11, 12, 15, 17, 20, 100, 200], 'hair': {'texture': 33, 'tint': _BLACK, 'peak': 0.4}, 'face': {'texture': 29, 'part': 8, 'keep': []}, 'lashes': [],
    'lids': {'caps': [14, 16], 'line': 0.6, 'ink': 0.35, 'lift': 0.6}, 'cape': None, 'hang': [{'part': 18, **_BACK}], 'beneath': {'parts': (2, 3, 5, 6), 'below': 1.2}, 'tex_gain': {0: 1.35, 4: 1.2}, 'tags': {}, 'rebind': {}}
cast.OUTFIT['eht110_3p'] = {                                             # the coat with the star, her hair blonde
    'package': 'character/p_eht110_3p1c/p_eht110_3p1c.gmpk', 'g1m': {'skeleton': 0, 'body': 1, 'extra': []},
    'double_sided': [19, 24], 'drop': [14, 15, 21, 23], 'hair': {'texture': 36, 'even': 1.0}, 'face': {'texture': 32, 'part': 11, 'keep': []}, 'lashes': [],
    'lids': {'caps': [20, 22], 'line': 0.6, 'ink': 0.35, 'lift': 0.6}, 'cape': None, 'coat': {'parts': (16, 17), 'top': 0.98, 'bones': _CLOTH, 'gap': 0.035, 'feet': True}, 'tuck': ({'parts': (3,), 'between': (0.60, 1.15), 'under': (16, 17), 'by': 0.025, 'small': 1100},),
    'beneath': {'parts': (0, 2, 3), 'below': 1.05}, 'snip': {16: 1000}, 'hang': [{'part': 19, **_BACK}], 'tex_gain': {4: 1.4}, 'tags': {}, 'rebind': {}}
cast.COSTUMES['nct200'] = {c: {0: 'fit100_' + c} for c in ('2p', '3p', '4p')}
cast.COSTUMES['rin200'] = {'2p': {0: 'eht110_2p'}, '3p': {0: ('eht110_3p', {'tint': [0.62, 0.53, 0.40]})}}

for f in FIGHTERS.values():
    cast.look_defaults(f['recipe'])
    looks = f.get('looks', LOOKS)
    f['recipe']['mod'] = {'folder': f['character']['name'].lower(), 'code': f['code'], 'display': f['character']['name'], 'models': ['obj/p_%s_%s.gmo' % (f['code'], c) for c in (*looks, *[x + '_a' for x in looks], '1p_w')]}
    f['recipe']['rig'] = 'models/p_%s_1p.gmo' % f['code']
    cast.resolve_costumes(f['recipe'])
