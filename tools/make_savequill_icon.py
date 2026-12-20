# Savequill icon, polished: drawn at 1024 px, scaled to 256x256 JPG. Original art.
from PIL import Image, ImageDraw, ImageFilter, ImageFont, ImageChops
import math, sys
out = sys.argv[1]
S = 1024
def lerp(a, b, t): return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(len(a)))
def bez(p0, p1, p2, p3, n=120):
    return [tuple((1 - t) ** 3 * p0[k] + 3 * (1 - t) ** 2 * t * p1[k] + 3 * (1 - t) * t * t * p2[k] + t ** 3 * p3[k] for k in (0, 1))
            for t in (i / n for i in range(n + 1))]
# background: radial teal glow, darker at the corners
bg = Image.new('RGB', (S, S))
px = bg.load()
for y in range(S):
    for x in range(S):
        r = math.hypot(x - 430, y - 360) / 820
        px[x, y] = lerp((40, 190, 170), (8, 52, 62), min(1, r) ** 1.2)
im = bg.convert('RGBA')
def layer(): return Image.new('RGBA', (S, S), (0, 0, 0, 0))
def shadow(mask_layer, off=(18, 26), blur=28, alpha=120):
    a = mask_layer.split()[3].point(lambda v: v * alpha // 255)
    sh = Image.new('RGBA', (S, S), (0, 20, 25, 0)); sh.putalpha(a)
    sh = sh.filter(ImageFilter.GaussianBlur(blur))
    base = layer(); base.paste(sh, off, sh); return base
# --- the save card, tilted a little ---
card = layer(); d = ImageDraw.Draw(card)
x, y, w, h = 210, 200, 470, 590
d.rounded_rectangle([x, y, x + w, y + h], 56, fill=(250, 248, 240))
d.polygon([(x + w - 150, y - 2), (x + w + 2, y - 2), (x + w + 2, y + 150)], fill=(0, 0, 0, 0))   # cut corner
d.polygon([(x + w - 150, y), (x + w, y + 150), (x + w - 150, y + 150)], fill=(214, 224, 218))   # folded flap
for i in range(6):  # contacts
    d.rounded_rectangle([x + 70 + i * 58, y + h - 120, x + 104 + i * 58, y + h - 50], 8, fill=(222, 178, 70))
# label area with handwritten line
d.rounded_rectangle([x + 60, y + 190, x + w - 60, y + 430], 26, fill=(226, 240, 236))
ink = bez((x + 95, y + 320), (x + 150, y + 230), (x + 200, y + 400), (x + 250, y + 300)) + \
      bez((x + 250, y + 300), (x + 290, y + 230), (x + 320, y + 390), (x + 370, y + 290))
d.line(ink, fill=(20, 60, 70), width=16, joint='curve')
for (a, b) in (ink[0], ink[-1]): d.ellipse([a - 8, b - 8, a + 8, b + 8], fill=(20, 60, 70))
d.rounded_rectangle([x + 95, y + 360, x + 300, y + 382], 11, fill=(150, 190, 185))
card = card.rotate(-8, resample=Image.BICUBIC, center=(445, 495))
im = Image.alpha_composite(im, shadow(card))
im = Image.alpha_composite(im, card)
# --- the quill: a curved shaft with a feather on both sides ---
q = layer(); d = ImageDraw.Draw(q)
tip = (585, 545)
shaft = bez(tip, (660, 420), (780, 250), (950, 70), 200)
def side(sign, wmax):
    pts = []
    for i, (sx, sy) in enumerate(shaft):
        t = i / (len(shaft) - 1)
        if t < 0.18: continue
        k = min(len(shaft) - 1, i + 1); dx, dy = shaft[k][0] - shaft[i - 1][0], shaft[k][1] - shaft[i - 1][1]
        L = math.hypot(dx, dy) or 1; nx, ny = -dy / L * sign, dx / L * sign
        wv = wmax * math.sin(math.pi * min(1, (t - 0.18) / 0.82)) ** 0.7
        pts.append((sx + nx * wv, sy + ny * wv))
    return pts
left, right = side(1, 105), side(-1, 62)
start = shaft[int(0.18 * (len(shaft) - 1))]
d.polygon([start] + left + [shaft[-1]], fill=(255, 255, 255))
d.polygon([start] + right + [shaft[-1]], fill=(222, 236, 238))
# barbs: thin lines from the shaft out to the edge, with a couple of notches
for j in range(4, len(left) - 4, 9):
    i = j + int(0.18 * (len(shaft) - 1))
    if i >= len(shaft): break
    d.line([shaft[i], left[j]], fill=(200, 222, 226), width=4)
for j in (len(left) // 3, len(left) * 3 // 5):
    i = j + int(0.18 * (len(shaft) - 1))
    a = left[j]; b = shaft[i]
    d.polygon([a, (a[0] * .6 + b[0] * .4, a[1] * .6 + b[1] * .4), left[j + 6]], fill=(0, 0, 0, 0))
d.line(shaft, fill=(170, 150, 120), width=12, joint='curve')
# metal nib
n0 = shaft[int(0.18 * (len(shaft) - 1))]
d.polygon([tip, (n0[0] - 22, n0[1] - 6), (n0[0] + 12, n0[1] + 18)], fill=(212, 170, 60))
d.polygon([tip, (n0[0] - 4, n0[1] + 6), (n0[0] + 12, n0[1] + 18)], fill=(160, 120, 30))
d.line([tip, (n0[0] - 5, n0[1] + 5)], fill=(60, 40, 10), width=5)
im = Image.alpha_composite(im, shadow(q, (22, 30), 24, 110))
im = Image.alpha_composite(im, q)
# sparkles
sp = layer(); d = ImageDraw.Draw(sp)
for cx, cy, r in ((800, 540, 44), (880, 660, 24), (300, 150, 30)):
    d.polygon([(cx, cy - r), (cx + r * .25, cy - r * .25), (cx + r, cy), (cx + r * .25, cy + r * .25), (cx, cy + r),
               (cx - r * .25, cy + r * .25), (cx - r, cy), (cx - r * .25, cy - r * .25)], fill=(255, 250, 210, 235))
im = Image.alpha_composite(im, sp.filter(ImageFilter.GaussianBlur(1.5)))
# name
f = ImageFont.truetype('/usr/share/fonts/opentype/inter/InterDisplay-ExtraBold.otf', 150)
t = layer(); d = ImageDraw.Draw(t)
tw = d.textlength('Savequill', font=f); tx = (S - tw) / 2
d.text((tx, 830), 'Savequill', font=f, fill=(255, 255, 255))
im = Image.alpha_composite(im, shadow(t, (0, 10), 12, 150))
im = Image.alpha_composite(im, t)
final = im.convert('RGB').resize((256, 256), Image.LANCZOS)
final.save(out, quality=95)
