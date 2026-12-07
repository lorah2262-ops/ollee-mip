"""Glyphs the new faces draw at run time: Poppins Light digits (MOON, NIGHT SKY: 30 px; BLOOM: 27 px)
and the ATELIER date dial's italic numbers 1..31 (Gelasio Italic 13). 1 bit, rows of bytes, MSB left.
Writes out/fonts.json: [name, [[char, w, h, dx, dy, adv, bytes...], ...]] (dx, dy from the pen on the baseline)."""
import os, json
from PIL import Image, ImageDraw, ImageFont
HERE = os.path.dirname(os.path.abspath(__file__))
POP = '/usr/share/fonts/truetype/google-fonts/Poppins-Light.ttf'
GEL = '/usr/share/fonts/truetype/google-fonts/ofl/gelasio/Gelasio-Italic[wght].ttf'
def bits(m, w, h):
    out = []
    for y in range(h):
        for x0 in range(0, w, 8):
            b = 0
            for k in range(8):
                if x0 + k < w and m.getpixel((x0 + k, y)): b |= 0x80 >> k
            out.append(b)
    return out
def glyph(f, s, anchor='ls'):
    im = Image.new('1', (120, 80), 0); d = ImageDraw.Draw(im); d.fontmode = '1'
    ox, oy = 40, 50
    d.text((ox, oy), s, font=f, fill=1, anchor=anchor)
    bb = im.getbbox()
    if not bb: return [s, 0, 0, 0, 0, round(f.getlength(s))]
    x0, y0, x1, y1 = bb
    c = im.crop(bb)
    return [s, x1 - x0, y1 - y0, x0 - ox, y0 - oy, round(f.getlength(s))] + bits(c, x1 - x0, y1 - y0)
out = {}
for name, size in (('pop30', 30), ('pop27', 27)):
    f = ImageFont.truetype(POP, size)
    out[name] = [glyph(f, ch) for ch in '0123456789:']
fg = ImageFont.truetype(GEL, 13)
out['gel13'] = [glyph(fg, str(n), 'mm') for n in range(1, 32)]
json.dump(out, open(os.path.join(HERE, 'out', 'fonts.json'), 'w'))
print({k: sum(len(g) - 6 for g in v) for k, v in out.items()})
