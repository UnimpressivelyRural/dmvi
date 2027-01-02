"""Makes the plugin's built-in tables: style_names.inc (item names) and ui_font.inc (the screen's lettering).
usage: make_assets.py VEHICLE_PARTS_TXT FONT_WOFF2 OUT_DIR
Names: Kerosene's data/vehicle_parts.txt (MIT). Font: Saira Extra Condensed Bold (SIL OFL 1.1)."""
import sys, re, io, unicodedata, pathlib
from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont
parts, font, out = sys.argv[1], sys.argv[2], pathlib.Path(sys.argv[3])
rows = []
for l in open(parts, encoding='utf8'):
    if not l.startswith('P|'): continue
    _, h, n = l.rstrip('\n').split('|', 2)
    if re.search(r'\d$', n) or len(n) > 40: continue
    n = unicodedata.normalize('NFKD', n).encode('ascii', 'ignore').decode().strip().replace('"', '').replace('\\', '')
    if n: rows.append((h, n))
rows.sort()
with open(out / 'style_names.inc', 'w') as f:
    f.write('// Item hash and English name, one per line. From Kerosene (MIT), data/vehicle_parts.txt.\n')
    for h, n in rows: f.write('"%s%s\\n"\n' % (h, n))
print(len(rows), 'names')
t = TTFont(font); t.flavor = None; b = io.BytesIO(); t.save(b)
CH = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/.,'&!?()-:+#ÄÖÜ"
W, H = 1024, 256
im = Image.new('L', (W, H), 0); d = ImageDraw.Draw(im); g = []
x = y = 0
for size in (64, 32):
    b.seek(0); f = ImageFont.truetype(b, size)
    asc = f.getbbox('H', anchor='ls'); cap = -asc[1]; line = int(size * 1.0) + 6
    x = 2
    for c in CH:
        l, tp, r, bt = f.getbbox(c, anchor='ls')
        w = r - l
        if x + w + 4 > W: x = 2; y += line
        base = y + 3 + int(size * .78)
        d.text((x - l, base), c, font=f, fill=255, anchor='ls')
        # u, v of the box one pixel around it; offsets from the pen on the baseline
        top = base + tp - 1; bot = base + bt + 1
        g.append((size, c, x - 1, top, w + 2, bot - top, l - 1, tp - 1, f.getlength(c), cap))
        x += w + 4
    y += line
print('used', y, 'of', H); assert y <= H
S = 4  # the back arrow and the two chevrons, drawn 4 times as large and made small
def shape(x, y, w, h, *lines):
    a = Image.new('L', (w * S, h * S), 0); k = ImageDraw.Draw(a)
    for pts, t in lines: k.line([(px * S, py * S) for px, py in pts], fill=255, width=t * S, joint='curve')
    im.paste(a.resize((w, h), Image.LANCZOS), (x, y))
shape(8, 190, 60, 44, ([(6, 22), (56, 22)], 5), ([(20, 8), (6, 22), (20, 36)], 5))
shape(80, 190, 36, 60, ([(28, 6), (8, 30), (28, 54)], 7))
shape(128, 190, 36, 60, ([(8, 6), (28, 30), (8, 54)], 7))
im.save('/tmp/uifont.png')
raw = im.tobytes(); rle = bytearray(); i = 0
while i < len(raw):
    j = i
    while j < len(raw) and raw[j] == raw[i] and j - i < 255: j += 1
    if raw[i] in (0, 255): rle += bytes((raw[i], j - i)); i = j
    else: rle.append(raw[i]); i += 1
print(len(rle), 'bytes')
with open(out / 'ui_font.inc', 'w') as f:
    f.write('// Saira Extra Condensed Bold, SIL OFL 1.1 (github.com/Omnibus-Type/Saira). %dx%d, 8 bits; 0 and 255 are followed by a count.\n' % (W, H))
    for k in range(0, len(rle), 32): f.write(','.join(map(str, rle[k:k + 32])) + ',\n')
with open(out / 'ui_font.luau.txt', 'w') as f:
    for size in (64, 32):
        q = [e for e in g if e[0] == size]
        f.write('[%d] = { cap = %d, glyphs = {\n' % (size, q[0][9]))
        for _, c, u, v, w, h, ox, oy, adv, _ in q: f.write('    ["%s"] = { %d, %d, %d, %d, %d, %d, %.2f },\n' % (c, u, v, w, h, ox, oy, adv))
        f.write('} },\n')
