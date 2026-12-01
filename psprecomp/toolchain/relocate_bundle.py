#!/usr/bin/env python3
"""Make a toolchain bundle usable from where it is now.

    relocate_bundle.py <bundle-dir>      (also fixes <bundle-dir>.host next to it, when there is one)

A bundle built or cached on another CI runner holds that runner's absolute paths in a few generated text files
(toolchain-cross.cmake, deps .pc files, ...).  Every absolute path ending in ".../<bundle-name>[.host]" is rewritten to the
bundle's current location.  Idempotent; only small text files of known kinds are touched.  Safe to call on every build.
"""
import os
import re
import sys

EXTS = (".cmake", ".pc", ".json", ".txt", ".la", ".cfg", ".mak", ".ini")
SKIP_DIRS = ("zig", "cmake", "bin", "lib", "doc", "share")   # tools and libraries: no generated paths of ours (deps/lib/pkgconfig is walked explicitly)


def relocate_tree(root, names, new_parent):
    """Rewrite '<any abs dir>/<name>' -> '<new_parent>/<name>' (for each name) in text files below root. Returns the changed files."""
    pats = [(re.compile(r"(?<![\w.~}-])/(?:[^\s\"';()]*/)?" + re.escape(n) + r"(?=[/\s\"';()]|$)"),
             new_parent.replace("\\", "/") + "/" + n) for n in names]
    changed = []
    for d, dirs, files in os.walk(root):
        rel = os.path.relpath(d, root)
        if rel == ".":
            dirs[:] = [x for x in dirs if x not in SKIP_DIRS and x != "deps"] + (["deps"] if "deps" in dirs else [])
        elif rel == "deps":
            dirs[:] = [x for x in dirs if x == "lib"]
        elif rel == os.path.join("deps", "lib"):
            dirs[:] = [x for x in dirs if x == "pkgconfig"]
        for fn in files:
            if not fn.endswith(EXTS):
                continue
            p = os.path.join(d, fn)
            try:
                if os.path.getsize(p) > 1 << 20:
                    continue
                with open(p, encoding="utf-8") as f:
                    text = f.read()
            except (OSError, UnicodeDecodeError):
                continue
            out = text
            for pat, new in pats:
                out = pat.sub(lambda m, new=new: new, out)
            if out != text:
                with open(p, "w", encoding="utf-8", newline="") as f:
                    f.write(out)
                changed.append(p)
    return changed


def relocate(bundle):
    bundle = os.path.abspath(bundle).rstrip("/")
    changed = []
    for b in (bundle, bundle + ".host"):
        if os.path.isdir(b):
            changed += relocate_tree(b, [os.path.basename(bundle), os.path.basename(bundle) + ".host"], os.path.dirname(b))
    return changed


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    ch = relocate(sys.argv[1])
    print("relocate_bundle: %d file(s) rewritten" % len(ch))
