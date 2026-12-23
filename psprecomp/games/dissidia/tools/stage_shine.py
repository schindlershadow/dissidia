#!/usr/bin/env python3
"""Finds the light sources of the stages, for the `shine` lines of stage_lights.txt (docs/GRAPHICS.md "Stage pieces").
  stage_shine.py --work W --out O [--stages 9,15]            one sheet per stage: views, and its bright textures with hash and vertex format
  stage_shine.py --work W --out O --lights FILE [--stages ..]  before / after: a view without and with the marks, what rises above paper white in magenta"""
import argparse, glob, os, re, shutil, time
from concurrent.futures import ThreadPoolExecutor
import numpy as np
from PIL import Image, ImageDraw
import hdr_check as h
import battle_test as bt


def views(work, out, stage, extra, times, first=None):
    script = out + '.txt'
    with open(script, 'w') as f:
        f.write('600 tap CROSS 100\n' + ''.join('%d rec 1 %s/rec\n' % (t, out) for t in times) + '%d mark end\n' % (times[-1] + 2000))
    env = dict(h.ENV, **bt.fast_boot_env(stage=stage))
    env.update(extra, PSPRECOMP_TEST_PLAYER_CHAR=str(bt.CHAR_ID['terra']), PSPRECOMP_TEST_DIRECT_BATTLE=bt.DIRECT_WALK)
    xp, g = h.game(work, out, env, script)
    try:
        g.start()
        bt.walk_direct(g)
        end = time.time() + 40
        while time.time() < end and g.alive() and len(glob.glob(out + '/rec/*.f32')) < len(times):
            if first and glob.glob(out + '/rec/*.f32'):
                first = first()
            time.sleep(0.1)
        time.sleep(0.5)
    finally:
        g.stop()
        xp.terminate()
    with open(g.log, errors='replace') as f:
        return list(h.pictures(out + '/rec')), f.read()


def rgb(a):
    return Image.fromarray((np.clip(a, 0, 1) ** (1 / 2.2) * 255).astype('uint8'))


def survey(work, out, stage):
    tex = '%s/tex%d' % (out, stage)
    shutil.rmtree(tex, ignore_errors=True)
    os.makedirs(tex)
    pics, log = views(work, '%s/%d' % (out, stage), stage, {'PSPRECOMP_SHINE_LOG': '1', 'PSPRECOMP_TEX_DUMP': 'hash', 'PSPRECOMP_TEX_DUMP_DIR': tex}, (1000, 1800, 2600, 3400))
    rows = []
    for s, hsh, vt, depth, blend in re.findall(r'\[SHINE\] stage (-?\d+) piece (\w+) (\w+) depth=(\d) blend=(\w+)', log):
        f = '%s/%s.tga' % (tex, hsh)
        if int(s) != stage or depth != '1' or not os.path.exists(f):
            continue
        im = Image.open(f).convert('RGBA')
        a = np.asarray(im).astype(float) / 255
        bright = float(((a[..., :3].max(2) > 0.7) & (a[..., 3] > 0.3)).mean())
        if bright > 0.002:   # low: a galaxy with a small bright core is under 1 % of its texture
            rows.append((bright, hsh, vt, blend, im))
    rows.sort(key=lambda r: -r[0])
    sheet = Image.new('RGB', (1920, 272 + 150 * ((len(rows) + 11) // 12)), (40, 40, 40))
    for i, p in enumerate(pics[:4]):
        sheet.paste(rgb(p).resize((480, 272)), (480 * i, 0))
    d = ImageDraw.Draw(sheet)
    for i, (bright, hsh, vt, blend, im) in enumerate(rows):
        x, y = 160 * (i % 12), 276 + 150 * (i // 12)
        im = im.resize((108, 108))
        sheet.paste(im.convert('RGB'), (x, y))
        d.text((x, y + 110), '%s %s\n%s %d%%' % (hsh, vt[4:], blend, 100 * bright), fill=(255, 255, 255))
    sheet.save('%s/stage%d.png' % (out, stage))
    return 'stage %d: %d views, %d bright textures' % (stage, len(pics), len(rows))


def compare(work, out, stage, lights):
    o = '%s/ba%d' % (out, stage)
    marks = o + '.lights'
    with open(lights) as f:
        text = f.read()
    with open(marks, 'w') as f:
        f.write(re.sub(r'(shine \w+ \w+) \d', r'\1 0', text))

    def switch_on():
        with open(marks, 'w') as f:
            f.write(text)
    pics, _ = views(work, o, stage, {'PSPRECOMP_STAGE_LIGHTS': os.path.abspath(marks)}, (1000, 3400), switch_on)
    sheet = Image.new('RGB', (1920, 544))
    for i, p in enumerate((pics[0], pics[-1])):   # magenta = above paper white, the more the brighter
        a = np.asarray(rgb(p)).astype(float)
        k = np.clip((p.max(2) - 1.02) / 2, 0, 1)[..., None]
        a = np.where(k > 0, a * 0.3 + np.array([255, 0, 255]) * (0.25 + 0.45 * k), a)
        sheet.paste(Image.fromarray(a.astype('uint8')), (960 * i, 0))
    ImageDraw.Draw(sheet).text((400, 5), 'stage %d: without | with marks' % stage, fill=(255, 255, 0))
    sheet.save('%s/after%d.png' % (out, stage))
    return 'stage %d: %s pixels above paper white, brightest %s' % (stage, [int((p.max(2) > 1.05).sum()) for p in pics], ['%.1fx' % p.max() for p in pics])


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--work', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--stages', default=','.join(map(str, sorted(bt.STAGE_INDEX))))
    ap.add_argument('--lights')
    ap.add_argument('--jobs', type=int, default=3)
    a = ap.parse_args()
    out = os.path.abspath(os.path.expanduser(a.out))
    os.makedirs(out, exist_ok=True)

    def one(s):
        try:
            return compare(a.work, out, s, a.lights) if a.lights else survey(a.work, out, s)
        except Exception as e:
            return 'stage %d: %r' % (s, e)
    with ThreadPoolExecutor(a.jobs) as p:
        for r in p.map(one, [int(s) for s in a.stages.split(',')]):
            print(r, flush=True)
