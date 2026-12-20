# Draws four original 256x256 icon drafts (drawn at 4x, then scaled down for smooth edges).
from PIL import Image, ImageDraw, ImageFont
import math, os, sys
out = sys.argv[1]; os.makedirs(out, exist_ok=True)
S = 1024; F = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
def base(c1, c2):
    im = Image.new('RGB', (S, S)); d = ImageDraw.Draw(im)
    for y in range(S):  # vertical gradient
        t = y / S; d.line([(0, y), (S, y)], fill=tuple(int(c1[i] + (c2[i] - c1[i]) * t) for i in range(3)))
    return im, d
def label(d, text, col=(255, 255, 255)):
    f = ImageFont.truetype(F, 120); w = d.textlength(text, font=f)
    d.text(((S - w) / 2 + 6, 846 + 6), text, font=f, fill=(0, 0, 0, 90))
    d.text(((S - w) / 2, 846), text, font=f, fill=col)
def card(d, x, y, w, h, body, edge):
    # a generic save card: rounded body with a notched corner and a label strip
    d.rounded_rectangle([x, y, x + w, y + h], 48, fill=body, outline=edge, width=18)
    d.polygon([(x + w - 120, y), (x + w, y), (x + w, y + 120)], fill=edge)
    d.rounded_rectangle([x + 70, y + 70, x + w - 170, y + 200], 24, fill=(255, 255, 255))
    for i in range(5): d.rectangle([x + 90 + i * 70, y + h - 110, x + 130 + i * 70, y + h - 40], fill=edge)
def save(im, name):
    im.resize((256, 256), Image.LANCZOS).save(os.path.join(out, name + '.jpg'), quality=95)

# 1. Savewright: a save card with a hammer across it
im, d = base((40, 70, 140), (20, 30, 70))
card(d, 230, 170, 470, 560, (90, 150, 230), (30, 50, 110))
def bar(d, x0, y0, x1, y1, w, col):
    # a rotated rectangle of width w from (x0, y0) to (x1, y1)
    dx, dy = x1 - x0, y1 - y0; L = math.hypot(dx, dy); nx, ny = -dy / L * w / 2, dx / L * w / 2
    d.polygon([(x0 + nx, y0 + ny), (x1 + nx, y1 + ny), (x1 - nx, y1 - ny), (x0 - nx, y0 - ny)], fill=col)
bar(d, 560, 560, 880, 880, 60, (150, 95, 50))                      # handle
bar(d, 560 - 130, 560 + 130, 560 + 130, 560 - 130, 130, (200, 205, 215))  # head, across the handle
bar(d, 560 - 130, 560 + 130, 560 - 75, 560 + 75, 130, (150, 155, 170))    # its striking face
label(d, 'Savewright'); save(im, 'savewright')

# 2. SaveTrove: a chest with a coin and a star
im, d = base((120, 40, 140), (50, 15, 70))
d.rounded_rectangle([200, 380, 824, 760], 40, fill=(160, 95, 40), outline=(90, 50, 20), width=20)
d.pieslice([200, 200, 824, 560], 180, 360, fill=(185, 115, 50), outline=(90, 50, 20), width=20)
d.rectangle([200, 370, 824, 410], fill=(230, 180, 60))
d.rounded_rectangle([462, 400, 562, 520], 18, fill=(240, 200, 70), outline=(120, 80, 20), width=10)
for cx, cy, r in ((300, 330, 70), (720, 300, 60)):
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(250, 210, 60), outline=(170, 120, 20), width=12)
pts = [(512 + (110 if i % 2 == 0 else 45) * math.cos(math.radians(-90 + 36 * i)),
        180 + (110 if i % 2 == 0 else 45) * math.sin(math.radians(-90 + 36 * i))) for i in range(10)]
d.polygon(pts, fill=(255, 240, 120))
label(d, 'SaveTrove'); save(im, 'savetrove')

# 3. Savequill: a quill writing on a save card
im, d = base((20, 120, 110), (10, 50, 50))
card(d, 180, 200, 470, 560, (240, 240, 230), (40, 90, 85))
d.polygon([(860, 120), (920, 170), (560, 720), (520, 690)], fill=(255, 255, 255))     # feather
d.polygon([(860, 120), (700, 260), (560, 720)], fill=(210, 230, 225))
d.line([(900, 150), (540, 705)], fill=(120, 140, 135), width=10)
d.polygon([(520, 690), (560, 720), (500, 790)], fill=(30, 30, 40))                     # nib
label(d, 'Savequill'); save(im, 'savequill')

# 4. SaveMender: a wrench over a save card with a plus sign
im, d = base((200, 70, 50), (100, 25, 25))
card(d, 230, 170, 470, 560, (250, 150, 110), (110, 35, 25))
d.rectangle([425, 395, 505, 595], fill=(255, 255, 255)); d.rectangle([365, 455, 565, 535], fill=(255, 255, 255))
bar(d, 660, 660, 830, 830, 70, (200, 205, 215))                   # wrench handle
d.ellipse([530, 530, 730, 730], fill=(200, 205, 215))              # head
bar(d, 560, 560, 650, 650, 80, (100, 25, 25))                       # the open jaw
label(d, 'SaveMender'); save(im, 'savemender')

# a contact sheet to compare them
sheet = Image.new('RGB', (4 * 256 + 5 * 16, 256 + 32), (30, 30, 30))
for i, n in enumerate(('savewright', 'savetrove', 'savequill', 'savemender')):
    sheet.paste(Image.open(os.path.join(out, n + '.jpg')), (16 + i * 272, 16))
sheet.save(os.path.join(out, 'all_icons.png'))
