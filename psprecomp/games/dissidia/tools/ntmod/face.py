"""The face animation for the NT eyelids and lashes (TexAnm): the rig's eye groups rewritten for a 512 x 256 target,
cell sheets of their own, and the sheets and the skin's eyelid texture on one palette (the animation copies raw palette
indices). Was nt_facesheet.py / nt_facepal.py.

Retail: each fighter's face texture gets small eye / mouth rectangles repainted from a cell sheet (target p_<code>_01,
source p_<code>_01a). The groups are named per model: left / right, EYE1 / EYE2, EYE / COPY, or a single EYE (or left)
for both eyes; lip / LIP is the mouth; others (Cloud's WEP, Vaan's tue) animate other textures and are left alone.
Here the target is the NT eyelid texture (512 x 256):
  left eye  target (0, 0, 256, 128)     right eye target (256, 0, 256, 128)     a single eye group: (0, 0, 512, 128)
  in a cell: rows 0..71 the eyelid (the NT eye shell), rows 72..99 the lashes of the open eye (NT's lash
  cards), rows 100..127 their copy on the shut lid (prep.close_lashes): a cell shows one of the two
  lid states (share of the eye opening the upper lid covers): open 0, angry 0.25, half 0.5 (looking down, smiling),
  pain 0.65, closed 1 (from half on the lash line lies near the closed one: the shut copy)
  each eye group has a sheet of its own (the first p_<code>_01a, the second a new texture p_<code>_01b), 512 x 512, its
  cells 256 x 128 at u 0 / 256, v 0 / 128 / 256 / 384; a single eye group's 512 x 128 cells (both eyes) are in 01a
  at u 0. Cell origins are 5-bit multiples of 16 (< 512), so a sheet holds at most 8 eye cells (4 for both eyes).
  The retail patterns are kept (names, timings); each retail cell gets a lid state from the names of the patterns that
  show it (DEFAULT / OPEN, CLOSE / SHUT, PAIN, ANGRY, DOWN, SMILE; a BLINK's first cell is the closed one), else
  from the named cell of the same group that looks most like it in the retail sheet (the EX patterns). Looking aside
  (LEFT, LEFTUP, ...) is the open lid. The lips get the unused corner (480, 224, 32, 32) of the target, and their cells
  are marker cells in the second sheet (MARKERS, one solid colour per mouth shape of ntmod.mouth: the retail cells mapped
  by the same rules, mouth.LIP_NAMES); the runtime reads the corner to pick the mouth copy (mouth.write_face).
"""
import copy
import struct

import numpy as np
from PIL import Image

import charmod_gim as gim
import charmod_gmo as G

CW, CH, LID, LASH = 256, 128, 72, 28
SPARE = (480, 224, 32, 32)
COVER = {'open': 0.0, 'angry': 0.25, 'half': 0.5, 'pain': 0.65, 'closed': 1.0}
NAME_STATE = (('DEFAULT', 'open'), ('OPEN', 'open'), ('CLOSE', 'closed'), ('SHUT', 'closed'), ('PAIN', 'pain'),
              ('ANGRY', 'angry'), ('DOWN', 'half'), ('SMILE', 'half'), ('LEFT', 'open'), ('RIGHT', 'open'), ('UP', 'open'))
EYE_SLOTS = [(0, 0), (0, 128), (0, 256), (0, 384), (256, 0), (256, 128), (256, 256), (256, 384)]
BOTH_SLOTS = [(0, 0), (0, 128), (0, 256), (0, 384)]
SHEET2 = '_01b'
MARKERS = [(256 + 32 * k, 384) for k in range(8)]        # in the second sheet: free in both layouts (an eye uses <= 5 cells)
LASH_RGB, LASH_STEP = (30, 20, 18), 51                    # one dark lash colour, its alpha in steps of this
MARK_RGB = [(255, 0, 0), (0, 255, 0), (0, 0, 255), (255, 255, 0), (255, 0, 255), (0, 255, 255), (255, 128, 0), (128, 0, 255)]


def leaf_str(p):
    s = p[:p.index(b'\0')].decode('latin-1')
    return s, (len(s) + 1 + 3) & ~3


def cell(u, v, lo, hi):
    return (hi << 22) | (lo << 12) | ((v // 16) << 7) | ((u // 16) << 2)


def _str_leaf(s, rest=b''):
    b = s.encode('latin-1') + b'\0'
    return b + b'\0' * (-len(b) % 4) + rest


def _groups(mm):
    """the TexAnm groups: [{'chunk', 'label', 'target', 'tex', 'rect', 'source', 'pats': [(leaf, name, words)]}]"""
    ta = next((c for c in mm.children if c.type == 0x0F and c.name == 'TexAnm'), None)
    out = []
    for g in [c for c in ta.children if c.type == 0x0F] if ta else []:
        e = {'chunk': g, 'label': g.name.split('_', 1)[1] if '_' in g.name else g.name, 'pats': []}
        for leaf in [c for c in g.children if c.type == 0x80F1]:
            st, at = leaf_str(leaf.payload)
            if st.startswith('target:'):
                e['target'], e['tex'], e['rect'] = leaf, st[7:], struct.unpack_from('<4I', leaf.payload, at)
                e['target_rest'] = leaf.payload[at + 16:]
            elif st.startswith('source:'):
                e['source'], e['source_name'], e['source_rest'] = leaf, st[7:], leaf.payload[at:]
            elif st[:1].isdigit():
                n = (len(leaf.payload) - at) // 4
                e['pats'].append((leaf, st.split('_', 1)[1] if '_' in st else st, list(struct.unpack_from('<%dI' % n, leaf.payload, at))))
        out.append(e)
    return out


def _base(name):
    return name.rsplit('.', 1)[0].lower()


def _eye_groups(gs):
    """-> (eye groups in order, the face texture they repaint, lip groups); [] when the model has none"""
    eyes = [g for g in gs if g['label'].upper().startswith('EYE') or g['label'].lower() in ('left', 'right', 'copy')]
    if not eyes:
        return [], None, []
    face = _base(eyes[0]['tex'])
    eyes = [g for g in eyes if _base(g['tex']) == face]
    lips = [g for g in gs if g not in eyes and g['label'].upper().startswith('LIP') and _base(g['tex']) == face]
    if len(eyes) == 2 and eyes[0]['label'].lower() == 'right':
        eyes = eyes[::-1]                                       # left first: the left eye's cells, x 0 of the target
    return eyes[:2], face, lips


def _cells_of(w):
    return None if w & 3 else (((w >> 2) & 31) * 16, ((w >> 7) & 31) * 16)


def _states(g, retail_sheet, names=NAME_STATE, fallback='open'):
    """retail cell (u, v) -> lid state, for one eye group (or mouth shape, for the LIP group with mouth.LIP_NAMES)"""
    st, blink = {}, {}
    for _, name, words in g['pats']:
        cs = [c for c in map(_cells_of, words) if c is not None]
        up = name.upper()
        if 'BLINK' in up and len(cs) >= 2:
            blink.setdefault(cs[0], 'closed')
            blink.setdefault(cs[1], 'open')
            continue
        hit = next((s for k, s in names if k in up), None)
        if hit and len(set(cs)) == 1:
            st[cs[0]] = hit
    for c, s in blink.items():                                  # a blink closes the eye: its first cell is closed, even where
        if s == 'closed' or c not in st:                        # DOWN shows the same picture (Warrior of Light, Cecil, Bartz)
            st[c] = s
    every = {c for _, _, words in g['pats'] for c in map(_cells_of, words) if c is not None}
    rest = every - set(st)
    if rest and st and retail_sheet is not None:            # the EX patterns' cells: the named one they look most like
        x, y, w, h = g['rect']
        def pic(c):
            a = retail_sheet[c[1]:c[1] + h, c[0]:c[0] + w, :3].astype(np.float32)
            return a if a.shape[:2] == (h, w) else None
        known = [(c, pic(c)) for c in st]
        known = [(c, p) for c, p in known if p is not None]
        for c in rest:
            p = pic(c)
            if p is None or not known:
                st[c] = fallback
                continue
            st[c] = st[min(known, key=lambda k: float(((k[1] - p) ** 2).mean()))[0]]
    for c in rest:
        st.setdefault(c, fallback)
    return st


def lid_cells(lid_pics, lash_rgba):
    """lid_pics {1: (float RGBA HxW picture, info), 2: ...} (prep.lids), lash_rgba the lash strip (uint8) ->
    {(eye 0 / 1, state): 256 x 128 RGBA uint8} for every state in COVER"""
    if 1 not in lid_pics or 2 not in lid_pics:   # no eyelid caps found (survey): flat skin-coloured lids, so a blink still covers the eye
        flat = np.ones((64, 128, 4)) * np.array([0.86, 0.69, 0.58, 1.0])
        lid_pics = {1: (flat, None), 2: (flat, None), **lid_pics}
    if lash_rgba is None:                   # no lash cards (lashes painted on the face): an empty, see-through strip
        lash_rgba = np.zeros((8, 8, 4), np.uint8)
    lash = np.asarray(Image.fromarray(lash_rgba).convert('RGBA').resize((CW, LASH), Image.LANCZOS)).copy()
    lash[..., :3] = LASH_RGB                # one dark lash colour: the strip's see-through pixels are white, and filtering
                                            # blended that into the lash edges (pale lashes); alpha alone carries the shapes
    lash[..., 3] = (lash[..., 3].astype(int) + LASH_STEP // 2) // LASH_STEP * LASH_STEP   # (each step has a palette entry of its own:
                                            # sheet_palette; on / off, the lower lashes were a row of black blocks)
    out = {}
    for eye in (0, 1):
        lp = Image.fromarray((np.clip(lid_pics[eye + 1][0], 0, 1) * 255 + 0.5).astype(np.uint8), 'RGBA')
        info = lid_pics[eye + 1][1]
        lid = np.asarray(lp.resize((CW, LID), Image.LANCZOS)).copy()
        lid[..., 3] = 255
        shut_copy = bool(info and info.get('shut_lashes'))
        for state, cover in COVER.items():
            c = np.zeros((CH, CW, 4), np.uint8)
            c[LID:, :, :3] = np.concatenate([lash, lash])[..., :3]   # hidden lashes: see-through, same colour
            if shut_copy and cover >= 0.5:
                c[LID + LASH:] = lash
            elif cover < 1:
                c[LID:LID + LASH] = lash
            # nt_lidpic.py's sidecar: rows of the eye opening's top / the lash line / its bottom in the lid picture. A
            # half-closed cell then covers that share of the OPENING (not of the whole shell) and ends with the lash line:
            # the picture is slid up so the line sits at the cell's lower edge, the upper-lid skin above it.
            if info and 0 < cover < 1:
                sy = LID / lp.size[1]
                top, line, low = info['top'] * sy, info['line'] * sy, info['low'] * sy
                rows = int(round(top + cover * (low - top)))
                end = min(LID, int(round(line)) + 3)                    # the line and a little of the lid margin under it
                start = end - rows
                part = lid[max(0, start):end]
                if start < 0:
                    part = np.concatenate([np.repeat(lid[:1], -start, 0), part], 0)
                c[0:rows] = part
            else:
                rows = int(round(LID * cover))
                c[0:rows] = lid[:rows]
            out[(eye, state)] = c
    return out


def make_sheet(lid_pics, lash_rgba):
    """the lid cells (lid_cells); rewrite_rig lays them out on the sheets each rig's eye groups need"""
    return lid_cells(lid_pics, lash_rgba)


def _sheet_textures(m):
    return [i for i, x in enumerate(m.texs) if b'_01a' in x.children[0].payload or SHEET2.encode() in x.children[0].payload]


def sheet_texture(m):
    return next(i for i, x in enumerate(m.texs) if b'_01a' in x.children[0].payload)


def _add_sheet(m, first):
    """a second sheet texture (a copy of `first`, named ..._01b), appended after the last texture -> its index"""
    t = copy.deepcopy(m.texs[first])
    old = t.children[0].payload.split(b'\0')[0].decode('latin-1')
    t.children[0].payload = _str_leaf(old.replace('_01a', SHEET2))
    t.name = (m.texs[first].name or 'texture') + 'b'
    kids = m.mm.children
    i = max(k for k, c in enumerate(kids) if c.type == m.texs[first].type)
    kids.insert(i + 1, t)
    m.texs = m.mm.find(G.C.TEXTURE)
    return next(k for k, x in enumerate(m.texs) if x is t), t.children[0].payload.split(b'\0')[0].decode('latin-1')


def rewrite_rig(rig_bytes, cells):
    """the rig's TexAnm eye groups rewritten (once) onto sheets of their own -> (bytes, note)"""
    m = G.Model(rig_bytes)
    gs = _groups(m.mm)
    eyes, face_tex, lips = _eye_groups(gs)
    if not eyes:
        return rig_bytes, 'no eye groups'
    if any(_base(g.get('source_name', '')).endswith(SHEET2) for g in eyes) or eyes[0]['rect'][2:] in ((CW, CH), (2 * CW, CH)):
        return rig_bytes, 'TexAnm already rewritten'
    t1 = sheet_texture(m)
    try:
        retail = gim.decode(m.texture_image(t1))
    except Exception:
        retail = None
    both = len(eyes) == 1
    sheets = [np.zeros((512, 512, 4), np.uint8)]
    names = [m.texs[t1].children[0].payload.split(b'\0')[0].decode('latin-1')]
    texs = [t1]
    t2, n2 = _add_sheet(m, t1)                                    # the second eye's cells and the mouth markers
    sheets.append(np.zeros((512, 512, 4), np.uint8)); names.append(n2); texs.append(t2)
    report = []
    for k, g in enumerate(eyes):
        st = _states(g, retail)
        order = [s for s in COVER if s in set(st.values())] or ['open']
        slots = BOTH_SLOTS if both else EYE_SLOTS
        if len(order) > len(slots):
            order = order[:len(slots)]
        pos = {s: slots[i] for i, s in enumerate(order)}
        sh = sheets[k]
        for s, (u, v) in pos.items():
            if both:
                sh[v:v + CH, u:u + CW] = cells[(0, s)]
                sh[v:v + CH, u + CW:u + 2 * CW] = cells[(1, s)]
            else:
                sh[v:v + CH, u:u + CW] = cells[(k, s)]
        rect = (0, 0, 2 * CW, CH) if both else (CW * k, 0, CW, CH)
        g['target'].payload = _str_leaf('target:' + g['tex'], struct.pack('<4I', *rect) + g['target_rest'])
        g['source'].payload = _str_leaf('source:' + names[k].replace('.tga', '.tm2'), g['source_rest'])
        for leaf, name, words in g['pats']:
            out = []
            for w in words:
                c = _cells_of(w)
                if c is None:
                    out.append(w)                                   # a jump: unchanged
                    continue
                s = st.get(c, 'open')
                u, v = pos.get(s, pos.get('open', slots[0]))
                out.append(cell(u, v, (w >> 12) & 0x3FF, w >> 22))
            st_s, at = leaf_str(leaf.payload)
            leaf.payload = leaf.payload[:at] + struct.pack('<%dI' % len(out), *out)
        report.append('%s %s' % (g['chunk'].name, '/'.join(order)))
    from .mouth import SHAPES, LIP_NAMES
    for k, (u, v) in enumerate(MARKERS[:len(SHAPES)]):
        sheets[1][v:v + 32, u:u + 32, :3] = MARK_RGB[k]
        sheets[1][v:v + 32, u:u + 32, 3] = 255
    for g in lips:                                              # the mouth: marker cells into the target's unused corner
        st = _states(g, retail, LIP_NAMES, 'default')
        g['target'].payload = _str_leaf('target:' + g['tex'], struct.pack('<4I', *SPARE) + g['target_rest'])
        g['source'].payload = _str_leaf('source:' + names[1].replace('.tga', '.tm2'), g['source_rest'])
        for leaf, name, words in g['pats']:
            out = []
            for w in words:
                c = _cells_of(w)
                if c is None:
                    out.append(w)
                    continue
                u, v = MARKERS[SHAPES.index(st.get(c, 'default'))]
                out.append(cell(u, v, (w >> 12) & 0x3FF, w >> 22))
            st_s, at = leaf_str(leaf.payload)
            leaf.payload = leaf.payload[:at] + struct.pack('<%dI' % len(out), *out)
        used = [s_ for s_ in SHAPES if s_ in set(st.values())]
        report.append('%s -> mouth %s' % (g['chunk'].name, '/'.join(used)))
    for t, sh in zip(texs, sheets):
        m.set_texture_image(t, gim.wrap_for_gmo(gim.encode(sh, indexed=False)))   # (shared_palette puts them on 256 colours)
    left = [g['chunk'].name for g in gs if g not in eyes and g not in lips]
    return m.to_bytes(), 'TexAnm rewritten: ' + ', '.join(report) + ('; left as is: ' + ', '.join(left) if left else '')


def retarget(mm, name):
    """the eye and mouth groups' targets -> texture `name` (the eyelids', or without them the cell sheet, never drawn): the
    target named the body's atlas, and the eye cells overwrote its top 128 rows in game (Kain's suit flat lavender, 16 Dec).
    Groups on other textures (Cloud's WEP) keep theirs."""
    eyes, face_tex, lips = _eye_groups(_groups(mm))
    for g in eyes + lips:
        g['target'].payload = _str_leaf('target:' + name.decode('latin-1'), struct.pack('<4I', *g['rect']) + g['target_rest'])


def sheet_palette(img):
    """the cell sheets' picture on 256 colours -> (indices, palette): clear, the lashes' see-through steps and the mouth markers
    exact, the rest for the lids (a quantizer over all of it matched faint lash pixels to grey and cyan)"""
    fixed = [(0, 0, 0, 0)] + [(*LASH_RGB, a) for a in range(LASH_STEP, 255, LASH_STEP)] + [(*c, 255) for c in MARK_RGB]
    a = img[..., 3].astype(int)
    idx = np.where(a < 255, np.minimum((a + LASH_STEP // 2) // LASH_STEP, 4), -1)   # (clear and the lash steps: entries 0-4)
    for k, c in enumerate(fixed[5:], 5):
        idx[(img == c).all(-1)] = k
    rest = idx < 0
    pal = np.zeros((256, 4), np.uint8); pal[:len(fixed)] = fixed
    if rest.any():
        q = Image.fromarray(img[rest][None, :, :3]).quantize(256 - len(fixed), method=Image.Quantize.MEDIANCUT, kmeans=4,
                                                               dither=Image.Dither.NONE)
        p = np.array(q.getpalette(), np.uint8).reshape(-1, 3)[:256 - len(fixed)]
        pal[len(fixed):len(fixed) + len(p)] = np.c_[p, np.full(len(p), 255)]
        idx[rest] = np.asarray(q)[0].astype(int) + len(fixed)
    return idx.astype(np.uint8), pal


def shared_palette(rig_bytes, skin, has_lids=True):
    """the rig's sheet re-encoded with a palette of its own colours and the skin's eyelid texture (the body's first material's) fully
    transparent on that palette. -> rig bytes (skin changed in place)"""
    m = G.Model(rig_bytes)
    ts = _sheet_textures(m)                                 # 01a, and 01b when the eyes have a sheet each: one palette
    t = ts[0]
    pics = [gim.decode(m.texture_image(k)) for k in ts]
    idx, pal = sheet_palette(np.concatenate(pics, 0))
    y = 0
    for k, p in zip(ts, pics):
        m.set_texture_image(k, gim.wrap_for_gmo(gim.encode_indexed(np.ascontiguousarray(idx[y:y + p.shape[0]]), pal)))
        y += p.shape[0]
    # the eyelid texture: the one the body's first material (the eyelid mesh) shows. Not always texture 1: Cloud's 2nd / 3rd costume
    # models number the body's textures 0, 1, and making texture 1 clear there hid the whole body (player invisible in a mirror, 11 Dec)
    if not has_lids:                                # no eyelid mesh (no caps): the first material is the body itself
        retarget(m.mm, m.texs[t].children[0].payload.split(b'\0')[0])
        return m.to_bytes()
    # the eye and mouth groups must paint that texture, by a name no other one has: with the retail name they painted the first
    # texture so called (Cloud's body atlas: a yellow shirt; Kuja's 64 x 64 cape texture, past its end: he was invisible)
    m = G.Model(G.own_body_slots(m.to_bytes())[0])          # (apply_skin does the same: its slot numbers are the skin's)
    ti = m.mat_textures(skin['slots']['body']['materials'][0])[0]
    old = leaf_str(m.texs[ti].children[0].payload)[0]
    name = (old.rsplit('.', 1)[0] + '_lid.tga').encode('latin-1')
    m.texs[ti].children[0].payload = _str_leaf(name.decode('latin-1'))
    retarget(m.mm, name)
    lid = 'body.tex%d' % ti
    if lid in skin['blobs']:
        w, h = gim.decode(skin['blobs'][lid]).shape[1::-1]
        assert w >= 2 * CW and h >= CH, 'the eye cells do not fit the eyelid texture (%dx%d)' % (w, h)   # (the game writes past its end)
        skin['blobs'][lid] = gim.wrap_for_gmo(gim.encode_indexed(np.zeros((h, w), np.uint8), pal))
    return m.to_bytes()
