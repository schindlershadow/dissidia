#!/usr/bin/env python3
"""Every host-side variable the battle hooks keep has a rollback class (19 Dec, docs/rollback-qa.md "19 Dec: rollback-solid").

A rollback restores guest RAM exactly, but the hooks' C++ state only through hand-kept lists (tagteam.cpp ttser::all, tt_ffa_tag_io, the pause /
lockhold records, the schedule journal). A variable left out comes back with the newest pass's value and a replay with unchanged pads is no longer
exact (#224 / #228 / #233). docs/rb_hoststate.tsv classes every namespace-scope g_* variable and every non-const function static of the files below:

  SIM        decides guest writes or other SIM state in a battle frame: must be restored (ttser::all and friends)
  SAVED      already in a restore list
  VIEW       presentation only (camera, HUD, sound mirrors); not restored
  SESSION    lock-step / delivery / per-session state; not restored on purpose (a re-simulation does not repeat a delivery)
  TRANSIENT  set and consumed inside one pass
  DIAG       logs, test aids' counters
  CONST      set once (env, install)
  UNSURE     looked at, not decided

Fails when a variable has no row (a new global: class it), when a row names a variable that is gone (stale), or a row says SIM (not restored yet).
  rb_hoststate_check.py [--list]   (--list: print the scanned variables, file:line, for writing new rows)
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
RUNTIME = os.path.join(HERE, '..', 'runtime')
TSV = os.path.join(HERE, '..', 'docs', 'rb_hoststate.tsv')
FILES = ['camera.cpp', 'comm_battle.cpp', 'framerate.cpp', 'hooks_models.cpp', 'input.cpp', 'lock_ring.cpp', 'lockhold.cpp', 'netplay.cpp', 'tagteam.cpp',
         'nt_burst.cpp', 'nt_companion.cpp', 'nt_engine.cpp', 'nt_form.cpp', 'tagteam_fx.cpp', 'tagteam_hud.cpp', 'tagteam_net.cpp']
CLASSES = {'SIM', 'SAVED', 'VIEW', 'SESSION', 'TRANSIENT', 'DIAG', 'CONST', 'UNSURE'}
FUNC = re.compile(r'^[A-Za-z_][\w:<>,*&\s]*?\b([A-Za-z_]\w*)\s*\([^;]*\)\s*(const\s*)?\{')


def strip(line):
    """The line without comments and string / char literals (a // inside a string is not a comment)."""
    out, i, n = [], 0, len(line)
    while i < n:
        c = line[i]
        if c == '/' and line[i:i + 2] == '//':
            break
        if c == '/' and line[i:i + 2] == '/*':
            j = line.find('*/', i + 2)
            i = n if j < 0 else j + 2
            continue
        if c in '"\'':
            j = i + 1
            while j < n and line[j] != c:
                j += 2 if line[j] == '\\' else 1
            out.append(c + c)
            i = j + 1
            continue
        out.append(c)
        i += 1
    return ''.join(out)


def depth0_names(code, pat):
    """Tokens matching pat that stand at bracket depth 0 and are followed by = ; [ { or , (a declarator, not a use)."""
    names, d = [], 0
    for m in re.finditer(r'[(){}\[\]]|' + pat, code):
        t = m.group(0)
        if t in '({[':
            d += 1
        elif t in ')}]':
            d -= 1
        elif d == 0 and re.match(r'\s*(=|;|\[|\{|,)', code[m.end():]):
            names.append(t)
    return names


def split0(code):
    """code split at the commas of bracket depth 0 (one piece per declarator)."""
    out, d, cur = [], 0, ''
    for ch in code:
        if ch in '({[<':
            d += 1
        elif ch in ')}]>':
            d -= 1
        if ch == ',' and d == 0:
            out.append(cur)
            cur = ''
        else:
            cur += ch
    return out + [cur]


def scan():
    """{key: 'file:line'}; key = g_name for namespace-scope variables, func:name for function statics."""
    found = {}
    for fn in FILES:
        path = os.path.join(RUNTIME, fn)
        func = None
        with open(path, encoding='utf-8', errors='replace') as f:
            for ln, raw in enumerate(f, 1):
                code = strip(raw.rstrip('\n'))
                if not code.strip() or code.lstrip().startswith('#'):
                    continue
                m = re.match(r'\}\s*(g_\w+)\s*[;={\[]', code)   # the end of a struct written over several lines: `} g_name;`
                if m:
                    found.setdefault(m.group(1), '%s:%d' % (fn, ln))
                if raw[:1] not in ' \t}' :
                    m = FUNC.match(code)
                    if m:
                        func = m.group(1)
                    elif not re.match(r'\s*(namespace|extern|using|typedef|template|return|struct\s+\w+\s*;|class\s+\w+\s*;)', code) and '(' not in code.split('=')[0].split('{')[0]:
                        for nm in depth0_names(code, r'\bg_\w+\b'):
                            found.setdefault(nm, '%s:%d' % (fn, ln))
                if raw[:1] in ' \t' and func:
                    for part in re.split(r';', code):
                        m = re.match(r'\s*(?:\{\s*)*static\s+(?!const\b|constexpr\b|inline\b|void\b)(?:thread_local\s+)?(.*)$', part)
                        if not m:
                            continue
                        decl = m.group(1)
                        tm = re.match(r'(?:std::)?[\w:]+(?:<.*>)?\s*[*&]?\s*', decl)
                        rest = decl[tm.end():] if tm else decl
                        for dcl in split0(rest):
                            dm = re.match(r'\s*[*&]*\s*([A-Za-z_]\w*)', dcl)
                            if dm:
                                found.setdefault('%s:%s' % (func, dm.group(1)), '%s:%d' % (fn, ln))
    return found


def load():
    rows = {}
    with open(TSV, encoding='utf-8') as f:
        for ln, line in enumerate(f, 1):
            if not line.strip() or line.startswith('#'):
                continue
            p = line.rstrip('\n').split('\t')
            rows[p[0]] = (p[2] if len(p) > 2 else '', ln)
    return rows


def main():
    found = scan()
    if '--list' in sys.argv:
        for k in sorted(found):
            print('%s\t%s' % (k, found[k]))
        return 0
    rows = load()
    bad = 0
    for k in sorted(found):
        if k not in rows:
            print('NEW    %-40s %s: no row in docs/rb_hoststate.tsv (class it: SIM must go into ttser::all)' % (k, found[k]))
            bad += 1
    for k, (c, ln) in sorted(rows.items()):
        if c not in CLASSES:
            print('CLASS  %-40s rb_hoststate.tsv:%d: unknown class %r' % (k, ln, c))
            bad += 1
        elif c == 'SIM':
            print('SIM    %-40s rb_hoststate.tsv:%d: decides the simulation but is not restored' % (k, ln))
            bad += 1
        if k not in found:
            print('STALE  %-40s rb_hoststate.tsv:%d: no such variable any more' % (k, ln))
            bad += 1
    print('%d variables scanned, %d rows, %d problems' % (len(found), len(rows), bad))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
