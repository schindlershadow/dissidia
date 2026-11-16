"""Build a 012 character mod from Dissidia NT: the character's NT model (body + extra parts) fitted onto the 012
character's skeleton and saved as a skin of a retail-kind mod folder, the face animation made for the NT eyelids, and
(optionally) the NT weapons. Everything is read from the player's own NT install; nothing of NT ships with the tools.

    python3 -m ntmod.build --nt "<...>/DISSIDIA FINAL FANTASY NT Free Edition" --mod <mods>/lightning-nt --recipe lightning

The mod folder holds the 012 models it changes (models/<name>.gmo, copied from the game by charmod) and gets
skins/<skin>/<model>.skin + skins/<skin>/hd/ (texture pack pictures); its mod.json is set to use the skin.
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

# Lightning (NT p_tht100 -> 012 gst130). Bone names: the NT skeleton's bone_<id> -> the canonical names the fit maps.
LIGHTNING = {
    'name': 'Lightning',
    'package': 'character/p_tht100_1p1c/p_tht100_1p1c.gmpk',
    'g1m': {'skeleton': 0, 'body': 1, 'extra': [2]},           # G1Ms in the package, in file order (skeleton, body, p1, p2)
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
    'drop': [18, 22, 24, 45],              # inside of the mouth, the eye overlay shells, a duplicate lash card
    'hair': {'texture': 25, 'tint': [0.68, 0.54, 0.48]},
    'face': {'texture': 21, 'part': 16,
             'keep': [(350, 230, 680, 380), (410, 420, 610, 580), (225, 290, 305, 390), (715, 290, 795, 390)]},
    'lashes': [39],
    'lids': {'caps': [21, 23], 'line': 0.6, 'ink': 0.35, 'lift': 0.6},
    'tags': {1: 'bone_401'},               # the sword holster
    'rebind': {1: {'case1': 0.35, 'l_femur': 0.65}},
    'cape': {'parts': [19], 'chain': ['mant_1d', 'mant_1c', 'mant_1b', 'mant_1a'], 'top': 0.15},
    'rig': 'models/p_gst130_1p.gmo',
    'tex': 4096,
    'skin': 'nt',
}
RECIPES = {'lightning': LIGHTNING}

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
    hair, fc = recipe['hair'], recipe['face']
    pics[hair['texture']], gain = prep.hair_tint(pics[hair['texture']], hair['tint'])
    for m in meshes:
        if m.images[0] == hair['texture']:
            m.cutout = [True]
    lash_meshes = [m for m in meshes if m.attrs['part'][0] in recipe['lashes']]
    lash_pic = pics[lash_meshes[0].images[0]]
    prep.resolve_pictures(meshes, pics)
    strip = prep.lashes(meshes, set(recipe['lashes']), lash_pic)
    face_pic = prep.scalp(pics[fc['texture']], pics[hair['texture']], fc['keep'])
    for m in meshes:                                         # the face's meshes show the baked picture
        if m.images[0] is pics[fc['texture']]:
            m.images = [face_pic]
    prep.tag(meshes, recipe['tags'])
    lc = recipe['lids']
    lid_pics = prep.lids(meshes, lc['caps'], fc['part'], lc['line'], lc['ink'], lc['lift'], log=log)
    src = Mesh.join(meshes)
    log('source: %d vertices, %d triangles, %d pictures (%.1f s)' % (len(src), len(src.tri), len(src.images), time.time() - t0))
    # skeleton frames
    names, gmo_pos = _rig_frame(rig_bytes)
    G = lambda n: to_world(gmo_pos[n])
    canon = {k: v for k, v in recipe['canonical'].items()}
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
    co, gw = F.carry(src.co, cw, maps)
    src.co, src.weights = co, gw
    # joints in the armature (GMO) space
    from .mesh import from_world
    gco = from_world(co)
    used = set().union(*gw)
    F.joints(gco, src.weights, lambda n: gmo_pos[n], lambda *b: all(x in used for x in b))
    log('fitted onto the game skeleton (%.1f s)' % (time.time() - t0))
    F.atlas(src, tex_size)
    log('%dx%d texture (%.1f s)' % (tex_size, tex_size, time.time() - t0))
    _cape(src, recipe['cape'])
    for k, ws in recipe['rebind'].items():
        sel = np.nonzero(src.attrs['tag'] == k)[0]
        for i in sel:
            src.weights[i] = dict(ws)
        log('rebind: %d vertices -> %s' % (len(sel), ws))
    _eyelid_material(src)
    return src, lid_pics, strip, {'gain': gain.tolist()}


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
    atlas (material 1)"""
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
    m.mat = np.where(sel, 0, 1)
    m.images = [np.zeros((TH, TW, 4), np.uint8), m.images[0]]
    m.cutout = [False, m.cutout[0]]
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


def save_skin(mod_dir, recipe, body_gmo, atlas_hd, lid_pics, strip, log=log):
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
    sheet = face.make_sheet(lid_pics, strip)
    done, rigs = [], {}
    for gp, rel in character_models(mod_dir):
        stem = os.path.splitext(os.path.basename(gp))[0]
        rig_path = os.path.join(mod_dir, rel)
        if rel not in rigs:
            rig, note = face.rewrite_rig(open(rig_path, 'rb').read(), sheet)
            rigs[rel] = rig
            log('%s: %s' % (rel, note))
        rig = rigs[rel]
        sk = Gm.skin_from_body(rig, body_gmo, 'Dissidia NT: %s' % recipe['name'])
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
        rigs[rel] = face.shared_palette(rig, sk)
        data = Gm.skin_to_bytes(sk)
        Gm.apply_skin(rigs[rel], Gm.skin_from_bytes(data))     # it must apply to the rig
        open(p, 'wb').write(data)
        done.append(gp)
    for rel, rig in rigs.items():
        open(os.path.join(mod_dir, rel), 'wb').write(rig)
    md = json.load(open(os.path.join(mod_dir, 'mod.json')))
    body = md.setdefault('body', {})
    body['skin'] = skin
    body['models'] = sorted(set(body.get('models') or []) | set(done))
    json.dump(md, open(os.path.join(mod_dir, 'mod.json'), 'w'), indent=1)
    log('skin %s: %d models' % (skin, len(done)))
    return done


def build(nt_root, mod_dir, recipe):
    from .body import write_body
    t0 = time.time()
    nt = NTArchive(nt_root)
    rig = open(os.path.join(mod_dir, recipe['rig']), 'rb').read()
    mesh, lid_pics, strip, rep = fit_body(nt, recipe, rig)
    atlas = mesh.images[1]
    gmo = write_body(rig, mesh)
    log('body model written (%.1f s)' % (time.time() - t0))
    save_skin(mod_dir, recipe, gmo, atlas, lid_pics, strip)
    log('done (%.1f s)' % (time.time() - t0))


def main():
    a = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    a.add_argument('--nt', required=True, help='the Dissidia NT install (or a folder with the files the build needs)')
    a.add_argument('--mod', required=True, help='the mod folder (mod.json + models/)')
    a.add_argument('--recipe', default='lightning', choices=sorted(RECIPES))
    a.add_argument('--tex', type=int, help='body texture size (default: the recipe\'s)')
    args = a.parse_args()
    r = dict(RECIPES[args.recipe])
    if args.tex:
        r['tex'] = args.tex
    build(args.nt, args.mod, r)


if __name__ == '__main__':
    main()
