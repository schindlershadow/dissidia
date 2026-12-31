"""Files of a mod folder: written whole or not at all, and never outside it."""
import json
import os
import re
import tempfile


def write_file(path, data):
    """The file holds either its old content or all of `data` (bytes), also when Blender ends in the middle."""
    path = os.path.realpath(path)
    fd, tmp = tempfile.mkstemp(prefix='.' + os.path.basename(path) + '.', dir=os.path.dirname(path))
    try:
        with os.fdopen(fd, 'wb') as f:
            f.write(data)
        try:
            mode = os.stat(path).st_mode & 0o777
        except OSError:
            um = os.umask(0)
            os.umask(um)
            mode = 0o666 & ~um
        os.chmod(tmp, mode)
        os.replace(tmp, path)
    except BaseException:
        os.remove(tmp)
        raise


def write_json(path, obj):
    write_file(path, (json.dumps(obj, indent=1, ensure_ascii=False) + '\n').encode('utf-8'))


def inside(root, rel):
    """root/rel, or None when rel is not a file name below root (a mod's own files name others: they are not trusted)."""
    if not isinstance(rel, str) or re.search(r'[:\\\0]', rel) or '..' in rel.split('/') or os.path.isabs(rel):
        return None
    p, r = os.path.realpath(os.path.join(root, rel)), os.path.realpath(root)
    return os.path.join(root, rel) if p.startswith(r + os.sep) else None


def _bare(x):
    if isinstance(x, dict):
        return {k: _bare(v) for k, v in x.items() if not k.startswith('_')}
    return [_bare(v) for v in x] if isinstance(x, list) else x


def keep_notes(old, new):
    """The "_..." keys (hand-written notes, the Studio's marks) of `old` put on what is still the same in `new`; one `new`
    has itself stays. An entry of a list is the same when all its other values are. -> anything added"""
    added = False
    if isinstance(old, dict) and isinstance(new, dict):
        for k, v in old.items():
            if k.startswith('_'):
                if k not in new:
                    new[k] = v
                    added = True
            elif k in new:
                added |= keep_notes(v, new[k])
    elif isinstance(old, list) and isinstance(new, list):
        free = [(_bare(x), x) for x in old if isinstance(x, (dict, list))]
        for y in new:
            if isinstance(y, (dict, list)):
                b = _bare(y)
                i = next((i for i, (a, _) in enumerate(free) if a == b), None)
                if i is not None:
                    added |= keep_notes(free.pop(i)[1], y)
    return added


def sync_dir(src, dst, was):
    """dst gets src's files (only those that differ are written). Taken out of it: what `was`, the same made from dst's
    earlier content, has and src hasn't; any other file in dst is somebody's own and stays. -> [changed relative paths]"""
    changed = []
    for dp, dns, fns in os.walk(src):
        rel = os.path.relpath(dp, src)
        os.makedirs(os.path.join(dst, rel), exist_ok=True)
        for f in fns:
            d = os.path.join(dst, rel, f)
            with open(os.path.join(dp, f), 'rb') as s:
                new = s.read()
            old = None
            if os.path.exists(d):
                with open(d, 'rb') as o:
                    old = o.read()
            if old != new:
                write_file(d, new)
                changed.append(os.path.normpath(os.path.join(rel, f)))
    for dp, dns, fns in os.walk(was):
        rel = os.path.relpath(dp, was)
        for f in fns:
            d = os.path.join(dst, rel, f)
            if not os.path.exists(os.path.join(src, rel, f)) and os.path.isfile(d):
                os.remove(d)
                changed.append(os.path.normpath(os.path.join(rel, f)) + ' (removed)')
    return changed
