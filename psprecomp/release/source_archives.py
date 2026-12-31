#!/usr/bin/env python3
"""The sources of the LGPL programs a release carries (ffmpeg, atracdenc with libgha and libsndfile), as files to attach to it:
source_archives.py OUT   writes source-<name>-<version>.tar.*, downloaded from toolchain/versions.json's pinned URLs and checked against its sha256.
The publish job (.github/workflows/psprecomp-release.yml) runs it; third_party_notices.py names the files.
"""
import json
import os
import shutil
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NAMES = ("ffmpeg", "atracdenc", "libgha", "libsndfile")


def archives(versions):
    """[(file name in the release, its versions.json entry)]"""
    pinned = dict(versions["sources"], **versions["music_tools"])
    return [("source-%s-%s.tar.%s" % (n, pinned[n]["version"], pinned[n]["url"].rsplit(".", 1)[1]), pinned[n]) for n in NAMES]


def main(out):
    sys.path.insert(0, os.path.join(ROOT, "toolchain"))
    from build_bundle import fetch
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(ROOT, "toolchain", "versions.json"), encoding="utf-8") as f, tempfile.TemporaryDirectory() as cache:
        for name, entry in archives(json.load(f)):
            shutil.copyfile(fetch(entry, cache), os.path.join(out, name))
            print(name)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
