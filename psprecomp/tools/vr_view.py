#!/usr/bin/env python3
"""vr_view.py LOG DUMP_DIR OUT.png [eye 0|1] [k,k,...] [x[,ipd]]: what an eye sees in the headset, put together from a frame dump
(PSPRECOMP_FRAME_DUMP with a headset): the scene, the HUD's parts at their places ([VRPART] lines, psp_vr.cpp hud_part_place),
or the layers of a menu ([VRLAYER]). x, ipd (menus only): the head moved that many metres to the right, another eye distance."""
import re, sys, math, numpy as np
from PIL import Image
log, d, out = sys.argv[1:4]; eye = int(sys.argv[4]) if len(sys.argv) > 4 else 0
only = {int(x) for x in sys.argv[5].split(',')} if len(sys.argv) > 5 else None
shift = [float(x) for x in sys.argv[6].split(',')] if len(sys.argv) > 6 else [0.]; LAYERS = {}
PARTS = [(0,0,0,0,480,272,0,3,2.5,240,136,2.3/480,0)]
PW = 2*.85*4*math.tan(math.radians(22.5))*480/272; W, H = 800, 800
def raw(n, w, h): return Image.frombytes('RGBA', (w, h), open(f'{d}/{n}.rgba', 'rb').read()).transpose(Image.FLIP_TOP_BOTTOM)
def place(im, yaw, pitch, dist, width, fov, ox=0, oy=0, lift=0):   # the quad's four corners -> the eye's picture (the head looks straight ahead)
    h = width*im.height/im.width; a, p = math.radians(yaw), math.radians(pitch); l, r, u, dn = (math.tan(x) for x in fov); c = []
    for x, y in ((-width/2,h/2),(width/2,h/2),(width/2,-h/2),(-width/2,-h/2)):
        x += ox; y += oy; z = lift-dist; Y = y*math.cos(p)-z*math.sin(p); Z = y*math.sin(p)+z*math.cos(p); X = x*math.cos(a)+Z*math.sin(a); Z = -x*math.sin(a)+Z*math.cos(a)
        c.append(((X/-Z-l)/(r-l)*W, (u-Y/-Z)/(u-dn)*H))
    A = []; b = []
    for (X, Y), (x, y) in zip(c, ((0,0),(im.width,0),(im.width,im.height),(0,im.height))):
        A += [[X,Y,1,0,0,0,-x*X,-x*Y],[0,0,0,X,Y,1,-y*X,-y*Y]]; b += [x, y]
    return im.transform((W, H), Image.PERSPECTIVE, np.linalg.solve(np.array(A, float), np.array(b, float)), Image.BILINEAR)
def upright(im, at, w1, h1, fov, eye_at):   # a layer of a menu: straight across, seen from eye_at
    l, r, u, dn = (math.tan(x) for x in fov); z = eye_at[2]-at[2]
    x0 = ((at[0]-w1/2-eye_at[0])/z-l)/(r-l)*W; x1 = ((at[0]+w1/2-eye_at[0])/z-l)/(r-l)*W; y0 = (u-(at[1]+h1/2-eye_at[1])/z)/(u-dn)*H; y1 = (u-(at[1]-h1/2-eye_at[1])/z)/(u-dn)*H
    sx = im.width/(x1-x0); sy = im.height/(y1-y0)
    return im.transform((W, H), Image.AFFINE, (sx, 0, -x0*sx, 0, sy, -y0*sy), Image.BILINEAR)
def over(bg, im):   # premultiplied
    s = np.asarray(im, float); bg[:] = np.minimum(255, s[..., :3] + bg*(1-s[..., 3:]/255))
pics = []
for l in open(log, errors='replace'):
    if l.startswith('[VRPART]'):
        v = [float(x) for x in re.findall(r'-?\d+\.?\d*(?:e-?\d+)?', l[8:])]
        if v[0] == 0: PARTS = []
        PARTS.append(v[1:])
    if l.startswith('[VRLAYER]'):
        v = [float(x) for x in re.findall(r'-?\d+\.?\d*(?:e-?\d+)?', l[9:])]; LAYERS[int(v[0])] = v[1:]
    m = re.search(r'\[VRDUMP\] (\d+) eyes (\d+)x(\d+) hud (\d+)x(\d+) fight=(\d) burst=(\d) split=(\d) fade=(\S+) fov (\S+) (\S+) (\S+) (\S+)', l)
    if not m or (only and int(m[1]) not in only): continue
    k, w, h, hw, hh, fight, burst, split = map(int, m.group(*range(1, 9))); fov = [float(m[i]) for i in range(10, 14)]
    try: sc = raw(f'eyes_{k}', w, h)
    except (FileNotFoundError, ValueError): continue
    sc.putalpha(255); e = sc.crop((eye*w//2, 0, (eye+1)*w//2, h)); bg = np.zeros((H, W, 3))
    y = re.search(r'layers=1 parts=(\w+) eyes (\S+) (\S+) (\S+)  (\S+) (\S+) (\S+)', l)
    if y and hw:
        at = [[float(y[i]) for i in range(2, 5)], [float(y[i]) for i in range(5, 8)]]
        if len(shift) > 1: mid = (at[0][0]+at[1][0])/2; at[0][0], at[1][0] = mid-shift[1]/2, mid+shift[1]/2
        eye_at = [at[eye][0]+shift[0], *at[eye][1:]]; hud = raw(f'hud_{k}', hw, hh); f = hw/480
        for i, (cx, cy, w1, h1, X, Y, Z, sw, sh) in sorted(LAYERS.items()):
            if int(y[1], 16) >> i & 1: over(bg, upright(hud.crop([int(v*f) for v in (cx, cy, cx+w1, cy+h1)]), (X, Y, Z), sw, sh, fov, eye_at))
        pics.append(Image.fromarray(bg.astype('uint8'))); continue
    if not fight: over(bg, place(sc, 0, 0, 4, PW, fov))
    else: over(bg, e.resize((W, H))); bg *= float(m[9])
    if hw:
        hud = raw(f'hud_{k}', hw, hh); f = hw/480
        for i, (cx,cy,x,y,w1,h1,yaw,pitch,dist,mx,my,size,lift) in enumerate(PARTS):
            if i and not split: break
            if not dist: continue   # a menu's layer
            part = hud.crop([int(v*f) for v in (cx,cy,cx+w1,cy+h1)])
            over(bg, place(part, yaw, pitch, dist, w1*size, fov, (x+w1/2-mx)*size, (my-y-h1/2)*size, lift) if split else place(part, 0, 0, 4, PW, fov))
    pics.append(Image.fromarray(bg.astype('uint8')))
n = 4 if len(pics) > 4 else max(1, len(pics)); s = Image.new('RGB', (n*W, H*((len(pics)+n-1)//n)))
for i, p in enumerate(pics): s.paste(p, (i % n*W, i//n*H))
if len(pics) > 4: s = s.resize((s.width//2, s.height//2))
s.save(out); print(len(pics), 'pictures', s.size)
