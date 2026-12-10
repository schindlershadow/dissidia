#!/usr/bin/env python3
"""Convert an id-named texture pack (<16 hex>.png) to ASTC files (<id>.astc, ARM's .astc container) for phones (issue #145).

Each texture gets the largest block (6x6, then 5x5, then 4x4) whose decoded picture stays within the quality floor (alpha-weighted
PSNR, --min-psnr), so world art shrinks to ~3.6 bits per pixel while text and fine UI keep 4x4. Incremental: a texture whose PNG
did not change (fnv1a64 in the out dir's .astc_src) is not encoded again. Writes <out>/hashes.txt (<id> <fnv1a64 of the .astc>,
the format the game's updater reads, texpack_download.cpp).

  texpack_astc.py --astcenc ~/tools/astc/src/build/Source/astcenc-avx2 SRC_DIR OUT_DIR [-j 8] [--min-psnr 40]
"""
import argparse, concurrent.futures as cf, hashlib, os, shutil, subprocess, sys, tempfile

import numpy as np
from PIL import Image

BLOCKS = ("6x6", "5x5", "4x4")


def fnv_file(path):
    # the game's updater hash (fnv1a64 over the file bytes, as tools/make_hashes.py in the texture repo)
    h = 1469598103934665603
    with open(path, "rb") as f:
        for b in f.read():
            h = ((h ^ b) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return "%016x" % h


def sha_file(path):
    return hashlib.sha1(open(path, "rb").read()).hexdigest()[:16]


def psnr(a, b):
    a = a.astype(np.float64); b = b.astype(np.float64)
    w = a[..., 3:] / 255.0
    mse = (((a[..., :3] - b[..., :3]) ** 2) * w).mean() + ((a[..., 3] - b[..., 3]) ** 2).mean() * 0.25
    return 99.0 if mse < 1e-6 else 10 * np.log10(255.0 ** 2 / mse)


def encode(astcenc, src, dst, min_psnr, quality):
    ref = np.asarray(Image.open(src).convert("RGBA"))
    with tempfile.TemporaryDirectory() as td:
        last = None
        for blk in BLOCKS:
            o = os.path.join(td, blk + ".astc"); d = os.path.join(td, blk + ".png")
            subprocess.run([astcenc, "-cl", src, o, blk, quality, "-silent", "-j", "1"], check=True)
            subprocess.run([astcenc, "-dl", o, d, "-silent", "-j", "1"], check=True)
            q = psnr(ref, np.asarray(Image.open(d).convert("RGBA")))
            last = (o, blk, q)
            if q >= min_psnr:
                break
        shutil.copyfile(last[0], dst + ".tmp")
        os.replace(dst + ".tmp", dst)
        return last[1], last[2]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("src"); ap.add_argument("out")
    ap.add_argument("--astcenc", default=os.path.expanduser("~/tools/astc/src/build/Source/astcenc-avx2"))
    ap.add_argument("-j", type=int, default=os.cpu_count())
    ap.add_argument("--min-psnr", type=float, default=40.0)
    ap.add_argument("--quality", default="-medium")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    state_f = os.path.join(a.out, ".astc_src")
    state = {}
    if os.path.isfile(state_f):
        for line in open(state_f):
            p = line.split()
            if len(p) >= 2: state[p[0]] = p[1:]
    ids = sorted(f[:-4] for f in os.listdir(a.src) if len(f) == 20 and f.endswith(".png"))
    todo = []
    src_hash = {}
    for i in ids:
        h = sha_file(os.path.join(a.src, i + ".png"))
        src_hash[i] = h
        if state.get(i, [None])[0] != h or not os.path.isfile(os.path.join(a.out, i + ".astc")):
            todo.append(i)
    for f in os.listdir(a.out):   # textures removed from the source
        if f.endswith(".astc") and f[:-5] not in src_hash:
            os.remove(os.path.join(a.out, f)); state.pop(f[:-5], None)
    print("texpack_astc: %d textures, %d to encode" % (len(ids), len(todo)), flush=True)
    counts = {}
    with cf.ThreadPoolExecutor(a.j) as ex:
        futs = {ex.submit(encode, a.astcenc, os.path.join(a.src, i + ".png"), os.path.join(a.out, i + ".astc"), a.min_psnr, a.quality): i for i in todo}
        for n, f in enumerate(cf.as_completed(futs), 1):
            i = futs[f]
            blk, q = f.result()
            state[i] = [src_hash[i], blk, "%.1f" % q]
            counts[blk] = counts.get(blk, 0) + 1
            if n % 100 == 0 or n == len(todo):
                print("  %d/%d %s" % (n, len(todo), counts), flush=True)
                with open(state_f, "w") as fh:
                    fh.writelines("%s %s\n" % (k, " ".join(v)) for k, v in sorted(state.items()))
    with open(state_f, "w") as fh:
        fh.writelines("%s %s\n" % (k, " ".join(v)) for k, v in sorted(state.items()))
    with open(os.path.join(a.out, "hashes.txt"), "w") as fh:
        fh.write("# <id> <fnv1a64 of textures/<id>.astc> - written by texpack_astc.py\n")
        for i in ids:
            fh.write("%s %s\n" % (i, fnv_file(os.path.join(a.out, i + ".astc"))))
    tot_src = sum(os.path.getsize(os.path.join(a.src, i + ".png")) for i in ids)
    tot_out = sum(os.path.getsize(os.path.join(a.out, i + ".astc")) for i in ids)
    print("texpack_astc: PNG %.0f MB -> ASTC %.0f MB (%.0f%%)" % (tot_src / 1e6, tot_out / 1e6, 100.0 * tot_out / max(1, tot_src)))


if __name__ == "__main__":
    main()
