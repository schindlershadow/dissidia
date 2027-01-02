#!/usr/bin/env python3
"""abilities.add: what a mod folder adds to the game's system tables, as additions instead of whole files.

A character mod used to ship whole copies of three package files (main.bin, general_archive/main/<lang>/main_lang.bin and
text/<lang>/mess_pk_customize_ability_0.bin), so two such mods could not both be on: one copy won. A mod folder now carries
`install/abilities.add` with only its records; the runtime (games/dissidia/runtime/ability_merge.cpp) applies the additions of
every folder that is on to the base file (the loose whole file of an old install, else the disc's), at every start.
This module writes the file (diff of a built main.bin / text files against the retail ones), reads it and has a reference
`apply` (the C++ merge must give the same bytes: tests/ability_merge_check.sh). Standard library only.

    ability_add.py diff   <disc0> <built mods dir> OUT.add     # additions of a built mods dir
    ability_add.py apply  <disc0> OUT_DIR A.add [B.add ...]    # reference merge into OUT_DIR (same paths as the game's files)
    ability_add.py extract <disc0> OUT_DIR                     # the retail base files (host test of the C++ merge)
    ability_add.py show   A.add                                # summary

Format (UTF-8 text, one record per line, '#' comments):

    abilities.add 1
    built-charid N       # (packages) the charId the ids below were built at; the runtime moves them to the charId it assigns
    names-base N         # records of the retail ability-name table (every 'name' text id >= N is local: id - N)
    help-base M          # same for the help-text table
    chrp <hex 0x90>                 # character record, replaces / inserts by charId (byte 0)
    obj replace <id> <hex 0x44>     # objentry record: the base record with this id is replaced
    obj add <id> <hex 0x44>         # objentry record appended with a fresh id (<id> = its id in the mod's own build)
    obj drop <id>                   # objentry record removed
    wpnp <index> <hex 0x3c>         # battle.bin wpnp row appended at this global index (needs exactly that many base rows)
    ablt <hex 40>                   # ability record, replaces / inserts by id (u16 at 0); +2 name id, +4 help id
    ablt drop <id>
    chrl row <charId> <w3 hex> <hex8>[,<hex8>...]     # learn-by-level row of a character the base has no row for
    chrl learn <charId> <level> <flags> <ability id>  # existing row: learn it at this level (free slot of the level's entry)
    chrl unlearn <charId> <ability id>
    amas row <charId> <w3 hex> <hex8>[,<hex8>...]     # mastery-unlock row, same
    amas add <charId> <hex8>  /  amas drop <charId> <hex8>
    name <lang> <k> <text>          # local name text k (global id names-base + k, renumbered by the merge)
    help <lang> <k> <text>
Text: backslash escapes \\n, \\\\ and \\uXXXX for anything outside printable ASCII.
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import menu_pack as mp  # noqa: E402
import mess_text as mt  # noqa: E402
import roster_mainbin as rm  # noqa: E402

NAME = 'abilities.add'
FREE = 0xFFFF
WPNP_HDR = 8


def esc(s):
    out = []
    for c in s:
        o = ord(c)
        if c == '\n':
            out.append('\\n')
        elif c == '\\':
            out.append('\\\\')
        elif 0x20 <= o < 0x7F:
            out.append(c)
        else:
            out.append('\\u%04x' % o)
    return ''.join(out)


def unesc(s):
    out, i = [], 0
    while i < len(s):
        c = s[i]
        if c == '\\':
            n = s[i + 1]
            if n == 'n':
                out.append('\n')
                i += 2
            elif n == '\\':
                out.append('\\')
                i += 2
            elif n == 'u':
                out.append(chr(int(s[i + 2:i + 6], 16)))
                i += 6
            else:
                raise ValueError('bad escape in %r' % s)
        else:
            out.append(c)
            i += 1
    return ''.join(out)


# ------------------------------------------------------------------------------------------------ tables of a main.bin
class Main:
    """The parts of main.bin the additions touch, as lists of records."""

    def __init__(self, data):
        self.head, self.ents = rm.mpk_unpack(data)
        self.keep = rm.mpk_offsets(data)
        by = {e[0]: e for e in self.ents}
        self.ahead, self.aents = rm.arc_unpack(by['system.bin'][2])
        sy = {e[0]: e for e in self.aents}
        self.chrp_head = sy['chrp'][2][:4]
        n = struct.unpack_from('<I', sy['chrp'][2], 4)[0]
        self.chrp = [bytes(sy['chrp'][2][8 + rm.CHRP_REC * i:8 + rm.CHRP_REC * (i + 1)]) for i in range(n)]
        ab = sy['ablt'][2]
        self.ablt_head = bytes(ab[:16])
        n = struct.unpack_from('<I', ab, 8)[0]
        self.ablt = [bytes(ab[16 + rm.ABLT_REC * i:16 + rm.ABLT_REC * (i + 1)]) for i in range(n)]
        self.chrl_head, self.chrl = rm.parse_level_table(sy['chrl'][2], 'chrl')
        self.amas_head, self.amas = rm.parse_level_table(sy['amas'][2], 'amas')
        ob = by['objentry.bin'][2]
        self.obj_head = bytes(ob[:4])
        n = struct.unpack_from('<I', ob, 4)[0]
        self.obj = [bytes(ob[8 + rm.OBJ_REC * i:8 + rm.OBJ_REC * (i + 1)]) for i in range(n)]
        self.bhead, self.bents = rm.arc_unpack(by['battle.bin'][2])
        wp = next(e for e in self.bents if e[0] == 'wpnp')[2]
        self.wp_head = bytes(wp[:4])
        n = struct.unpack_from('<I', wp, 4)[0]
        assert len(wp) == WPNP_HDR + rm.WPNP_ROW * n
        self.wpnp = [bytes(wp[WPNP_HDR + rm.WPNP_ROW * i:WPNP_HDR + rm.WPNP_ROW * (i + 1)]) for i in range(n)]

    def pack(self):
        by = {e[0]: e for e in self.ents}
        sy = {e[0]: e for e in self.aents}
        sy['chrp'][2] = self.chrp_head + struct.pack('<I', len(self.chrp)) + b''.join(self.chrp)
        sy['ablt'][2] = self.ablt_head[:8] + struct.pack('<I', len(self.ablt)) + self.ablt_head[12:16] + b''.join(self.ablt)
        sy['chrl'][2] = rm.level_table_bytes(self.chrl_head, self.chrl)
        sy['amas'][2] = rm.level_table_bytes(self.amas_head, self.amas)
        by['objentry.bin'][2] = self.obj_head + struct.pack('<I', len(self.obj)) + b''.join(self.obj)
        wp = next(e for e in self.bents if e[0] == 'wpnp')
        wp[2] = self.wp_head + struct.pack('<I', len(self.wpnp)) + b''.join(self.wpnp)
        by['system.bin'][2] = rm.arc_pack(self.ahead, self.aents)
        by['battle.bin'][2] = rm.arc_pack(self.bhead, self.bents)
        return rm.mpk_pack(self.head, self.ents, keep=self.keep)


def rid(r):
    return struct.unpack_from('<H', r, 0)[0]


def lang_texts(read, langs):
    """{lang: (names, helps)} of the name archive and help pack of every language `read` has."""
    out = {}
    for lang in langs:
        try:
            arc, pak = read(rm.LANG_ARCHIVE % lang), read(rm.HELP_PACK % lang)
        except (KeyError, OSError):
            continue
        _, ents = rm.mpk_unpack(arc)
        member = next(e for e in ents if e[0] == rm.NAME_MEMBER)
        out[lang] = (mt.records(member[2]), mt.records(mp.entry(mp.parse(pak), 0)))
    return out


# ------------------------------------------------------------------------------------------------ diff
class Add:
    def __init__(self):
        self.lines = []
        self.names_base = self.help_base = 0
        self.names = {}     # lang -> {k: text}
        self.helps = {}


def diff(retail_main, mod_main, retail_read, mod_read, log=print):
    """Additions of `mod_main` over `retail_main` (bytes) and of the mod's text tables over the retail ones."""
    a, b = Main(retail_main), Main(mod_main)
    out = ['abilities.add 1']
    rt = lang_texts(retail_read, rm.TEXT_LANGS)
    mt_ = lang_texts(mod_read, rm.TEXT_LANGS)
    nb = max((len(v[0]) for v in rt.values()), default=0)
    hb = max((len(v[1]) for v in rt.values()), default=0)
    out += ['names-base %d' % nb, 'help-base %d' % hb]
    # chrp
    ar = {r[0]: r for r in a.chrp}
    for r in b.chrp:
        if ar.get(r[0]) != r:
            out.append('chrp ' + r.hex())
    assert {r[0] for r in a.chrp} <= {r[0] for r in b.chrp}, 'chrp record removed'
    # objentry
    ao = {rid(r): r for r in a.obj}
    bo = {rid(r): r for r in b.obj}
    for r in b.obj:
        i = rid(r)
        if i not in ao:
            out.append('obj add %d %s' % (i, r.hex()))
        elif ao[i] != r:
            out.append('obj replace %d %s' % (i, r.hex()))
    for i in sorted(set(ao) - set(bo)):
        out.append('obj drop %d' % i)
    # wpnp
    assert b.wpnp[:len(a.wpnp)] == a.wpnp, 'wpnp rows changed'
    for i in range(len(a.wpnp), len(b.wpnp)):
        out.append('wpnp %d %s' % (i, b.wpnp[i].hex()))
    # ablt
    aa = {rid(r): r for r in a.ablt}
    ba = {rid(r): r for r in b.ablt}
    for r in b.ablt:
        if aa.get(rid(r)) != r:
            out.append('ablt ' + r.hex())
    for i in sorted(set(aa) - set(ba)):
        out.append('ablt drop %04X' % i)
    # chrl / amas
    for tag, ta, tb in (('chrl', a.chrl, b.chrl), ('amas', a.amas, b.amas)):
        for cid in sorted(tb):
            w3, ents = tb[cid]
            if cid not in ta:
                out.append('%s row %d %x %s' % (tag, cid, w3, ','.join(e.hex() for e in ents)))
                continue
            w3a, ea = ta[cid]
            assert w3a == w3, '%s row %d: word 3 changed' % (tag, cid)
            if ea == ents:
                continue
            if tag == 'amas':
                ca, cb = list(ea), list(ents)
                for e in ea:
                    if e in cb:
                        cb.remove(e)
                    else:
                        out.append('amas drop %d %s' % (cid, e.hex()))
                for e in ents:
                    if e in ca:
                        ca.remove(e)
                    else:
                        out.append('amas add %d %s' % (cid, e.hex()))
                continue
            sa, sb = learn_set(ea), learn_set(ents)
            for lv, fl, aid in sorted(sa - sb):
                out.append('chrl unlearn %d %04X' % (cid, aid))
            for lv, fl, aid in learn_order(ents):
                if (lv, fl, aid) not in sa:
                    out.append('chrl learn %d %d %d %04X' % (cid, lv, fl, aid))
        assert not set(ta) - set(tb), '%s row removed' % tag
    # texts
    names_l, helps_l = {}, {}
    for lang, (names, helps) in mt_.items():
        r = rt.get(lang)
        if r is None:
            continue
        assert names[:len(r[0])] == r[0] and helps[:len(r[1])] == r[1], '%s: retail text records changed' % lang
        names_l[lang] = {k - nb: t for k, t in enumerate(names) if k >= nb}
        helps_l[lang] = {k - hb: t for k, t in enumerate(helps) if k >= hb}
    for lang in sorted(names_l):
        for k, t in sorted(names_l[lang].items()):
            out.append('name %s %d %s' % (lang, k, esc(t)))
    for lang in sorted(helps_l):
        for k, t in sorted(helps_l[lang].items()):
            out.append('help %s %d %s' % (lang, k, esc(t)))
    # dedupe unlearn lines (one per id)
    seen, res = set(), []
    for ln in out:
        if ln.startswith('chrl unlearn'):
            if ln in seen:
                continue
            seen.add(ln)
        res.append(ln)
    return '\n'.join(res) + '\n'


def learn_order(ents):
    return [(e[0], e[1], struct.unpack_from('<H', e, f)[0]) for e in ents for f in rm.LEVEL_IDS['chrl']
            if struct.unpack_from('<H', e, f)[0] != FREE]


def learn_set(ents):
    return set(learn_order(ents))


# ------------------------------------------------------------------------------------------------ parse / apply
def _mv(v, frm, to):
    return (to << 8) | (v & 0xFF) if v != 0xFFFF and v >> 8 == frm else v


def relocate(text, to):
    """The text of an abilities.add built at charId B ('built-charid B') moved to charId `to` (runtime/ability_merge.cpp
    ability_adds_relocate must give the same ops): the charId of its chrp / obj / wpnp records, the owner byte and every own
    ability id ((charId << 8) | n) of its ablt / chrl / amas lines. Text without 'built-charid' is returned unchanged."""
    frm = None
    for ln in text.split('\n'):
        if ln.startswith('built-charid '):
            frm = int(ln.split()[1])
    if not frm or frm == to:
        return text
    out = []
    for ln in text.split('\n'):
        t = ln.split(' ')
        k = t[0]
        if k == 'built-charid':
            ln = 'built-charid %d' % to
        elif k == 'chrp':
            r = bytearray(bytes.fromhex(t[1]))
            if r[0] == frm:
                r[0] = to
            ln = 'chrp ' + r.hex()
        elif k == 'obj' and t[1] != 'drop':
            r = bytearray(bytes.fromhex(t[3]))
            if r[6] == frm:
                r[6] = to
            ln = ' '.join(t[:3] + [r.hex()])
        elif k == 'wpnp':
            r = bytearray(bytes.fromhex(t[2]))
            if struct.unpack_from('<H', r, 4)[0] == frm:
                struct.pack_into('<H', r, 4, to)
            ln = ' '.join(t[:2] + [r.hex()])
        elif k == 'ablt':
            if t[1] == 'drop':
                ln = 'ablt drop %04X' % _mv(int(t[2], 16), frm, to)
            else:
                r = bytearray(bytes.fromhex(t[1]))
                for f in (0, 6, 8):
                    struct.pack_into('<H', r, f, _mv(struct.unpack_from('<H', r, f)[0], frm, to))
                if r[0x1B] == frm:
                    r[0x1B] = to
                ln = 'ablt ' + r.hex()
        elif k in ('chrl', 'amas'):
            ids = (2, 4, 6) if k == 'chrl' else (0, 4, 6)

            def fix8(h):
                r = bytearray(bytes.fromhex(h))
                for f in ids:
                    struct.pack_into('<H', r, f, _mv(struct.unpack_from('<H', r, f)[0], frm, to))
                return r.hex()
            if int(t[2]) == frm:
                t[2] = str(to)
            if t[1] == 'row' and len(t) > 4:
                t[4] = ','.join(fix8(e) for e in t[4].split(',') if e)
            elif k == 'amas' and t[1] in ('add', 'drop'):
                t[3] = fix8(t[3])
            elif t[1] == 'learn':
                t[5] = '%04X' % _mv(int(t[5], 16), frm, to)
            elif t[1] == 'unlearn':
                t[3] = '%04X' % _mv(int(t[3], 16), frm, to)
            ln = ' '.join(t)
        out.append(ln)
    return '\n'.join(out)


class Additions:
    def __init__(self, text, folder=''):
        self.folder = folder
        self.names_base = self.help_base = 0
        self.chrp, self.obj, self.wpnp, self.ablt, self.chrl, self.amas, self.ops = [], [], [], [], [], [], []
        self.names, self.helps = {}, {}
        for ln in text.split('\n'):
            ln = ln.rstrip('\r')
            if not ln or ln[0] == '#' or ln.startswith('abilities.add'):
                continue
            t = ln.split(' ')
            k = t[0]
            if k == 'built-charid':
                self.built = int(t[1])
            elif k == 'names-base':
                self.names_base = int(t[1])
            elif k == 'help-base':
                self.help_base = int(t[1])
            elif k in ('name', 'help'):
                d = self.names if k == 'name' else self.helps
                d.setdefault(t[1], {})[int(t[2])] = unesc(ln.split(' ', 3)[3] if len(t) > 3 else '')
            else:
                self.ops.append(t)


def hexb(s):
    return bytes.fromhex(s)


def apply(base_main, base_read, adds, log=print, langs=None):
    """Reference merge. base_main: bytes; base_read(path) -> bytes (KeyError when absent). Returns (main bytes, {path: bytes})."""
    m = Main(base_main)
    texts = lang_texts(base_read, langs or rm.TEXT_LANGS)
    names = {g: list(v[0]) for g, v in texts.items()}
    helps = {g: list(v[1]) for g, v in texts.items()}
    owner = {}          # ablt id / charId -> folder that added it
    added_text = False
    for ad in adds:
        tag = ad.folder or '?'
        n0 = max((len(v) for v in names.values()), default=0)
        h0 = max((len(v) for v in helps.values()), default=0)
        kn = (max((max(d) for d in ad.names.values() if d), default=-1) + 1) if ad.names else 0
        kh = (max((max(d) for d in ad.helps.values() if d), default=-1) + 1) if ad.helps else 0
        if kn or kh:
            added_text = True
            for g in names:
                src = ad.names.get(g) or ad.names.get('en') or next(iter(ad.names.values()), {})
                names[g] += [''] * (n0 - len(names[g])) + [src.get(k, '') for k in range(kn)]
            for g in helps:
                src = ad.helps.get(g) or ad.helps.get('en') or next(iter(ad.helps.values()), {})
                helps[g] += [''] * (h0 - len(helps[g])) + [src.get(k, '') for k in range(kh)]
        idmap, objn = {}, None
        char_skipped = False       # a character slot another folder took: its objects, weapon rows and abilities are not added either
        for t in ad.ops:
            k = t[0]
            if k == 'chrp':
                r = hexb(t[1])
                if owner.get(('chr', r[0])):
                    log('[MERGE] %s: charId %d already added by %s: skipped' % (tag, r[0], owner[('chr', r[0])]))
                    char_skipped = True
                    continue
                owner[('chr', r[0])] = tag
                cur = [x[0] for x in m.chrp]
                if r[0] in cur:
                    m.chrp[cur.index(r[0])] = r
                else:
                    m.chrp.insert(sum(1 for c in cur if c < r[0]), r)
            elif k in ('obj', 'wpnp', 'ablt') and char_skipped:
                continue
            elif k == 'obj':
                op = t[1]
                if op == 'drop':
                    m.obj = [r for r in m.obj if rid(r) != int(t[2])]
                    continue
                r = bytearray(hexb(t[3]))
                if op == 'replace':
                    for i, x in enumerate(m.obj):
                        if rid(x) == int(t[2]):
                            m.obj[i] = bytes(r)
                else:
                    if objn is None:
                        objn = max(rid(x) for x in m.obj) + 1
                    idmap[int(t[2])] = objn
                    struct.pack_into('<H', r, 0, objn)
                    objn += 1
                    m.obj.append(bytes(r))
            elif k == 'wpnp':
                i = int(t[1])
                if i != len(m.wpnp):
                    log('[MERGE] %s: wpnp row %d: the base has %d rows: skipped' % (tag, i, len(m.wpnp)))
                    continue
                r = bytearray(hexb(t[2]))
                for f in rm.WPNP_ID_FIELDS:
                    v = struct.unpack_from('<H', r, f)[0]
                    if v in idmap:
                        struct.pack_into('<H', r, f, idmap[v])
                m.wpnp.append(bytes(r))
            elif k == 'ablt':
                if t[1] == 'drop':
                    i = int(t[2], 16)
                    m.ablt = [r for r in m.ablt if rid(r) != i]
                    continue
                r = bytearray(hexb(t[1]))
                i = rid(r)
                if owner.get(('ab', i)):
                    log('[MERGE] %s: ability %04X already added by %s: skipped' % (tag, i, owner[('ab', i)]))
                    continue
                owner[('ab', i)] = tag
                for f, base_, start, cnt in ((2, ad.names_base, n0, kn), (4, ad.help_base, h0, kh)):
                    v = struct.unpack_from('<H', r, f)[0]
                    if base_ <= v < base_ + cnt:
                        struct.pack_into('<H', r, f, start + v - base_)
                cur = [rid(x) for x in m.ablt]
                if i in cur:
                    m.ablt[cur.index(i)] = bytes(r)
                else:
                    m.ablt.insert(sum(1 for c in cur if c < i), bytes(r))
            elif k in ('chrl', 'amas'):
                tab = m.chrl if k == 'chrl' else m.amas
                op = t[1]
                if op == 'row':
                    cid = int(t[2])
                    if cid in tab:
                        log('[MERGE] %s: %s row %d exists: skipped' % (tag, k, cid))
                        continue
                    tab[cid] = (int(t[3], 16), [hexb(x) for x in t[4].split(',') if x])
                elif k == 'amas' and op == 'add':
                    if int(t[2]) in tab:
                        tab[int(t[2])][1].append(hexb(t[3]))
                elif k == 'amas' and op == 'drop':
                    ents = tab.get(int(t[2]), (0, []))[1]
                    if hexb(t[3]) in ents:
                        ents.remove(hexb(t[3]))
                elif op == 'learn':
                    cid, lv, fl, aid = int(t[2]), int(t[3]), int(t[4]), int(t[5], 16)
                    if cid not in tab:
                        continue
                    w3, ents = tab[cid]
                    ents = [bytearray(e) for e in ents]
                    e = next((e for e in ents if e[0] == lv), None)
                    slot = next((f for f in rm.LEVEL_IDS['chrl'] if e is not None and struct.unpack_from('<H', e, f)[0] == FREE), None)
                    if any(struct.unpack_from('<H', e2, f)[0] == aid for e2 in ents for f in rm.LEVEL_IDS['chrl']):
                        pass
                    elif slot is not None:
                        struct.pack_into('<H', e, slot, aid)
                    else:
                        ents.append(bytearray(struct.pack('<BB3H', lv, fl, aid, FREE, FREE)))
                        ents.sort(key=lambda x: x[0])
                    tab[cid] = (w3, [bytes(e) for e in ents])
                elif op == 'unlearn':
                    cid, aid = int(t[2]), int(t[3], 16)
                    if cid not in tab:
                        continue
                    w3, ents = tab[cid]
                    ents = [bytearray(e) for e in ents]
                    for e in ents:
                        for f in rm.LEVEL_IDS['chrl']:
                            if struct.unpack_from('<H', e, f)[0] == aid:
                                struct.pack_into('<H', e, f, FREE)
                    ents = [e for e in ents if any(struct.unpack_from('<H', e, f)[0] != FREE for f in rm.LEVEL_IDS['chrl'])]
                    tab[cid] = (w3, [bytes(e) for e in ents])
    out = {}
    if added_text:
        for g in texts:
            arc, pak = base_read(rm.LANG_ARCHIVE % g), base_read(rm.HELP_PACK % g)
            head, ents = rm.mpk_unpack(arc)
            ents = [[e[0], e[1], mt.build_fit(names[g]) if e[0] == rm.NAME_MEMBER else e[2]] for e in ents]
            out[rm.LANG_ARCHIVE % g] = rm.mpk_pack(head, ents)
            pk = mp.parse(pak)
            blobs = [mp.entry(pk, i) for i in range(len(pk['ents']))]
            blobs[0] = mt.build_fit(helps[g])
            out[rm.HELP_PACK % g] = mp.build(pk, blobs)
    return m.pack(), out


# ------------------------------------------------------------------------------------------------ cli
def disc_reader(disc):
    import package_extract as pe
    pk = pe.Package(disc)
    return pk


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    cmd = argv[0]
    if cmd == 'show':
        for ln in open(argv[1], encoding='utf-8').read().split('\n'):
            if ln and not ln.startswith(('name ', 'help ')):
                print(ln[:150])
        return 0
    import package_extract as pe
    pk = pe.Package(argv[1])
    retail = bytes(pk.read_crc(rm.MAIN_CRC))
    if cmd == 'extract':           # the retail base files laid out as the game's paths (host test of the C++ merge)
        os.makedirs(os.path.join(argv[2], 'by_crc'), exist_ok=True)
        open(os.path.join(argv[2], 'by_crc', '%08x.bin' % rm.MAIN_CRC), 'wb').write(retail)
        for g in rm.TEXT_LANGS:
            for path in (rm.LANG_ARCHIVE % g, rm.HELP_PACK % g):
                try:
                    d = pk.read(path)
                except KeyError:
                    continue
                os.makedirs(os.path.dirname(os.path.join(argv[2], path)), exist_ok=True)
                open(os.path.join(argv[2], path), 'wb').write(d)
        return 0
    if cmd == 'diff':
        mods = argv[2]

        def mod_read(p):
            f = os.path.join(mods, p)
            return open(f, 'rb').read() if os.path.exists(f) else pk.read(p)
        mp_ = os.path.join(mods, 'by_crc', '%08x.bin' % rm.MAIN_CRC)
        mod_main = open(mp_, 'rb').read() if os.path.exists(mp_) else retail
        txt = diff(retail, mod_main, pk.read, mod_read)
        open(argv[3], 'w', encoding='utf-8').write(txt)
        print('wrote', argv[3], len(txt.splitlines()), 'lines')
        return 0
    if cmd == 'apply':
        def load(p):   # PATH or PATH@CHARID (moved to that charId first, as the runtime does)
            p, _, to = p.partition('@')
            txt = open(p, encoding='utf-8').read()
            return Additions(relocate(txt, int(to)) if to else txt, os.path.basename(os.path.dirname(os.path.dirname(os.path.abspath(p)))))
        adds = [load(p) for p in argv[3:]]
        main_b, files = apply(retail, pk.read, adds)
        os.makedirs(os.path.join(argv[2], 'by_crc'), exist_ok=True)
        open(os.path.join(argv[2], 'by_crc', '%08x.bin' % rm.MAIN_CRC), 'wb').write(main_b)
        for p, d in files.items():
            os.makedirs(os.path.dirname(os.path.join(argv[2], p)), exist_ok=True)
            open(os.path.join(argv[2], p), 'wb').write(d)
        print('wrote', argv[2], len(main_b), 'bytes main.bin +', len(files), 'text files')
        return 0
    print(__doc__)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
