"""Build a 012 character mod from Dissidia NT: the character's NT model (body + extra parts) fitted onto the 012
character's skeleton and saved as a skin of a retail-kind mod folder, the face animation made for the NT eyelids, and
(optionally) the NT weapons. Everything is read from the player's own NT install; nothing of NT ships with the tools.

    python3 -m ntmod.build --nt "<...>/DISSIDIA FINAL FANTASY NT Free Edition" --mod <mods>/lightning-nt --recipe lightning

The mod folder holds the 012 models it changes (models/<name>.gmo, copied from the game by charmod) and gets
skins/<skin>/<model>.skin + skins/<skin>/hd/ (texture pack pictures); its mod.json is set to use the skin.

Mod folder form (since the 5 Dec mod-folder format): build into a source folder whose mod.json is "kind": "retail" with
"files" mapping each obj/p_<code>_{1p,1p_a,1p_w,2p,2p_a,3p,3p_a}.gmo to models/ (pristine copies from the disc; leave the
Manikin zako rigs out), then `CHARMOD_SRC=<mods> charmod.py --disc <disc0> package lightning-nt <out>` gives the
installable folder <out>/lightning-nt/{mod.json, install/obj/*.gmo, install/textures/*.png} (Settings > Mods row);
`--package <out> --disc <disc0>` does that after the build and adds the weapons' full-size pictures to install/textures/.
"""
import argparse
import json
import os
import sys
import time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
if TOOLS not in sys.path:
    sys.path.insert(0, TOOLS)

from . import fit as F, prep, face  # noqa: E402
from .archive import NTArchive, gmpk_split  # noqa: E402
from . import g1m, g1t  # noqa: E402
from .mesh import Mesh, to_world  # noqa: E402

# What every NT character shares (checked 10 Dec on 34 NT skeletons: the 21 core bones and the finger chains bone_27..57 have the
# same ids and parents in all of them; a few have one more finger bone). A character's recipe starts from this.
NT_RIG = {
    'renames': {'bone_2': 'Hips', 'bone_3': 'LeftUpLeg', 'bone_4': 'RightUpLeg', 'bone_5': 'LeftLeg', 'bone_6': 'RightLeg',
                'bone_7': 'LeftFoot', 'bone_8': 'RightFoot', 'bone_9': 'Spine', 'bone_10': 'Spine1', 'bone_11': 'Neck',
                'bone_12': 'Head', 'bone_13': 'LeftShoulder', 'bone_14': 'RightShoulder', 'bone_15': 'LeftArm',
                'bone_16': 'RightArm', 'bone_17': 'LeftForeArm', 'bone_18': 'RightForeArm', 'bone_19': 'LeftHand',
                'bone_20': 'RightHand', 'bone_23': 'LeftToeBase', 'bone_24': 'RightToeBase'},
    # canonical source bone -> fit name (the add-on's bone_map finds Spine / Chest as the first and last bones between
    # the hips and the neck)
    'canonical': {'Hips': 'Hips', 'Spine': 'Spine', 'Spine1': 'Chest', 'Neck': 'Neck', 'Head': 'Head',
                  **{s + r: s + r for s in ('Left', 'Right')
                     for r in ('Shoulder', 'Arm', 'ForeArm', 'Hand', 'UpLeg', 'Leg', 'Foot')}},
    # NT's finger chains onto 012's two finger bones (fing3b: the four fingers, bending at the knuckles; fing1a: the
    # thumb), so the animations close the hand round the weapon. Right hand's bones; the left's are found mirrored.
    'fingers': {'RightHand': {'r_fing1a': [52, 54, 56],
                              'r_fing3b': [28, 30, 32, 34, 36, 38, 40, 42, 44, 46, 48, 50]}},
}

# Lightning (NT p_tht100 -> 012 gst130).
LIGHTNING = {
    **NT_RIG,
    'name': 'Lightning',
    'package': 'character/p_tht100_1p1c/p_tht100_1p1c.gmpk',
    'g1m': {'skeleton': 0, 'body': 1, 'extra': [2]},           # G1Ms in the package, in file order (skeleton, body, p1, p2)
    'grip': {'fingers': [0, 55, 35], 'thumb': [0, 25]},    # middle / end joints bent in the rest hand (_curl_fingers)
    # hair cards: NT draws them from both sides (its Zc / Zd passes); the back copies are drawn after everything else
    # (_eyelid_material)
    # All 25 cards (66,427 vertices in all): the 65,536-vertex "budget" of 25 Nov (a mirror match on the RP6 never built either
    # fighter) no longer holds on main (9 Dec: a mirror match of two 66,427-vertex fighters draws both on the RP6); the old cut to
    # cards 25..46 left holes at the back of the head.
    'double_sided': list(range(25, 50)),
    'drop': [18, 22, 24, 45],              # inside of the mouth, the eye overlay shells, a duplicate lash card
    'hair': {'texture': 25, 'tint': [0.68, 0.54, 0.48]},
    'face': {'texture': 21, 'part': 16,
             'keep': [(350, 230, 680, 380), (410, 420, 610, 580), (225, 290, 305, 390), (715, 290, 795, 390)]},
    'lashes': [39],
    'lids': {'caps': [21, 23], 'line': 0.6, 'ink': 0.35, 'lift': 0.6},
    'tags': {1: 'bone_401'},               # the sword holster
    'rebind': {1: {'case1': 0.35, 'l_femur': 0.65}},
    'cape': {'parts': [19], 'chain': ['mant_1d', 'mant_1c', 'mant_1b', 'mant_1a'], 'top': 0.15},
    # the installable mod (tools/nt_mod.py): its folder in <work>/mods, the 012 character, the retail models it changes
    'mod': {'folder': 'lightning-nt', 'code': 'gst130', 'display': 'Lightning: Dissidia NT model',
            'models': ['obj/p_gst130_1p.gmo', 'obj/p_gst130_1p_a.gmo', 'obj/p_gst130_1p_w.gmo', 'obj/p_gst130_2p.gmo',
                       'obj/p_gst130_2p_a.gmo', 'obj/p_gst130_3p.gmo', 'obj/p_gst130_3p_a.gmo']},
    'rig': 'models/p_gst130_1p.gmo',
    'tex': 4096,
    'skin': 'nt',
    # NT weapons: items (package -> G1M + its texture set), then what goes in each 012 slot, in order
    'weapons': {
        'items': {'sword': 'item/w_tht100_00.gmpk', 'odin_r': 'item/w_tht100_01.gmpk', 'odin_l': 'item/w_tht100_02.gmpk'},
        'slots': [('fit', 'wep0', 'sword'),                   # Blazefire Saber
                  ('copy', 'wep0', 'wep2', 'r_wep'),          # the same sword (the transforming one: all on the hand)
                  ('gun', 'wep0', 'wep1'),                    # gun form: NT has none; folded from the sword
                  ('fit', 'wep3', 'odin_r'), ('fit', 'wep4', 'odin_l'),   # Odin's blade, each hand
                  ('double', 'wep5', 'odin_r')],              # Odin's double blade
        'gun': None,                                          # fold found by a search against 012's gun
    },
}
# Cloud (NT p_sev100 -> 012 sev100). Written from `python -m ntmod.survey sev100` (10-11 Dec).
CLOUD = {
    **NT_RIG,
    'name': 'Cloud',
    'package': 'character/p_sev100_1p1c/p_sev100_1p1c.gmpk',
    'g1m': {'skeleton': 0, 'body': 1, 'extra': [2]},           # G1M 2: pauldron, belt, straps (G1M 3 is a variant of it)
    'grip': {'fingers': [0, 55, 35], 'thumb': [0, 25]},
    'double_sided': [20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 39, 43, 45, 48, 49, 50, 51],
    'drop': [18, 38, 40, 41, 42, 44, 46, 47],   # inside of the mouth, an eye overlay shell, exact copies of hair cards
    'hair': {'texture': 27, 'tint': [0.74, 0.65, 0.40]},
    'face': {'texture': 22, 'part': 15, 'keep': []},
    'lashes': [],                               # painted on the face
    'lids': {'caps': [19], 'line': 0.6, 'ink': 0.35, 'lift': 0.6},   # one shell over both eyes
    'tags': {},
    'rebind': {},
    'cape': None,
    'mod': {'folder': 'cloud-nt', 'code': 'sev100', 'display': 'Cloud: Dissidia NT model',
            'models': ['obj/p_sev100_1p.gmo', 'obj/p_sev100_1p_a.gmo', 'obj/p_sev100_1p_w.gmo', 'obj/p_sev100_2p.gmo',
                       'obj/p_sev100_2p_a.gmo', 'obj/p_sev100_3p.gmo', 'obj/p_sev100_3p_a.gmo']},
    'rig': 'models/p_sev100_1p.gmo',
    'tex': 4096,
    'skin': 'nt',
    'weapons': {
        'items': {'sword': 'item/w_sev100_00.gmpk'},
        'slots': [('fit', 'wep0', 'sword'), ('fit', 'wep1', 'sword')],   # both 012 parts are the Buster Sword (same place and size)
    },
}
SQUALL = {
    **NT_RIG,
    'name': 'Squall',
    'package': 'character/p_eht100_1p1c/p_eht100_1p1c.gmpk',
    'g1m': {'skeleton': 0, 'body': 1, 'extra': [2]},
    'grip': {'fingers': [0, 55, 35], 'thumb': [0, 25]},
    # hair cards (texture 21); the collar / jacket fur (14, 28, 34: hair shader, texture 16) stays one-sided (~100k triangles)
    'double_sided': [35, 36, 37, 38, 39, 40, 41, 42, 43, 45, 47, 51],
    'drop': [25, 44, 46, 48, 49, 50, 200],     # a shell inside the head, exact copies
    'hair': {'texture': 21, 'tint': [0.22, 0.165, 0.14]},   # dark brown (0.48 0.37 0.31 came out pink, 0.34 0.25 0.19 orange)
    'face': {'texture': 16, 'part': 23, 'keep': []},
    'lashes': [],
    'lids': {'caps': [30, 32], 'line': 0.6, 'ink': 0.35, 'lift': 0.6},
    'tags': {},
    'rebind': {},
    'cape': None,
    'mod': {'folder': 'squall-nt', 'code': 'eht100', 'display': 'Squall: Dissidia NT model',
            'models': ['obj/p_eht100_1p.gmo', 'obj/p_eht100_1p_a.gmo', 'obj/p_eht100_1p_w.gmo', 'obj/p_eht100_2p.gmo',
                       'obj/p_eht100_2p_a.gmo', 'obj/p_eht100_3p.gmo', 'obj/p_eht100_3p_a.gmo']},
    'rig': 'models/p_eht100_1p.gmo',
    # the 2nd costume (SeeD uniform) model has no face sheet (_01a), so no NT body of its own: the main build in its place
    'same_model': {'obj/p_eht100_2p.gmo': 'obj/p_eht100_1p.gmo', 'obj/p_eht100_2p_a.gmo': 'obj/p_eht100_1p_a.gmo'},
    'tex': 4096,
    'skin': 'nt',
    'weapons': {
        'items': {'revolver': 'item/w_eht100_00.gmpk'},
        'slots': [('fit', 'wep0', 'revolver'), ('fit', 'wep1', 'revolver')],   # both 012 parts are gunblades (each length-matched)
    },
}
RECIPES = {'lightning': LIGHTNING, 'cloud': CLOUD, 'squall': SQUALL}
from .cast import CAST as _CAST, look_defaults as _look
for _r in RECIPES.values():
    _look(_r)
del _r   # the rest of the 012 cast (survey drafts, tuned in ntmod/cast.py); key = the mod folder without -nt
for _c, _r in _CAST.items():
    RECIPES[_r['mod']['folder'][:-3]] = {**NT_RIG, **_r}

LID_TEX = (512, 256)
RECT = {1: (0, 0, 256, 96), 2: (256, 0, 256, 96)}            # face-animation target: eyelid rows per eye
LASH = {1: (0, 96, 256, 32), 2: (256, 96, 256, 32)}


def log(msg):
    print('[ntmod] ' + msg, flush=True)


def _rig_frame(rig_bytes):
    """the rig's bone names and world head positions (G) / GMO-space bind positions (J)"""
    from .body import Character, bind_worlds, normalised
    ch = Character.load(rig_bytes)
    names = [b.name for b in ch.bones]
    worlds = [normalised(m) for m in bind_worlds(ch)]
    gmo_pos = {n: worlds[i][:3, 3].copy() for i, n in enumerate(names)}
    return names, gmo_pos


def fit_body(nt, recipe, rig_bytes, tex_size=None):
    """-> (Mesh in world on the rig's bones with [eyelid picture, atlas], lid pictures, lash strip, report)"""
    t0 = time.time()
    tex_size = tex_size or recipe['tex']
    pkg = gmpk_split(nt.read(recipe['package']))
    g1ms = [b for k, b in pkg if k == 'g1m']
    g1ts = [b for k, b in pkg if k == 'g1t']
    sk = g1m.Skeleton.from_g1m(g1ms[recipe['g1m']['skeleton']])
    ren = recipe['renames']
    body = g1m.Model(g1ms[recipe['g1m']['body']], sk)
    meshes = prep.part_meshes(body, None, 0, recipe['drop'], ren)
    for k, e in enumerate(recipe['g1m']['extra']):
        meshes += prep.part_meshes(g1m.Model(g1ms[e], sk), None, 100 * (k + 1), (), ren)
    log('%d parts, %d triangles (%.1f s)' % (len(meshes), sum(len(m.tri) for m in meshes), time.time() - t0))
    # pictures
    tex = g1ts[0]
    ids = prep.tex_ids(meshes)
    pics = {i: g1t.decode(tex, i) for i in ids}
    live = bool(recipe.get('lighting'))                      # native build: NT's normal / metal maps go to the live lighting
    maps_of = {m.images[0]: m.maps for m in meshes if live and getattr(m, 'maps', None)}
    if live:                                                 # the relief is lit live (bump), so not painted in as well
        recipe = {**recipe, 'relief': 0.0}
    if recipe.get('ao', 0) or recipe.get('metal', 0) or recipe.get('relief', 0):
        prep.bake_maps(meshes, pics, lambda i: g1t.decode(tex, i), recipe.get('ao', 0), recipe.get('metal', 0),
                       recipe.get('relief', 0), log=log)
    if recipe.get('skin_gain', 1.0) != 1.0:
        prep.skin_gain(meshes, pics, recipe['skin_gain'], log=log)
    for t, g in (recipe.get('tex_gain') or {}).items():   # a texture NT's shading lifts a lot (Kain's near-black suit: iridescence)
        pics[t] = prep.brighten(pics[t], g)
        log('texture %d x%.2f' % (t, g))
    hair, fc = recipe['hair'], recipe['face']
    has_hair = hair.get('texture') is not None and hair['texture'] in pics   # (helmets, armour: Garland, Exdeath ... have no hair)
    if has_hair:
        pics[hair['texture']], gain = prep.hair_tint(pics[hair['texture']], hair['tint'])
    for m in meshes:
        if has_hair and m.images[0] == hair['texture']:
            m.cutout = [True]
            m.attr('hair')[:] = 1                            # hair cards: drawn after the opaque body (_eyelid_material)
    lash_meshes = [m for m in meshes if m.attrs['part'][0] in recipe['lashes']]
    lash_pic = pics[lash_meshes[0].images[0]] if lash_meshes else None
    prep.resolve_pictures(meshes, pics)
    strip = prep.lashes(meshes, set(recipe['lashes']), lash_pic) if lash_meshes else None   # no lash cards: lashes painted on the face
    if has_hair and fc.get('texture') in pics:
        face_pic = prep.scalp(pics[fc['texture']], pics[hair['texture']], fc['keep'])
        for m in meshes:                                     # the face's meshes show the baked picture
            if m.images[0] is pics[fc['texture']]:
                m.images = [face_pic]
    extra = None
    if maps_of:
        extra = {}
        for t, mp in maps_of.items():
            if t in pics:
                e = prep.material_pic(mp, lambda i: g1t.decode(tex, i), pics[t].shape[:2])
                if e is not None:
                    extra[id(pics[t])] = e
        if has_hair and fc.get('texture') in pics and id(pics[fc['texture']]) in extra:
            extra[id(face_pic)] = extra[id(pics[fc['texture']])]
    prep.tag(meshes, recipe['tags'])
    ds = set(recipe.get('double_sided', ()))
    n_ds = sum(m.double_sided(np.ones(len(m), bool), tag='back') for m in meshes
               if m.attrs['part'][0] in ds)
    if n_ds:
        log('double-sided: %d triangles' % n_ds)
    lc = recipe['lids']
    lid_pics = prep.lids(meshes, lc['caps'], fc['part'], lc['line'], lc['ink'], lc['lift'], log=log)
    src = Mesh.join(meshes)
    log('source: %d vertices, %d triangles, %d pictures (%.1f s)' % (len(src), len(src.tri), len(src.images), time.time() - t0))
    # skeleton frames
    names, gmo_pos = _rig_frame(rig_bytes)
    G = lambda n: to_world(gmo_pos[n])
    canon = {k: v for k, v in recipe['canonical'].items()}
    canon.update(_finger_bones(sk, ren, recipe.get('fingers', {})))
    src_pos = {ren.get(b.name, b.name): to_world(b.abs_pos) for b in sk.bones}
    parent_of = {ren.get(b.name, b.name): (ren.get(sk.bones[b.parent].name, sk.bones[b.parent].name) if b.parent >= 0 else None)
                 for b in sk.bones}
    inv = {v: k for k, v in canon.items()}                    # fit name -> source bone
    P0 = lambda n: src_pos[inv[n]]
    T = F.facing_and_size(P0, G)
    src.co = src.co @ T[:3, :3].T + T[:3, 3]
    P = lambda n: T[:3, :3] @ src_pos[inv[n]] + T[:3, 3]
    cw = F.canonical_weights(src.weights, parent_of, canon)
    maps = F.build_maps(P, G)
    if recipe.get('grip'):
        _curl_fingers(src, sk, ren, canon, T, recipe['grip'])
    co, gw = F.carry(src.co, cw, maps)
    src.co, src.weights = co, gw
    # joints in the armature (GMO) space
    from .mesh import from_world
    gco = from_world(co)
    used = set().union(*gw)
    F.joints(gco, src.weights, lambda n: gmo_pos[n], lambda *b: all(x in used for x in b))
    log('fitted onto the game skeleton (%.1f s)' % (time.time() - t0))
    F.atlas(src, tex_size, extra, max(512, tex_size // 2))  # material map at half size: NT's maps are soft
    log('%dx%d texture (%.1f s)' % (tex_size, tex_size, time.time() - t0))
    if recipe.get('cape') and recipe['cape'].get('chain'):   # (a survey draft's cape with no chain yet: the part keeps its own weights)
        _cape(src, recipe['cape'])
    for k, ws in recipe['rebind'].items():
        sel = np.nonzero(src.attrs['tag'] == k)[0]
        for i in sel:
            src.weights[i] = dict(ws)
        log('rebind: %d vertices -> %s' % (len(sel), ws))
    for k, ws in (recipe.get('pin') or {}).items():    # a part as a whole onto game bones (a hair tail the fit spread over the hand)
        sel = np.nonzero(src.attrs['part'] == k)[0]
        for i in sel:
            src.weights[i] = dict(ws)
        log('pin: part %d (%d vertices) -> %s' % (k, len(sel), ws))
    _eyelid_material(src)
    return src, lid_pics, strip, {'gain': gain.tolist() if has_hair else None}


def _finger_bones(sk, ren, spec):
    """{source bone: 'Hand@game finger bone'} for the recipe's finger chains, the other hand's found by mirrored
    position (x -> -x)"""
    names = [ren.get(b.name, b.name) for b in sk.bones]
    pos = np.array([b.abs_pos for b in sk.bones])
    out = {}
    for hand, groups in spec.items():
        other = hand.replace('Right', 'Left') if 'Right' in hand else hand.replace('Left', 'Right')
        for game, ids in groups.items():
            ogame = ('l_' + game[2:]) if game.startswith('r_') else ('r_' + game[2:])
            for i in ids:
                b = 'bone_%d' % i
                if b not in names:
                    continue
                out[b] = '%s@%s' % (hand, game)
                m = pos[names.index(b)] * np.array([-1.0, 1, 1])
                j = int(np.argmin(np.linalg.norm(pos - m, axis=1)))
                if np.linalg.norm(pos[j] - m) < 0.5:
                    out[names[j]] = '%s@%s' % (other, ogame)
    return out


def _rot_about(J, axis, deg):
    """4x4: rotation by deg about `axis` through the point J"""
    a = np.asarray(axis, float); a = a / np.linalg.norm(a)
    t = np.radians(deg); c, s_ = np.cos(t), np.sin(t)
    K = np.array([[0, -a[2], a[1]], [a[2], 0, -a[0]], [-a[1], a[0], 0]])
    R = np.eye(3) * c + s_ * K + (1 - c) * np.outer(a, a)
    M = np.eye(4); M[:3, :3] = R; M[:3, 3] = J - R @ J
    return M


def _curl_fingers(src, sk, ren, canon, T, spec):
    """bend the source's fingers at their middle and end joints, so 012's knuckle bend closes the hand. 012 has one bone
    for the four fingers (fing3b) and the motions only turn it at the knuckle: about 30 deg holding a weapon loosely, 67
    gripping (EX Burst), up to 92. The retail fingers are flat stubs, so that reads as a fist; NT's long flat fingers
    turned 67 deg stick out straight (an open hand). Bent here, they wrap round the grip at 67 deg and rest curled at
    30. spec['fingers'] = degrees at the knuckle, middle and end joints (the knuckle stays straight: the motions bend
    it), spec['thumb'] the same for the thumb. A vertex follows its own bone weights, so the joints blend. The palm
    side is the side the finger tips meet the thumb tip on."""
    names = [ren.get(b.name, b.name) for b in sk.bones]
    index = {n: i for i, n in enumerate(names)}
    J = {n: T[:3, :3] @ to_world(b.abs_pos) + T[:3, 3] for n, b in zip(names, sk.bones)}
    groups = {}
    for b, tgt in canon.items():
        if '@' in tgt:
            groups.setdefault(tgt, []).append(b)
    X = {}
    nv = 0
    for hand in ('RightHand', 'LeftHand'):
        fingers = sorted(k for k in groups if k.startswith(hand + '@') and not k.endswith('1a'))
        thumbs = sorted(k for k in groups if k.startswith(hand + '@') and k.endswith('1a'))
        if not fingers or not thumbs:
            continue

        def chains(ids):
            ids = set(ids)
            out = []
            for r in sorted(ids, key=lambda n: index[n]):
                if names[sk.bones[index[r]].parent] in ids:
                    continue
                ch, cur = [r], r
                while True:
                    kid = next((n for n in ids if names[sk.bones[index[n]].parent] == cur), None)
                    if kid is None:
                        break
                    ch.append(kid); cur = kid
                out.append(ch)
            return out

        fch = chains(sum((groups[k] for k in fingers), []))
        tch = chains(sum((groups[k] for k in thumbs), []))
        if not fch or not tch:
            continue
        tip = lambda ch: J[ch[-1]] + (J[ch[-1]] - J[ch[-2]]) * 0.8 if len(ch) > 1 else J[ch[-1]]
        # the palm's normal: the hand's own vertices are a slab; its thinnest direction
        hv = np.array([src.co[i] for i, w in enumerate(src.weights) if w.get(hand, 0) > 0.5])
        c = hv.mean(0)
        n = np.linalg.svd(hv - c, full_matrices=False)[2][-1]
        thumb = tch[0]
        idx = min(fch, key=lambda ch: np.linalg.norm(J[ch[0]] - J[thumb[0]]))   # the index finger: nearest the thumb

        def chain_x(ch, N, degs):
            M = np.eye(4); out = {}
            for k, b in enumerate(ch):
                d = (J[ch[k + 1]] if k + 1 < len(ch) else tip(ch)) - J[b]
                L = np.cross(d, N)
                if np.linalg.norm(L) < 1e-9:
                    L = np.cross(d, [0, 0, 1.0])
                Jk = (M @ np.append(J[b], 1))[:3]
                M = _rot_about(Jk, (M[:3, :3] @ L), degs[min(k, len(degs) - 1)]) @ M
                out[b] = M
            return out

        best = None
        for sgn in (1.0, -1.0):
            xs = chain_x(idx, sgn * n, spec['fingers'])
            t = (xs[idx[-1]] @ np.append(tip(idx), 1))[:3]
            dist = np.linalg.norm(t - tip(thumb))
            if best is None or dist < best[0]:
                best = (dist, sgn)
        N = best[1] * n
        for ch in fch:
            X.update(chain_x(ch, N, spec['fingers']))
        # the thumb turns across the palm, toward the index finger's root
        bt = None
        for sgn in (1.0, -1.0):
            xs = chain_x(thumb, sgn * N, spec['thumb'])
            t = (xs[thumb[-1]] @ np.append(tip(thumb), 1))[:3]
            dist = np.linalg.norm(t - J[idx[0]])
            if bt is None or dist < bt[0]:
                bt = (dist, xs)
        X.update(bt[1])
        nv += len(fch)
    if not X:
        return
    moved = 0
    for i, w in enumerate(src.weights):
        if not any(b in X for b in w):
            continue
        acc = np.zeros(3); tot = 0.0
        p = np.append(src.co[i], 1)
        for b, x in w.items():
            acc += x * ((X[b] @ p)[:3] if b in X else src.co[i]); tot += x
        if tot > 0:
            src.co[i] = acc / tot
            moved += 1
    log('grip: %d finger chains curled (%s / thumb %s deg), %d vertices' % (nv, spec['fingers'], spec['thumb'], moved))


def _cape(m, spec):
    """vertices of the cape parts -> the cape chain by height, the top blended into the bone it hung from"""
    chain, top_blend = spec['chain'], spec['top']
    idx = np.nonzero(np.isin(m.attrs['part'], spec['parts']))[0]
    z = m.co[idx, 2]
    top, hem = z.max(), z.min()
    for i, zz in zip(idx, z):
        old = {b: x for b, x in m.weights[i].items() if x > 0}
        t = (top - zz) / max(top - hem, 1e-6)
        f = t * (len(chain) - 1)
        k = min(int(f), len(chain) - 2); r = f - k
        w = {chain[k]: 1 - r, chain[k + 1]: r}
        if t < top_blend and old:
            s = t / top_blend
            w = {b: x * s for b, x in w.items()}
            tot = sum(old.values())
            for b, x in old.items():
                w[b] = w.get(b, 0) + (1 - s) * x / tot
        m.weights[i] = {b: x for b, x in w.items() if x > 1e-4}
    log('cape: %d vertices on %s' % (len(idx), ', '.join(chain)))


def _eyelid_material(m):
    """eyelid and lash triangles -> material 0 (the face animation's target texture, cells per eye), the rest -> the
    atlas: the opaque body slot 1, the hair cards' front faces (attrs 'hair') slot 2, the back copies of double-sided cards
    (attrs 'back') slot 3. In one slot with the body, a hair card drawn before the neck / scalp hid them behind its clear
    texels (holes at the back of the head and a missing neck, seen from behind, 9 Dec). Both slots show the
    atlas (one material, body.write_parts) but are their own draws, in slot order: the game's alpha test passes alpha > 4
    and writes depth, so a nearly clear texel of a hair card hides whatever is drawn after it behind it. Drawn first
    or mixed in with the rest, the back copies hid the face and the front cards (the sky showed through, grey streaks);
    drawn last they hide nothing"""
    lid = m.attrs.get('lid', np.zeros(len(m), int)); lash = m.attrs.get('lash', np.zeros(len(m), int))
    luv = m.attrs.get('lid_uv', np.zeros((len(m), 2))); lauv = m.attrs.get('lash_uv', np.zeros((len(m), 2)))
    TW, TH = LID_TEX
    vl, vs = lid[m.tri], lash[m.tri]
    is_lid = vl.min(1) > 0
    is_lash = ~is_lid & (vs.min(1) > 0)
    sel = is_lid | is_lash
    for t in np.nonzero(sel)[0]:
        for c in range(3):
            v = m.tri[t, c]
            x, y, w, h = RECT[lid[v]] if is_lid[t] else LASH[lash[v]]
            s_, t_ = np.clip(luv[v] if is_lid[t] else lauv[v], 0, 1)
            m.uv[t, c] = ((x + 1 + s_ * (w - 2)) / TW, 1 - (y + 1 + (1 - t_) * (h - 2)) / TH)
    back = m.attrs.get('back', np.zeros(len(m), int))[m.tri].min(1) > 0
    hair = m.attrs.get('hair', np.zeros(len(m), int))[m.tri].max(1) > 0
    m.mat = np.where(sel, 0, np.where(back, 3, np.where(hair, 2, 1)))
    m.images = [np.zeros((TH, TW, 4), np.uint8), m.images[0], m.images[0], m.images[0]]
    m.cutout = [False, m.cutout[0], m.cutout[0], m.cutout[0]]
    log('eyelids: %d lid and %d lash triangles on the face-animation texture' % (int(is_lid.sum()), int(is_lash.sum())))


# ---------------------------------------------------------------- the mod folder

def character_models(mod_dir):
    """mod.json body.models (game paths) and the rig file each uses -> [(game path, models/... file)]"""
    m = json.load(open(os.path.join(mod_dir, 'mod.json')))
    files = m.get('files', {})
    out = []
    for gp in (m.get('body') or {}).get('models') or sorted(files):
        if gp.startswith('obj/') and gp.endswith('.gmo') and gp in files:
            out.append((gp, files[gp]))
    return out


def _ex_section(Gm, rig, k, recipe, sheet, body, lidless, path, rel, log=log):
    """section k of the rig (EX Mode / second form) gets an NT body as section 0 does, worked on with the sections swapped
    (Gm.swap_section): the face sheet rewritten, the skin written to path (the install applies it the same way); returns
    the rig with the section's changes, swapped back. body: the section's NT body (bytes, or (body, lidless body))"""
    if isinstance(body, tuple):
        body, lk = body
        lidless = lk if lk is not None else lidless
    r = Gm.swap_section(rig, k)
    sheetless = True
    try:
        face.sheet_texture(Gm.Model(r))
        sheetless = False
    except StopIteration:
        pass
    if not sheetless:
        r, note = face.rewrite_rig(r, sheet)
        log('%s EX %d: %s' % (rel, k, note))
    one_mat = len(Gm.Model(Gm.own_body_slots(r)[0]).slots()['body']['materials']) < 2
    b = body
    if one_mat and lidless is not None:
        b = lidless() if callable(lidless) else lidless
    sk = Gm.skin_from_body(r, b, 'Dissidia NT: %s (EX %d)' % (recipe['name'], k))
    if os.path.isfile(path):                                # weapons put in before stay
        old = Gm.skin_from_bytes(open(path, 'rb').read())
        if old['slots'].get('weapons'):
            try:
                Gm.apply_weapons(Gm.apply_skin(r, sk), old)
                Gm.add_weapons(sk, {'slots': {'weapons': old['slots']['weapons']},
                                    'blobs': {kk: v for kk, v in old['blobs'].items() if kk.startswith('wep.')}})
            except Exception as ex:
                log('%s EX %d: old weapons left out (%s)' % (rel, k, ex))
    if not sheetless:
        r = face.shared_palette(r, sk, has_lids=bool((recipe.get('lids') or {}).get('caps')) and not one_mat)
    data = Gm.skin_to_bytes(sk)
    Gm.apply_skin(r, Gm.skin_from_bytes(data))
    open(path, 'wb').write(data)
    log('%s EX %d: skin %s' % (rel, k, os.path.basename(path)))
    return Gm.swap_section(r, k)


def save_skin(mod_dir, recipe, body_gmo, atlas_hd, lid_pics, strip, log=log, lidless=None, ex_bodies=None, material=None):
    """skins/<skin>/<stem>.skin for every model of the character (weapons already in a skin there stay), the face
    animation (rigs rewritten in place, sheet + eyelid texture on one palette), hd/1.png (the atlas at full size)"""
    import charmod_gmo as Gm
    from PIL import Image
    skin = recipe['skin']
    out = os.path.join(mod_dir, 'skins', skin)
    os.makedirs(out, exist_ok=True)
    hd = os.path.join(out, 'hd')
    if os.path.isdir(hd):
        import shutil
        shutil.rmtree(hd)
    if atlas_hd.shape[0] > 512:
        os.makedirs(hd, exist_ok=True)
        Image.fromarray(atlas_hd).save(os.path.join(hd, '1.png'))     # the body's 2nd texture (the 1st is the eyelids)
    if material is not None:                                           # its normal / metal / roughness, for the live lighting
        os.makedirs(hd, exist_ok=True)
        Image.fromarray(material).save(os.path.join(hd, '1_mat.png'))
    sheet = face.make_sheet(lid_pics, strip)
    done, rigs = [], {}
    for gp, rel in character_models(mod_dir):
        stem = os.path.splitext(os.path.basename(gp))[0]
        rig_path = os.path.join(mod_dir, rel)
        sheetless = b'_01a' not in open(rig_path, 'rb').read()
        if sheetless and recipe.get('face_sheet', True):      # no face sheet (the Manikin rigs, zako): not an NT body
            log('%s: no face sheet (_01a), left out' % rel)
            continue
        if sheetless and rel not in rigs:                    # a helmeted fighter (Garland, Golbez, Exdeath): no face animation to rewrite
            rigs[rel] = open(rig_path, 'rb').read()
            log('%s: no face sheet, rig kept as is' % rel)
        if rel not in rigs:
            rig, note = face.rewrite_rig(open(rig_path, 'rb').read(), sheet)
            rigs[rel] = rig
            log('%s: %s' % (rel, note))
        rig = rigs[rel]
        one_mat = len(Gm.Model(Gm.own_body_slots(rig)[0]).slots()['body']['materials']) < 2
        if one_mat and lidless is not None:              # (Sephiroth's 2p_a, Laguna): the body without the eyelid triangles
            lidless = lidless() if callable(lidless) else lidless
            log('%s: one body material, no eyelids' % rel)
        sk = Gm.skin_from_body(rig, lidless if one_mat and lidless is not None else body_gmo, 'Dissidia NT: %s' % recipe['name'])
        p = os.path.join(out, stem + '.skin')
        if os.path.isfile(p):                                  # weapons put in before stay
            old = Gm.skin_from_bytes(open(p, 'rb').read())
            if old['slots'].get('weapons'):
                try:
                    Gm.apply_weapons(Gm.apply_skin(rig, sk), old)
                    Gm.add_weapons(sk, {'slots': {'weapons': old['slots']['weapons']},
                                        'blobs': {k: v for k, v in old['blobs'].items() if k.startswith('wep.')}})
                except Exception as ex:
                    log('%s: old weapons left out (%s)' % (stem, ex))
        if not sheetless:
            rigs[rel] = face.shared_palette(rig, sk, has_lids=bool((recipe.get('lids') or {}).get('caps')) and not one_mat)
        data = Gm.skin_to_bytes(sk)
        Gm.apply_skin(rigs[rel], Gm.skin_from_bytes(data))     # it must apply to the rig
        open(p, 'wb').write(data)
        done.append(gp)
        for k in range(1, Gm.mesh_sections(rigs[rel])):       # the EX Mode / second form sections: <stem>.ex<k>.skin
            rigs[rel] = _ex_section(Gm, rigs[rel], k, recipe, sheet, ex_bodies(k) if ex_bodies else body_gmo,
                                    lidless, os.path.join(out, '%s.ex%d.skin' % (stem, k)), rel, log)
    for rel, rig in rigs.items():
        open(os.path.join(mod_dir, rel), 'wb').write(rig)
    md = json.load(open(os.path.join(mod_dir, 'mod.json')))
    body = md.setdefault('body', {})
    body['skin'] = skin
    if recipe.get('lighting'):                             # live lighting in the native build (charmod_light: normals + lit FX draw)
        body['lighting'] = recipe['lighting']
    body['models'] = sorted(set(body.get('models') or []) | set(done))
    json.dump(md, open(os.path.join(mod_dir, 'mod.json'), 'w'), indent=1)
    log('skin %s: %d models' % (skin, len(done)))
    return done


def weapon_pictures(nt, path, recipe):
    """an NT weapon package -> (g1m.Model, colour picture, material map or None). The picture gets the body's bakes
    (occlusion, metal, relief: bake_maps); with live lighting the relief is lit instead and the material map (normal,
    metal, roughness: prep.material_pic, half size) goes to the weapon's lit draw (package)"""
    from types import SimpleNamespace
    pkg = gmpk_split(nt.read(path))
    model = g1m.Model([b for t, b in pkg if t == 'g1m'][0])
    tex = [b for t, b in pkg if t == 'g1t'][0]
    sub = next(s_ for s_ in model.submeshes if s_.lod == 0)
    kinds = {}
    for t in sub.textures:
        kinds.setdefault(t['kind'], t['id'])                  # the first of each kind (the colour picture as before)
    pic = g1t.decode(tex, kinds[1])
    maps = {k: v for k, v in kinds.items() if k in (2, 3, 5)}
    live = bool(recipe.get('lighting'))
    dec = lambda i: g1t.decode(tex, i)
    relief = 0.0 if live else recipe.get('relief', 0)
    if maps and (recipe.get('ao', 0) or recipe.get('metal', 0) or relief):
        pics = {0: pic}
        prep.bake_maps([SimpleNamespace(images=[0], maps=maps)], pics, dec, recipe.get('ao', 0), recipe.get('metal', 0), relief,
                       log=lambda *a: None)
        pic = pics[0]
    h, w = pic.shape[:2]
    mat = prep.material_pic(maps, dec, (max(1, h // 2), max(1, w // 2))) if live else None
    return model, pic, mat


def build_weapons(nt, mod_dir, recipe, log=log):
    """the recipe's NT weapons into every model's skin (the body stays); a weapon reaching past a model's position
    range is made a little smaller about its hand until it fits"""
    import re
    import charmod_gmo as Gm
    from . import weapons as W
    from .body import write_parts
    spec_w = recipe['weapons']
    items = {}
    for k, path in spec_w['items'].items():
        model, pic, _mat = weapon_pictures(nt, path, recipe)
        items[k] = W.nt_weapon(model, pic)
        log('weapon %s: %d vertices, %d triangles' % (k, len(items[k].co), len(items[k].tri)))
    rig_main = open(os.path.join(mod_dir, recipe['rig']), 'rb').read()
    S = W.Slots(rig_main)
    for step in spec_w['slots']:
        if step[0] == 'fit':
            S.fit(step[1], items[step[2]], log=log)
        elif step[0] == 'best':                            # ('best', slot): whichever NT item fits the old weapon best
            S.fit_best(step[1], items, log=log)
        elif step[0] == 'copy':
            S.copy_slot(step[1], step[2], step[3])
        elif step[0] == 'gun':
            S.gun(step[1], step[2], log=log, search=not spec_w.get('gun'), params=tuple(spec_w.get('gun') or ()))
        elif step[0] == 'double':
            S.fit(step[1], W.double_blade(items[step[2]]), log=log)
        if step[0] in ('fit', 'best', 'gun', 'double'):
            S.match_length(step[2] if step[0] == 'gun' else step[1], log=log)   # the retail weapon's reach (tip to tip): the fit matches shape, not length
    slots = list(S.new)
    skin_dir = os.path.join(mod_dir, 'skins', recipe['skin'])
    shrunk = {s_: 1.0 for s_ in slots}
    for attempt in range(10):
        ex = write_parts(rig_main, {S.slots[s_][0]: S.new[s_] for s_ in slots}, 'ntwep')
        over, done = {}, 0
        for gp, rel in character_models(mod_dir):
            stem = os.path.splitext(os.path.basename(gp))[0]
            p = os.path.join(skin_dir, stem + '.skin')
            if not os.path.isfile(p):
                continue
            rig = open(os.path.join(mod_dir, rel), 'rb').read()
            spec = W.weapon_spec(Gm, rig, slots)
            try:
                data = W.save(Gm, rig, ex, spec, Gm.skin_from_bytes(open(p, 'rb').read()))
            except Exception as e:
                for part, x in re.findall(r"(?:wep\.)?(wep\d+)(?:\.part)?: pos\w* outside the rig.s range by ([0-9.]+)", str(e)):
                    over[part] = max(over.get(part, 0), float(x))
                if not over:
                    raise
                continue
            open(p, 'wb').write(data)
            done += 1
            for k in range(1, Gm.mesh_sections(rig)):             # the EX sections' weapons (the same slots, swapped in)
                pk = os.path.join(skin_dir, '%s.ex%d.skin' % (stem, k))
                if not os.path.isfile(pk):
                    continue
                rk = Gm.swap_section(rig, k)
                try:
                    dk = W.save(Gm, rk, ex, W.weapon_spec(Gm, rk, slots), Gm.skin_from_bytes(open(pk, 'rb').read()))
                    open(pk, 'wb').write(dk)
                except Exception as e:
                    log('%s EX %d: weapons left out (%s)' % (stem, k, str(e)[:120]))
        if not over:
            break
        for part, x in over.items():
            k = 0.97 / (1.0 + x)
            shrunk[part] *= k
            S.shrink(part, k)
        log('smaller to fit the models\' range: %s' % ', '.join('%s %d%%' % (k_, round(v * 100)) for k_, v in shrunk.items() if v < 1))
    log('weapons %s in %d skins' % (', '.join(slots), done))
    return slots


def weapon_hd(nt, mod_dir, recipe, built_obj_dir, textures_dir, log=log):
    """the weapons' NT pictures at full size as texture-pack replacements of the built models' weapon textures.
    -> {texture-pack id: material map} of those that have one (live lighting only)"""
    import charmod_gmo as Gm
    import charmod_gim as gim
    import texpack_id as TP
    from PIL import Image
    from . import weapons as W
    pics = []
    for k, path in recipe['weapons']['items'].items():
        _model, p, mat = weapon_pictures(nt, path, recipe)
        p[..., 3] = np.where(p[..., 3] >= 128, 255, 0)
        pics.append((p, mat))
    os.makedirs(textures_dir, exist_ok=True)
    seen, mats = set(), {}
    for f in sorted(os.listdir(built_obj_dir)):
        if not f.endswith('.gmo'):
            continue
        m = Gm.Model(open(os.path.join(built_obj_dir, f), 'rb').read())
        body = set(m.slots()['body']['textures'])
        weps = sorted({t for i, p in enumerate(m.parts) if p.name.startswith('wep')
                       for mt in m.part_materials(i) for t in m.mat_textures(mt)} - body)
        for t in weps:
            if m.texs[t].first(Gm.FILE_IMAGE) is None:   # kept in another file (assist / _w models)
                continue
            raw = m.texture_image(t)
            tid = TP.gim_id(raw[4:])[0]
            if tid in seen:
                continue
            rgba = gim.decode(raw[4:])
            h, w = rgba.shape[:2]
            best = None
            for p, mat in pics:
                if abs(p.shape[1] / p.shape[0] - w / h) > 0.01:
                    continue
                small = np.array(Image.fromarray(p).resize((w, h), Image.BILINEAR)).astype(float)
                d = np.abs(small[..., :3] - rgba[..., :3].astype(float)).mean()
                if best is None or d < best[0]:
                    best = (d, p, mat)
            if best is None or best[0] > 40:
                continue
            Image.fromarray(best[1]).save(os.path.join(textures_dir, '%016x.png' % tid))
            seen.add(tid)
            if best[2] is not None:
                mats[tid] = best[2]
    log('weapon pictures at full size: %d (%d with a material map)' % (len(seen), len(mats)))
    return mats


def build(nt_root, mod_dir, recipe, weapons=True):
    from .body import write_body
    t0 = time.time()
    nt = NTArchive(nt_root)
    rig = open(os.path.join(mod_dir, recipe['rig']), 'rb').read()
    mesh, lid_pics, strip, rep = fit_body(nt, recipe, rig)
    atlas = mesh.images[1]
    material = getattr(mesh, 'extra_atlas', None)
    gmo = write_body(rig, mesh)
    log('body model written (%.1f s)' % (time.time() - t0))
    flat = mesh.copy()                                   # for a model whose body has one material (no eyelid texture): no lids
    keep = flat.mat != 0
    flat.tri, flat.uv, flat.mat = flat.tri[keep], flat.uv[keep], flat.mat[keep]
    ex_bodies = {}
    for k, over in sorted((recipe.get('ex') or {}).items()):   # NT's own form for an EX Mode / second form section
        import charmod_gmo as Gm
        rk = Gm.swap_section(rig, k)
        rek = {**recipe, **over}
        mk, _lp, _st, _rep = fit_body(nt, rek, rk)
        gk = write_body(rk, mk)
        fk = mk.copy()
        kk = fk.mat != 0
        fk.tri, fk.uv, fk.mat = fk.tri[kk], fk.uv[kk], fk.mat[kk]
        ex_bodies[k] = (gk, write_body(rk, fk))
        hdk = os.path.join(mod_dir, 'skins', recipe['skin'], 'hd_ex%d' % k)
        import shutil
        shutil.rmtree(hdk, ignore_errors=True)
        if mk.images[1].shape[0] > 512:
            from PIL import Image
            os.makedirs(hdk, exist_ok=True)
            Image.fromarray(mk.images[1]).save(os.path.join(hdk, '1.png'))
        log('EX %d: %s body written (%.1f s)' % (k, over.get('package', '?').split('/')[-1], time.time() - t0))
    save_skin(mod_dir, recipe, gmo, atlas, lid_pics, strip, lidless=lambda: write_body(rig, flat), material=material,
              ex_bodies=(lambda k: ex_bodies.get(k, (gmo, None))) if ex_bodies else None)
    if weapons and recipe.get('weapons'):
        build_weapons(nt, mod_dir, recipe)
    log('done (%.1f s)' % (time.time() - t0))


def main():
    a = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    a.add_argument('--nt', required=True, help='the Dissidia NT install (or a folder with the files the build needs)')
    a.add_argument('--mod', required=True, help='the mod folder (mod.json + models/)')
    a.add_argument('--recipe', default='lightning', choices=sorted(RECIPES))
    a.add_argument('--tex', type=int, help='body texture size (default: the recipe\'s)')
    a.add_argument('--no-weapons', action='store_true', help='leave the weapons as they are')
    a.add_argument('--weapon-hd', nargs=2, metavar=('OBJ_DIR', 'TEXTURES_DIR'),
                   help='after charmod build: the weapons\' full-size pictures for the built models in OBJ_DIR')
    a.add_argument('--package', metavar='OUT_DIR',
                   help='after the build: the installable folder OUT_DIR/<mod name>/ (charmod.py package) with the weapons\' '
                        'full-size pictures in its install/textures/ (needs --disc)')
    a.add_argument('--disc', help='the 012 disc folder (disc0), for --package')
    args = a.parse_args()
    if args.package and not args.disc:
        a.error('--package needs --disc')
    if args.weapon_hd:
        weapon_hd(NTArchive(args.nt), args.mod, RECIPES[args.recipe], *args.weapon_hd)
        return
    r = dict(RECIPES[args.recipe])
    if args.tex:
        r['tex'] = args.tex
    build(args.nt, args.mod, r, weapons=not args.no_weapons)
    if args.package:
        package(args.nt, args.mod, r, args.disc, args.package)


def package(nt_dir, mod_dir, recipe, disc, out_dir):
    """charmod.py package of the built mod folder -> out_dir/<name>/{mod.json, install/}, then the weapons' full-size pictures
    as texture-pack replacements in install/textures/ (weapon_hd over the packaged install/obj/)"""
    import subprocess
    mod_dir = os.path.abspath(mod_dir)
    name = os.path.basename(mod_dir.rstrip(os.sep))
    dest = os.path.join(os.path.abspath(out_dir), name)
    if os.path.exists(dest):
        import shutil
        shutil.rmtree(dest)
    env = dict(os.environ, CHARMOD_SRC=os.path.dirname(mod_dir))
    subprocess.run([sys.executable, os.path.join(TOOLS, 'charmod.py'), '--disc', disc, 'package', name, os.path.abspath(out_dir)],
                   env=env, check=True)
    if recipe.get('weapons'):
        inst = os.path.join(dest, 'install')
        mats = weapon_hd(NTArchive(nt_dir), mod_dir, recipe, os.path.join(inst, 'obj'), os.path.join(inst, 'textures'))
        if mats:
            weapon_fx(inst, name, recipe, mats)
    obj = os.path.join(dest, 'install', 'obj')
    for dst, src in (recipe.get('same_model') or {}).items():   # a costume whose own build does not draw: the main build in its place
        import shutil
        shutil.copyfile(os.path.join(obj, os.path.basename(src)), os.path.join(obj, os.path.basename(dst)))
        log('package: %s = %s' % (dst, src))
    same = {os.path.basename(d): os.path.basename(s) for d, s in (recipe.get('same_model') or {}).items()}
    if recipe.get('fill_costumes', True):   # a costume model with no NT body of its own (no face sheet: Squall's SeeD uniform): the 1p build of its kind
        import re as _re
        import shutil
        for gp in recipe['mod'].get('models') or []:
            b = os.path.basename(gp)
            src = _re.sub(r'_\dp(_|\.)', r'_1p\1', b)
            if not os.path.exists(os.path.join(obj, b)) and src != b and os.path.exists(os.path.join(obj, src)):
                shutil.copyfile(os.path.join(obj, src), os.path.join(obj, b))
                same[b] = src
                log('package: %s = %s (no NT body of its own)' % (b, src))
    write_lods(obj, disc, same)
    log('package: %s' % dest)


def weapon_fx(inst, name, recipe, mats):
    """the weapons' live-lighting draws (lit/<name>/w<k>, matched by their texture-pack ids) and material maps into the
    package's fx_shaders (nt_mod.merge_fx takes them into <mods>/fx_shaders with the body's)"""
    import charmod_light as LT
    from PIL import Image
    fx = os.path.join(inst, 'fx_shaders')
    mp = os.path.join(fx, 'manifest.json')
    if not os.path.isfile(mp):                               # no body draws: lighting is off in this build
        return
    man = json.load(open(mp))
    hexes = {'%016x' % t: m for t, m in mats.items()}
    files = {h: LT.mat_file(name, h) for h in hexes}
    man['draws'] = [d for d in man['draws'] if not d.get('name', '').startswith('lit/%s/w' % name)] + \
        LT.fx_draws(name, list(mats), LT.settings({'lighting': recipe['lighting']}), files, tag='w')
    for h, m in hexes.items():
        os.makedirs(os.path.dirname(os.path.join(fx, files[h])), exist_ok=True)
        Image.fromarray(m).save(os.path.join(fx, files[h]))
    json.dump(man, open(mp, 'w'), indent=1)
    log('weapons lit live: %d texture%s' % (len(mats), '' if len(mats) == 1 else 's'))


def write_lods(obj_dir, disc, same=None):
    """A far-distance stand-in (.lod, tools/model_lod.py) next to every replaced fighter body model: the runtime draws the retail
    model while the fighter is small on screen (Settings > Mods > HD Models: Simple When Far)"""
    import re
    import charmod
    import model_lod
    d = charmod.Disc(disc)
    for name in sorted(os.listdir(obj_dir)):
        if not re.fullmatch(r'p_[a-z]{3}\d{3}_\dp\.gmo', name):
            continue
        retail = d.try_read('obj/' + (same or {}).get(name, name))   # a copied model stands in for the retail model it was built from
        if not retail:
            continue
        import tempfile
        with tempfile.NamedTemporaryFile(suffix='.gmo', delete=False) as t:
            t.write(retail)
        try:
            data, info = model_lod.build(os.path.join(obj_dir, name), t.name)
        except SystemExit as e:
            log('lod: %s skipped (%s)' % (name, e))
            continue
        finally:
            os.unlink(t.name)
        with open(os.path.join(obj_dir, name[:-4] + '.lod'), 'wb') as f:
            f.write(data)
        log('lod: %s (%d stand-in draws, %d KB)' % (name, info['draws'], info['bytes'] // 1024))


if __name__ == '__main__':
    main()
