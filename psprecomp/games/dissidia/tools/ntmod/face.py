"""The face animation for the NT eyelids and lashes (gst130-style TexAnm): the rig's eye cells rewritten for a 512 x 256
target, a new cell sheet, and the sheet and the skin's eyelid texture on one palette (the animation copies raw palette
indices). Was nt_facesheet.py / nt_facepal.py.

Retail: target p_gst130_01 (256 x 256), eye rectangles 64 x 32 / 48 x 32, cells of the same size. Here (target 512 x 256,
sheet 512 x 512):
  left eye  target (0, 0, 256, 128)     right eye target (256, 0, 256, 128)
  in a cell: rows 0..95 the eyelid (the NT eye shell), rows 96..127 the upper lashes (NT's lash cards)
  sheet rows: 0 open (lid clear, lashes) / 128 closed (lid, no lashes) / 256 pain (lid over the top 65 %, lashes) /
              384 angry (lid over the top 25 %, lashes); the left eye's cells at x 0, the right eye's at x 256
  the retail patterns are kept (timings, names), their cells mapped: open / looking left -> open, closed -> closed,
  pain -> pain, angry -> angry. The lips (and any other group) get the unused corner (480, 224, 32, 32).
"""
import struct

import numpy as np
from PIL import Image

import charmod_gim as gim
import charmod_gmo as G

CW, CH, LID = 256, 128, 96
EYE_RECT = {'left': (0, 0, CW, CH), 'right': (CW, 0, CW, CH)}
SPARE = (480, 224, 32, 32)
ROW = {0: 0, 32: 128, 64: 256, 96: 0, 128: 384}          # retail cell row -> ours


def leaf_str(p):
    s = p[:p.index(b'\0')].decode('latin-1')
    return s, (len(s) + 1 + 3) & ~3


def cell(u, v, lo, hi):
    return (hi << 22) | (lo << 12) | ((v // 16) << 7) | ((u // 16) << 2)


def retexanm(mm):
    ta = next((c for c in mm.children if c.type == 0x0F and c.name == 'TexAnm'), None)
    if ta is None:
        return 'no TexAnm'
    done = []
    for g in [c for c in ta.children if c.type == 0x0F]:
        label = g.name.split('_', 1)[1] if '_' in g.name else g.name
        eye = label if label in EYE_RECT else None
        for leaf in [c for c in g.children if c.type == 0x80F1]:
            s, at = leaf_str(leaf.payload)
            if s.startswith('target:'):
                old = struct.unpack_from('<4I', leaf.payload, at)
                if eye and old == EYE_RECT[eye]:
                    return 'TexAnm already rewritten'
                leaf.payload = leaf.payload[:at] + struct.pack('<4I', *(EYE_RECT[eye] if eye else SPARE)) + leaf.payload[at + 16:]
            elif s[:1].isdigit():
                n = (len(leaf.payload) - at) // 4
                words = list(struct.unpack_from('<%dI' % n, leaf.payload, at))
                out = []
                for w in words:
                    if w & 3:
                        out.append(w)                                   # a jump: unchanged
                        continue
                    lo, hi, v = (w >> 12) & 0x3FF, w >> 22, ((w >> 7) & 31) * 16
                    out.append(cell(EYE_RECT[eye][0], ROW.get(v, 0), lo, hi) if eye else cell(0, 0, lo, hi))
                leaf.payload = leaf.payload[:at] + struct.pack('<%dI' % n, *out)
        done.append(g.name)
    return 'TexAnm rewritten: ' + ', '.join(done)



def make_sheet(lid_pics, lash_rgba):
    """lid_pics {1: (float RGBA HxW picture, info), 2: ...} (prep.lids), lash_rgba the lash strip (uint8) -> 512 x 512
    RGBA uint8 sheet"""
    if 1 not in lid_pics or 2 not in lid_pics:   # no eyelid caps found (survey): flat skin-coloured lids, so a blink still covers the eye
        flat = np.ones((64, 128, 4)) * np.array([0.86, 0.69, 0.58, 1.0])
        lid_pics = {1: (flat, None), 2: (flat, None), **lid_pics}
    lids = {0: Image.fromarray((np.clip(lid_pics[1][0], 0, 1) * 255 + 0.5).astype(np.uint8), 'RGBA'),
            CW: Image.fromarray((np.clip(lid_pics[2][0], 0, 1) * 255 + 0.5).astype(np.uint8), 'RGBA')}
    infos = {0: lid_pics[1][1], CW: lid_pics[2][1]}
    if lash_rgba is None:                   # no lash cards (lashes painted on the face): an empty, see-through strip
        lash_rgba = np.zeros((8, 8, 4), np.uint8)
    lash = np.asarray(Image.fromarray(lash_rgba).convert('RGBA').resize((CW, CH - LID), Image.LANCZOS)).copy()
    lash[..., :3] = (30, 20, 18)            # one dark lash colour: the strip's see-through pixels are white, and filtering
                                            # blended that into the lash edges (pale lashes); alpha alone carries the shapes
    lash[..., 3] = np.where(lash[..., 3] >= 110, 255, 0)   # on / off: the 256-colour palette matched faint lash pixels to
                                                            # unrelated colours (grey and cyan fringes in game)
    sheet = np.zeros((512, 512, 4), np.uint8)
    for x0, lp in lids.items():
        lid = np.asarray(lp.resize((CW, LID), Image.LANCZOS)).copy()
        lid[..., 3] = 255
        # nt_lidpic.py's sidecar: rows of the eye opening's top / the lash line / its bottom in the lid picture. A
        # half-closed cell then covers that share of the OPENING (not of the whole shell) and ends with the lash line:
        # the picture is slid up so the line sits at the cell's lower edge, the upper-lid skin above it.
        info = infos[x0]
        for y0, cover, lashes in ((0, 0.0, True), (128, 1.0, False), (256, 0.65, True), (384, 0.25, True)):
            if info and 0 < cover < 1:
                sy = LID / lp.size[1]
                top, line, low = info['top'] * sy, info['line'] * sy, info['low'] * sy
                rows = int(round(top + cover * (low - top)))
                end = min(LID, int(round(line)) + 3)                    # the line and a little of the lid margin under it
                start = end - rows
                part = lid[max(0, start):end]
                if start < 0:
                    part = np.concatenate([np.repeat(lid[:1], -start, 0), part], 0)
                sheet[y0:y0 + rows, x0:x0 + CW] = part
                continue
            rows = int(round(LID * cover))
            sheet[y0:y0 + rows, x0:x0 + CW] = lid[:rows]
            if lashes:
                sheet[y0 + LID:y0 + CH, x0:x0 + CW] = lash
            else:
                sheet[y0 + LID:y0 + CH, x0:x0 + CW, :3] = lash[..., :3]   # hidden lashes: see-through, same colour
    return sheet


def retarget(mm, name):
    """every TexAnm target -> texture `name` (the cell sheet, never drawn). Without an eyelid texture the target named
    the body's atlas, and the eye cells overwrote its top 128 rows in game (Kain's suit flat lavender, 16 Dec)."""
    ta = next((c for c in mm.children if c.type == 0x0F and c.name == 'TexAnm'), None)
    for g in [c for c in ta.children if c.type == 0x0F] if ta else []:
        for leaf in [c for c in g.children if c.type == 0x80F1]:
            s, at = leaf_str(leaf.payload)
            if s.startswith('target:'):
                t = b'target:' + name + b'\0'
                leaf.payload = t + b'\0' * (-len(t) % 4) + leaf.payload[at:]


def sheet_texture(m):
    return next(i for i, x in enumerate(m.texs) if b'_01a' in x.children[0].payload)


def rewrite_rig(rig_bytes, sheet):
    """the rig's TexAnm rewritten (once) and its cell sheet replaced -> (bytes, note)"""
    m = G.Model(rig_bytes)
    note = retexanm(m.mm)
    m.set_texture_image(sheet_texture(m), gim.wrap_for_gmo(gim.encode(sheet)))
    return m.to_bytes(), note


def shared_palette(rig_bytes, skin, has_lids=True):
    """the rig's sheet re-encoded with a palette of its own colours and the skin's eyelid texture (the body's first material's) fully
    transparent on that palette. -> rig bytes (skin changed in place)"""
    m = G.Model(rig_bytes)
    t = sheet_texture(m)
    sheet = gim.decode(m.texture_image(t))
    idx, pal = gim._quantize(np.ascontiguousarray(sheet))
    pal = np.vstack([pal, np.zeros((256 - len(pal), 4), np.uint8)])
    clear = [i for i in range(len(pal)) if pal[i, 3] == 0]
    if not clear:                                           # no transparent colour yet: make the last one
        pal[255] = 0
        clear = [255]
    m.set_texture_image(t, gim.wrap_for_gmo(gim.encode_indexed(idx, pal)))
    # the eyelid texture: the one the body's first material (the eyelid mesh) shows. Not always texture 1: Cloud's 2nd / 3rd costume
    # models number the body's textures 0, 1, and making texture 1 clear there hid the whole body (player invisible in a mirror, 11 Dec)
    if not has_lids:                                # no eyelid mesh (no caps): the first material is the body itself
        retarget(m.mm, m.texs[t].children[0].payload.split(b'\0')[0])
        return m.to_bytes()
    ob = G.Model(G.own_body_slots(rig_bytes)[0])   # the skin's slot numbers are those of the rig with its own body slots
    lid = 'body.tex%d' % ob.mat_textures(skin['slots']['body']['materials'][0])[0]
    if lid in skin['blobs']:
        w, h = gim.decode(skin['blobs'][lid]).shape[1::-1]
        skin['blobs'][lid] = gim.wrap_for_gmo(gim.encode_indexed(np.full((h, w), clear[0], np.uint8), pal))
    return m.to_bytes()
