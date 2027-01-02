"""Is a file name from a shared mod, a patch or an archive safe to join to a folder of ours? Python 3 standard library only."""


def is_safe(rel):
    """True for a plain relative path ("obj/p_x.objx") that stays below the folder it is joined to on every system: no
    absolute path, drive letter or stream (":"), "..", empty part, control character, or part made of dots and spaces
    only (Windows drops those, so ".. " is ".." there). A backslash counts as a separator."""
    if not isinstance(rel, str) or ':' in rel or any(ord(c) < 32 for c in rel):
        return False
    return all(part.rstrip('. ') for part in rel.replace('\\', '/').split('/'))
