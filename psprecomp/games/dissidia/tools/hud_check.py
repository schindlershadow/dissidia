import sys
from PIL import Image
def hud_up(path):
    im = Image.open(path).convert('RGB'); w, h = im.size
    n = 0
    for x0, x1 in ((0, max(2, w // 40)), (w - max(2, w // 40), w)):   # the purple gauge bars at both screen edges, lower third
        for y in range(h * 2 // 3, h, max(1, h // 90)):
            for x in range(x0, x1):
                r, g, b = im.getpixel((x, y))
                if b > 140 and 70 < r < 190 and g < 100 and b > r: n += 1
    return n
if __name__ == '__main__':
    for p in sys.argv[1:]: print(p.split('/')[-1], hud_up(p))
