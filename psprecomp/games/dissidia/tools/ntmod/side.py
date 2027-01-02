"""Work of a build side by side, in processes of its own. What runs there is a function at the top of a module: Windows and macOS start each process from nothing."""
from concurrent.futures import ProcessPoolExecutor


def _run(like, fn, a):
    import charmod
    charmod.Disc.like = like                             # (nt_fighter.py's, a new process has not got it)
    return fn(*a)


def start(pool, fn, *a):
    """fn(*a) in the pool (None: here and now) -> what waits for its result"""
    import charmod
    if pool is None:
        out = fn(*a)
        return lambda: out
    return pool.submit(_run, charmod.Disc.like, fn, a).result


def each(fn, work, jobs):
    """fn(*a) for each a of `work`, `jobs` at a time -> the results in order"""
    if jobs < 2 or len(work) < 2:
        return [fn(*a) for a in work]
    with ProcessPoolExecutor(min(jobs, len(work))) as pool:
        return [wait() for wait in [start(pool, fn, *a) for a in work]]
