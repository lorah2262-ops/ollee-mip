"""gamecards_data.h: the GAMES face's cards, cut from the same public-domain deck (Byron Knoll) that
CARD TIME is made from, so the games' cards look like Card Time's.

The watch draws a card from pieces at four sizes (17x24, 36x50, 50x70, 62x88): the corner index
(the deck's own rank letters and a small pip), the pips (spade and heart from the deck; diamond and
club drawn to match), the ace's big pip (the deck's ornate ace of spades), the pip layouts measured
from the deck, and the court cards' pictures (J Q K, black and red), reduced exactly as Card Time
reduces its scenes: black, white and red, with a checker for the blues.
Needs the deck PNGs (DECK below). Run: python3 export_games.py  ->  ../gamecards_data.h"""
import os, sys
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

HERE = os.path.dirname(os.path.abspath(__file__))
DECK = os.environ.get('DECK', '/home/claude/ollee/cardtime')
OUT = os.path.join(HERE, '..', 'gamecards_data.h')
SIZES = [(17, 24), (36, 50), (50, 70), (62, 88)]
RANKS = ['A', '2', '3', '4', '5', '6', '7', '8', '9', '10', 'J', 'Q', 'K']
# per size: rank height, index pip height, centre pip height, ace pip height
P = {24: (7, 5, 0, 0), 50: (8, 6, 7, 19), 70: (10, 7, 10, 27), 88: (11, 8, 12, 34)}
# the corner index: Helvetica-like, as on the deck, but drawn as crisp pixels (a font hinted to the size)
from PIL import ImageFont
IDXF = {24: 'LiberationSansNarrow-Bold', 50: 'LiberationSansNarrow-Bold', 70: 'LiberationSansNarrow-Regular', 88: 'LiberationSansNarrow-Regular'}
def index_glyph(r, target, fname):
    path = '/usr/share/fonts/truetype/liberation/%s.ttf' % fname
    for sz in range(6, 40):
        f = ImageFont.truetype(path, sz); b = f.getbbox('8')
        if b[3] - b[1] >= target: break
    im = Image.new('1', (40, target + 12), 0); d = ImageDraw.Draw(im); d.fontmode = '1'
    d.text((2, 3 - b[1]), r, font=f, fill=1)
    m = np.array(im).astype(bool)
    if r == '10':                                                # close up the 1 and the 0 a little, like the deck
        cols = np.nonzero(m.any(0))[0]; gaps = [c for c in range(cols[0], cols[-1]) if not m[:, c].any()]
        if len(gaps) > 1: m = np.delete(m, gaps[1:], axis=1)
    return crop(m)

def png(name): return np.array(Image.open(os.path.join(DECK, name + '.png')).convert('RGB')).astype(int)
def ink(a, red=False):
    k = a.sum(2) < 380
    if red: k |= (a[:, :, 0] > 150) & (a[:, :, 1] < 110)
    return k
def crop(m):
    ys, xs = np.nonzero(m)
    return m[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
def comp_at(m, y0, y1, x0, x1, pick='largest'):
    sub = m[y0:y1, x0:x1]
    lab, n = ndimage.label(sub)
    best = max(range(1, n + 1), key=lambda i: (lab == i).sum())
    return crop(lab == best)

# ---- the hi-res pieces
GLY = {}
for r in RANKS:
    a = png(r + 'S'); m = ink(a)
    m[:6, :] = False; m[:, :6] = False                          # the card's own outline
    reg = m[14:128, 0:136]
    GLY[r] = crop(reg)
spade = comp_at(ink(png('3S')), 380, 640, 250, 450)
heart = comp_at(ink(png('3H'), True), 380, 640, 250, 450)
ace_s = comp_at(ink(png('AS')), 250, 800, 100, 600)              # the ornate ace (white lines inside)
ace_s = crop(ink(png('AS'))[250:800, 100:600]) if ace_s.sum() < 1000 else ace_s
def drawn(kind, h=400):
    w = int(h * spade.shape[1] / spade.shape[0])
    im = Image.new('L', (w, h), 0); d = ImageDraw.Draw(im)
    if kind == 'D':
        cx, cy = w / 2, h / 2; pts = []
        import math
        for t in range(0, 360, 3):                               # a diamond with gently curved sides
            a = math.radians(t); c, s = math.cos(a), math.sin(a)
            r = 1 / (abs(c) ** 0.86 + abs(s) ** 0.86) ** (1 / 0.86)
            pts.append((cx + c * r * w * 0.42, cy + s * r * h * 0.5))
        d.polygon(pts, fill=255)
    else:                                                        # a club: three balls and a flared stem
        R = w * 0.24
        for (x, y) in ((0.5, 0.27), (0.25, 0.56), (0.75, 0.56)):
            d.ellipse((x * w - R, y * h - R, x * w + R, y * h + R), fill=255)
        d.polygon([(w * 0.47, h * 0.45), (w * 0.53, h * 0.45), (w * 0.60, h * 0.88), (w * 0.72, h * 0.99), (w * 0.28, h * 0.99), (w * 0.40, h * 0.88)], fill=255)
    return np.array(im) > 127
PIP = [spade, heart, drawn('D'), drawn('C')]                     # suit order: spades, hearts, diamonds, clubs

def fit(m, h, w=None, thr=0.45):
    """Reduce a hi-res mask to h rows (keeping its shape), by area."""
    if w is None: w = max(1, round(m.shape[1] * h / m.shape[0]))
    im = Image.fromarray((m * 255).astype(np.uint8)).resize((w, h), Image.BOX)
    return np.array(im) / 255.0 >= thr

# ---- pip layouts, measured from the deck (centre x, y in 1/1000 of the card, upside down)
LAY = {}
for n in range(2, 11):
    m = ink(png(f'{n}S')); m[:260, :] = False; m[-260:, :] = False
    m[:, :140] = False; m[:, -140:] = False                      # leave the corner indices out
    m2 = ink(png(f'{n}S')); m2[:, :140] = False; m2[:, -140:] = False
    lab, k = ndimage.label(m2)
    pts = []
    for sl in ndimage.find_objects(lab):
        hh = sl[0].stop - sl[0].start
        if hh < 90: continue
        cy = (sl[0].start + sl[0].stop) / 2 / 1017; cx = (sl[1].start + sl[1].stop) / 2 / 700
        sub = (lab[sl] > 0)
        top = sub[: sub.shape[0] // 3].sum(); bot = sub[-sub.shape[0] // 3:].sum()
        pts.append((round(cx * 1000), round(cy * 1000), 1 if top > bot else 0))   # a spade's point is up: more ink below
    pts.sort(key=lambda p: (p[1], p[0]))
    assert len(pts) == n, (n, len(pts))
    LAY[n] = pts

# ---- the court pictures, reduced like Card Time (black, white, red; blue as a checker)
def classify(r, g, b, x, y):
    lum = (r * 299 + g * 587 + b * 114) / 1000
    if r > 110 and r > g * 1.6 and r > b * 1.6: return 2
    if lum < 118: return 0
    if b > r + 25 and b > g: return 0 if (x + y) & 1 else 1
    if lum < 150 and (x + y) % 4 == 0: return 0
    return 1
FR = (92, 92, 608, 925)                                          # the court frame in the deck's 700 x 1017
def court(name, w, h):
    im = Image.open(os.path.join(DECK, name + '.png')).convert('RGB').crop((FR[0] + 3, FR[1] + 3, FR[2] - 2, FR[3] - 2)).resize((w, h), Image.LANCZOS)
    a = np.array(im).astype(int)
    return [[classify(*a[y, x], x, y) for x in range(w)] for y in range(h)]

blob = bytearray()
def put_bits(m):
    off = len(blob); h, w = m.shape
    blob.extend([w, h]); bits = 0; n = 0
    for y in range(h):
        for x in range(w):
            bits = bits << 1 | int(m[y, x]); n += 1
            if n == 8: blob.append(bits); bits = n = 0
    if n: blob.append(bits << (8 - n))
    return off
def put_2bpp(rows):
    off = len(blob); h = len(rows); w = len(rows[0])
    blob.extend([w, h]); v = n = 0
    for row in rows:
        for c in row:
            v = v << 2 | c; n += 1
            if n == 4: blob.append(v); v = n = 0
    if n: blob.append(v << (2 * (4 - n)))
    return off

def crown(kind, h=300):
    w = int(h * 1.6); im = Image.new('L', (w, h), 0); d = ImageDraw.Draw(im)
    if kind == 'K':                                              # three points with balls, a band
        d.polygon([(0.06 * w, 0.62 * h), (0.10 * w, 0.18 * h), (0.30 * w, 0.48 * h), (0.5 * w, 0.08 * h), (0.70 * w, 0.48 * h), (0.90 * w, 0.18 * h), (0.94 * w, 0.62 * h)], fill=255)
        for x, y in ((0.10, 0.12), (0.5, 0.04), (0.90, 0.12)): d.ellipse(((x - 0.06) * w, (y - 0.0) * h - 0.06 * w, (x + 0.06) * w, y * h + 0.06 * w), fill=255)
        d.rectangle((0.06 * w, 0.70 * h, 0.94 * w, 1.0 * h), fill=255)
    elif kind == 'Q':                                            # a tiara: five points, a taller middle, a band
        pts = [(0.04 * w, 0.66 * h)]
        for i, x in enumerate((0.04, 0.27, 0.5, 0.73, 0.96)):
            pts += [(x * w, (0.0 if i == 2 else 0.26) * h)]
            if i < 4: pts += [((x + 0.115) * w, 0.56 * h)]
        pts += [(0.96 * w, 0.66 * h)]
        d.polygon(pts, fill=255); d.rectangle((0.04 * w, 0.74 * h, 0.96 * w, 1.0 * h), fill=255)
    else:                                                        # J: a soft cap with a feather
        d.chord((0.08 * w, 0.18 * h, 0.80 * w, 1.25 * h), 180, 360, fill=255)
        d.rectangle((0.02 * w, 0.72 * h, 0.86 * w, 1.0 * h), fill=255)
        d.polygon([(0.62 * w, 0.3 * h), (0.98 * w, 0.0 * h), (0.86 * w, 0.42 * h), (0.70 * w, 0.52 * h)], fill=255)
    return np.array(im) > 127
CRN = {r: crown(r) for r in 'JQK'}
G, IP, CP, AP, CT = [], [], [], [], []
for (w, h) in SIZES:
    gh, ph, cph, aph = P[h]
    G.append([put_bits(index_glyph(r, gh, IDXF[h])) for r in RANKS])
    IP.append([put_bits(fit(PIP[s], ph, thr=0.35)) for s in range(4)])
    if cph:
        CP.append([put_bits(fit(PIP[s], cph)) for s in range(4)])
        AP.append([put_bits(fit(ace_s if s == 0 and h >= 88 else PIP[s], aph, thr=0.5)) for s in range(4)])
        fh = round((FR[3] - FR[1]) / 1017 * h); half = fh // 2
        ch = max(5, half * 30 // 100); bh = max(8, half * 50 // 100)
        CT.append([put_bits(fit(CRN[r], ch, thr=0.4)) for r in 'JQK'] + [put_bits(fit(GLY[r], bh, thr=0.3)) for r in 'JQK'])
    else:
        CP.append([0xFFFF] * 4); AP.append([0xFFFF] * 4); CT.append([0xFFFF] * 6)

with open(OUT, 'w') as f:
    f.write('// made by cardtime/export_games.py from the public-domain deck Card Time uses (Byron Knoll)\n')
    f.write('#define GC_N %d\n' % len(SIZES))
    f.write('static const uint8_t GC_W[GC_N] = {%s}, GC_H[GC_N] = {%s};\n' % (','.join(str(s[0]) for s in SIZES), ','.join(str(s[1]) for s in SIZES)))
    f.write('static const uint16_t GC_FX[GC_N] = {%s};   // the court frame: left, top in px (x and y from the deck)\n' % ','.join(str(round(FR[0] / 700 * w)) for (w, h) in SIZES))
    f.write('static const uint16_t GC_FY[GC_N] = {%s};\n' % ','.join(str(round(FR[1] / 1017 * h)) for (w, h) in SIZES))
    def arr(name, A, n):
        f.write('static const uint16_t %s[GC_N][%d] = {%s};\n' % (name, n, ','.join('{' + ','.join(str(v) for v in row) + '}' for row in A)))
    arr('GC_GLY', G, 13); arr('GC_IPIP', IP, 4); arr('GC_CPIP', CP, 4); arr('GC_ACE', AP, 4); arr('GC_CRT', CT, 6)
    f.write('static const int16_t GC_LAY[9][10][3] = {%s};   // ranks 2..10: x, y (1/1000), upside down\n' % ','.join(
        '{' + ','.join('{%d,%d,%d}' % p for p in LAY[n]) + '}' for n in range(2, 11)))
    f.write('static const uint8_t GC_BLOB[%d] = {\n' % len(blob))
    for i in range(0, len(blob), 32): f.write(','.join(str(b) for b in blob[i:i + 32]) + ',\n')
    f.write('};\n')
print('wrote', OUT, len(blob), 'bytes')
