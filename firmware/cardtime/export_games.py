"""gamecards_data.h: the GAMES face's cards, from the same public-domain deck Card Time is made from
(Byron Knoll's "Vector Playing Cards", all 52; the SVGs are at github.com/notpeter/Vector-Playing-Cards,
rendered to 700 x 1017 PNGs in DECK: rsvg-convert -w 700 -h 1017 -b white X.svg -o X.png).

Big cards (63 x 92, Card Time's own size) are reduced exactly as Card Time reduces its scenes:
LANCZOS, then black / white / red, with a checker for the blues. To fit the watch:
  - number cards and aces are stored as pieces cut from those renders (the corner index, the
    corner pip, one pip of each suit, the ace's big pip) and put back with the deck's pip layouts;
  - court cards and the back are stored as their top half (2 bits a pixel), the bottom half is the
    top turned half round, as on the cards themselves.
Small cards (17 x 24, golf's columns) are a crisp index and a pip.
Run: python3 export_games.py  ->  ../gamecards_data.h"""
import os
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy import ndimage

HERE = os.path.dirname(os.path.abspath(__file__))
DECK = os.environ.get('DECK', '/home/claude/ollee/deck4')
OUT = os.path.join(HERE, '..', 'gamecards_data.h')
RANKS = ['A', '2', '3', '4', '5', '6', '7', '8', '9', '10', 'J', 'Q', 'K']
SUITS = 'SHDC'                                      # the watch's suit order
BW, BH, SS = 63, 92, 8                              # the big card, and Card Time's supersampling
SW, SH = 17, 24

def back_art():                                     # a back in the deck's manner: red, a white lattice, an oval
    w, h = 700, 1017; im = Image.new('RGB', (w, h), (255, 255, 255)); d = ImageDraw.Draw(im)
    d.rounded_rectangle([40, 40, w - 41, h - 41], 28, fill=(200, 30, 30))
    for k in range(-h, w + h, 46):
        d.line([(k, 40), (k + h, 40 + h)], fill=(255, 255, 255), width=7); d.line([(k, 40), (k - h, 40 + h)], fill=(255, 255, 255), width=7)
    d.rounded_rectangle([40, 40, w - 41, h - 41], 28, outline=(255, 255, 255), width=40)
    d.rounded_rectangle([70, 70, w - 71, h - 71], 20, outline=(200, 30, 30), width=14)
    d.ellipse([w / 2 - 150, h / 2 - 190, w / 2 + 150, h / 2 + 190], fill=(200, 30, 30), outline=(255, 255, 255), width=18)
    d.ellipse([w / 2 - 90, h / 2 - 120, w / 2 + 90, h / 2 + 120], outline=(255, 255, 255), width=12)
    return im

def cls(r, g, b, x, y):                             # Card Time's to_panel: 0 black, 1 white, 2 red
    lum = (r * 299 + g * 587 + b * 114) / 1000
    if r > 110 and r > g * 1.6 and r > b * 1.6: return 2
    if lum < 118: return 0
    if b > r + 25 and b > g: return 0 if (x + y) & 1 else 1
    if lum < 150 and (x + y) % 4 == 0: return 0
    return 1

def corner_out(x, y, w, h):                         # outside the card's rounded corner (the watch's own formula)
    cx = 3 - x if x < 3 else x - (w - 4) if x > w - 4 else 0
    cy = 3 - y if y < 3 else y - (h - 4) if y > h - 4 else 0
    return cx * cx + cy * cy > 10

def render(name):
    im = back_art() if name == 'BACK' else Image.open(os.path.join(DECK, name + '.png')).convert('RGB')
    big = im.resize((BW * SS, BH * SS), Image.LANCZOS)
    ImageDraw.Draw(big).rounded_rectangle([0, 0, BW * SS - 1, BH * SS - 1], radius=int(BH * SS * 0.045), outline=(0, 0, 0), width=SS)
    a = np.array(big.resize((BW, BH), Image.LANCZOS)).astype(int)
    return np.array([[3 if corner_out(x, y, BW, BH) else cls(*a[y, x], x, y) for x in range(BW)] for y in range(BH)])

R = {r + s: render(r + s) for s in SUITS for r in RANKS}
R['BACK'] = render('BACK')

def piece(m, y0, y1, x0, x1):
    """the ink of a card's region (black or red), cropped; returns (x, y, mask)"""
    sub = (m[y0:y1, x0:x1] == 0) | (m[y0:y1, x0:x1] == 2)
    ys, xs = np.nonzero(sub)
    return x0 + xs.min(), y0 + ys.min(), sub[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
def biggest(m, y0, y1, x0, x1):
    sub = (m[y0:y1, x0:x1] == 0) | (m[y0:y1, x0:x1] == 2)
    lab, n = ndimage.label(sub)
    k = max(range(1, n + 1), key=lambda i: (lab == i).sum())
    ys, xs = np.nonzero(lab == k)
    return lab[ys.min():ys.max() + 1, xs.min():xs.max() + 1] == k

# the deck's pip layouts (centre x, y in 1/1000 of the card; 1 = upside down), measured on the spades
def png(name): return np.array(Image.open(os.path.join(DECK, name + '.png')).convert('RGB')).astype(int)
LAY = {}
for n in range(2, 11):
    m2 = png(f'{n}S').sum(2) < 380; m2[:, :140] = False; m2[:, -140:] = False
    lab, k = ndimage.label(m2)
    pts = []
    for sl in ndimage.find_objects(lab):
        if sl[0].stop - sl[0].start < 90: continue
        sub = lab[sl] > 0
        top = sub[: sub.shape[0] // 3].sum(); bot = sub[-sub.shape[0] // 3:].sum()
        pts.append((round((sl[1].start + sl[1].stop) / 2 / 700 * 1000), round((sl[0].start + sl[0].stop) / 2 / 1017 * 1000), 1 if top > bot else 0))
    pts.sort(key=lambda p: (p[1], p[0])); assert len(pts) == n, (n, len(pts))
    LAY[n] = pts

blob = bytearray()
def put_bits(x, y, m):
    off = len(blob); h, w = m.shape
    blob.extend([x, y, w, h]); bits = n = 0
    for yy in range(h):
        for xx in range(w):
            bits = bits << 1 | int(m[yy, xx]); n += 1
            if n == 8: blob.append(bits); bits = n = 0
    if n: blob.append(bits << (8 - n))
    return off
def put_half(m):                                    # rows 0 .. BH/2 - 1, 2 bits a pixel
    off = len(blob); v = n = 0
    for yy in range(BH // 2):
        for xx in range(BW):
            v = v << 2 | int(m[yy, xx]); n += 1
            if n == 4: blob.append(v); v = n = 0
    if n: blob.append(v << (2 * (4 - n)))
    return off

# ---- big pieces, cut from the renders
GLY = [put_bits(*piece(R[r + 'S'], 1, 12, 1, 12)) for r in RANKS]               # the corner rank
IPIP = [put_bits(*piece(R['2' + s], 12, 22, 1, 12)) for s in SUITS]             # the corner pip
def centre_pip(s):                                                               # the 3's top pip, upright
    x, y = LAY[3][0][0] * BW // 1000, LAY[3][0][1] * BH // 1000
    return put_bits(0, 0, biggest(R['3' + s], y - 9, y + 9, x - 9, x + 9))
CPIP = [centre_pip(s) for s in SUITS]
ACE = [put_bits(0, 0, piece(R['AS'], 24, 68, 10, 54)[2] if s == 'S' else biggest(R['A' + s], 26, 66, 12, 52)) for s in SUITS]
COURT = [put_half(R[r + s]) for s in SUITS for r in ('J', 'Q', 'K')]
BACK = put_half(R['BACK'])

# ---- small cards: a crisp index and a pip
def index_glyph(r, target, fname='LiberationSansNarrow-Bold'):
    path = '/usr/share/fonts/truetype/liberation/%s.ttf' % fname
    for sz in range(6, 40):
        f = ImageFont.truetype(path, sz); b = f.getbbox('8')
        if b[3] - b[1] >= target: break
    im = Image.new('1', (40, target + 12), 0); d = ImageDraw.Draw(im); d.fontmode = '1'
    d.text((2, 3 - b[1]), r, font=f, fill=1)
    m = np.array(im).astype(bool)
    if r == '10':
        cols = np.nonzero(m.any(0))[0]; gaps = [c for c in range(cols[0], cols[-1]) if not m[:, c].any()]
        if len(gaps) > 1: m = np.delete(m, gaps[1:], axis=1)
    ys, xs = np.nonzero(m)
    return m[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
def small_pip(s, h=5):
    a = png('A' + s); m = (a.sum(2) < 380) | ((a[:, :, 0] > 150) & (a[:, :, 1] < 110))
    m[:300, :] = False; m[-300:, :] = False; m[:, :150] = False; m[:, -150:] = False
    ys, xs = np.nonzero(m); m = m[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
    im = Image.fromarray((m * 255).astype(np.uint8)).resize((max(1, round(m.shape[1] * h / m.shape[0])), h), Image.BOX)
    return np.array(im) >= 100
SGLY = [put_bits(0, 0, index_glyph(r, 7)) for r in RANKS]
SPIP = [put_bits(0, 0, small_pip(s)) for s in SUITS]

with open(OUT, 'w') as f:
    f.write('// made by cardtime/export_games.py from the public-domain deck Card Time uses (Byron Knoll)\n')
    f.write('#define GC_BW %d\n#define GC_BH %d\n#define GC_SW %d\n#define GC_SH %d\n' % (BW, BH, SW, SH))
    f.write('// pieces: x, y, w, h, then 1 bit a pixel; halves: %d x %d rows, 2 bits a pixel (0 K, 1 white, 2 red, 3 outside)\n' % (BW, BH // 2))
    for name, v in (('GC_GLY', GLY), ('GC_IPIP', IPIP), ('GC_CPIP', CPIP), ('GC_ACE', ACE), ('GC_COURT', COURT), ('GC_SGLY', SGLY), ('GC_SPIP', SPIP)):
        f.write('static const uint16_t %s[%d] = {%s};\n' % (name, len(v), ','.join(map(str, v))))
    f.write('#define GC_BACK %d\n' % BACK)
    f.write('static const int16_t GC_LAY[9][10][3] = {%s};   // ranks 2..10: x, y (1/1000), upside down\n' % ','.join(
        '{' + ','.join('{%d,%d,%d}' % p for p in LAY[n]) + '}' for n in range(2, 11)))
    f.write('static const uint8_t GC_BLOB[%d] = {\n' % len(blob))
    for i in range(0, len(blob), 32): f.write(','.join(str(b) for b in blob[i:i + 32]) + ',\n')
    f.write('};\n')
print('wrote', OUT, len(blob), 'bytes')
