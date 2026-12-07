import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'out')
HOUR = int(sys.argv[1])
RANKS = ['A', '2', '3', '4', '5', '6', '7', '8', '9', '10', 'J', 'K']   # 12 is the king, like Card Time
from common import *
from scipy.ndimage import gaussian_filter
import math

S = 8
h, w = H * S, W * S
rng = np.random.default_rng(4)
yy, xx = np.mgrid[0:h, 0:w]
# a woven tan cloth: warp and weft, a little uneven
weave = (np.sin(xx * math.pi / S * 1.0) * np.sin(yy * math.pi / S * 1.0))
cloth = np.zeros((h, w, 3))
base = np.array([196, 150, 104])
tone = 0.88 + 0.08 * weave + gaussian_filter(rng.standard_normal((h, w)), 6 * S) * 0.6
cloth[:] = base * tone[..., None]
img = Image.fromarray(np.clip(cloth, 0, 255).astype(np.uint8)).convert('RGBA')
obj = Image.new('RGBA', (w, h), (0, 0, 0, 0))
clothimg = np.asarray(img.convert('L'), float)

SUIT = '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
SERIF = '/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf'
def card(rank, suit_ch, red, cx, cy, ang, cw=40, chh=58):
    c = Image.new('RGBA', (cw * S, chh * S), (0, 0, 0, 0)); d = ImageDraw.Draw(c)
    d.rounded_rectangle([0, 0, cw * S - 1, chh * S - 1], radius=4 * S, fill=(236, 234, 226, 255), outline=(150, 150, 140, 255), width=S // 2)
    ink = (200, 40, 40, 255) if red else (24, 24, 24, 255)
    fr = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', 8 * S); fs_ = ImageFont.truetype(SUIT, 6 * S); fp = ImageFont.truetype(SUIT, 12 * S)
    d.text((3 * S, 1 * S), rank, font=fr, fill=ink)
    d.text((3 * S, 10 * S), suit_ch, font=fs_, fill=ink)
    L, R_, M_ = 0.36, 0.72, 0.54
    PIPS = {'A': [], '2': [(M_, .2), (M_, .8)], '3': [(M_, .2), (M_, .5), (M_, .8)], '4': [(L, .2), (R_, .2), (L, .8), (R_, .8)],
            '5': [(L, .2), (R_, .2), (M_, .5), (L, .8), (R_, .8)], '6': [(L, .2), (R_, .2), (L, .5), (R_, .5), (L, .8), (R_, .8)],
            '7': [(L, .2), (R_, .2), (M_, .35), (L, .5), (R_, .5), (L, .8), (R_, .8)],
            '8': [(L, 0.2), (R_, 0.2), (M_, 0.35), (L, 0.5), (R_, 0.5), (M_, 0.65), (L, 0.8), (R_, 0.8)],
            '9': [(L, .18), (R_, .18), (L, .39), (R_, .39), (M_, .5), (L, .61), (R_, .61), (L, .82), (R_, .82)],
            '10': [(L, 0.18), (R_, 0.18), (M_, 0.3), (L, 0.42), (R_, 0.42), (L, 0.58), (R_, 0.58), (M_, 0.7), (L, 0.82), (R_, 0.82)]}
    if rank == 'A':
        d.text((M_ * cw * S, 0.5 * chh * S), suit_ch, font=ImageFont.truetype(SUIT, 26 * S), fill=ink, anchor='mm')
    elif rank in ('J', 'K'):
        d.rectangle([0.26 * cw * S, 0.2 * chh * S, 0.86 * cw * S, 0.8 * chh * S], outline=ink, width=S)
        if rank == 'J':                        # a J drawn as strokes: its hook must survive at watch size
            X = lambda f: f * cw * S; Y = lambda f: f * chh * S
            d.line([(X(0.66), Y(0.27)), (X(0.66), Y(0.52))], fill=ink, width=int(3.2 * S))
            d.line([(X(0.52), Y(0.27)), (X(0.78), Y(0.27))], fill=ink, width=int(2 * S))
            d.arc([X(0.34), Y(0.40), X(0.70), Y(0.62)], 0, 180, fill=ink, width=int(3.2 * S))
        else: d.text((0.56 * cw * S, 0.46 * chh * S), rank, font=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSerif-Bold.ttf', 19 * S), fill=ink, anchor='mm')
        d.text((0.56 * cw * S, 0.68 * chh * S), suit_ch, font=fp, fill=ink, anchor='mm')
    for px_, py_ in PIPS.get(rank, []):
        d.text((px_ * cw * S, py_ * chh * S), suit_ch, font=fp, fill=ink, anchor='mm')
    c2 = c.rotate(180)
    rot = c.rotate(ang, resample=Image.BICUBIC, expand=True)
    # a soft shadow first
    sh = Image.new('RGBA', rot.size, (0, 0, 0, 0)); a = rot.split()[3].filter(ImageFilter.GaussianBlur(2.5 * S))
    sh.putalpha(a.point(lambda v: v * 0.55))
    img.alpha_composite(Image.merge('RGBA', (Image.new('L', rot.size, 60), Image.new('L', rot.size, 35), Image.new('L', rot.size, 20), sh.split()[3])), (int((cx + 2.5) * S - rot.size[0] / 2), int((cy + 3) * S - rot.size[1] / 2)))
    img.alpha_composite(rot, (int(cx * S - rot.size[0] / 2), int(cy * S - rot.size[1] / 2)))
    obj.alpha_composite(rot, (int(cx * S - rot.size[0] / 2), int(cy * S - rot.size[1] / 2)))

def die(cx, cy, s, colr, pip, n, ang):
    c = Image.new('RGBA', (int(s * 1.5 * S), int(s * 1.5 * S)), (0, 0, 0, 0)); d = ImageDraw.Draw(c)
    o = s * 0.25 * S; e = s * S
    top = tuple(min(255, int(v * 1.35)) for v in colr)
    side = tuple(int(v * 0.6) for v in colr)
    d.polygon([(o, o), (o + e, o), (o + e + 0.22 * e, o - 0.18 * e), (o + 0.22 * e, o - 0.18 * e)], fill=top + (255,))
    d.polygon([(o + e, o), (o + e + 0.22 * e, o - 0.18 * e), (o + e + 0.22 * e, o + e - 0.18 * e), (o + e, o + e)], fill=side + (255,))
    d.rounded_rectangle([o, o, o + e, o + e], radius=e * 0.16, fill=colr + (255,))
    P = {4: [(0.27, 0.27), (0.73, 0.27), (0.27, 0.73), (0.73, 0.73)], 6: [(0.27, 0.22), (0.73, 0.22), (0.27, 0.5), (0.73, 0.5), (0.27, 0.78), (0.73, 0.78)], 3: [(0.25, 0.25), (0.5, 0.5), (0.75, 0.75)]}[n]
    for px_, py_ in P:
        r = e * 0.085
        d.ellipse([o + px_ * e - r, o + py_ * e - r, o + px_ * e + r, o + py_ * e + r], fill=pip + (255,))
    rot = c.rotate(ang, resample=Image.BICUBIC, expand=True)
    sh = Image.new('RGBA', rot.size, (40, 25, 15, 0)); sh.putalpha(rot.split()[3].filter(ImageFilter.GaussianBlur(2 * S)).point(lambda v: v * 0.6))
    img.alpha_composite(sh, (int((cx + 2) * S - rot.size[0] / 2), int((cy + 3) * S - rot.size[1] / 2)))
    img.alpha_composite(rot, (int(cx * S - rot.size[0] / 2), int(cy * S - rot.size[1] / 2)))
    obj.alpha_composite(rot, (int(cx * S - rot.size[0] / 2), int(cy * S - rot.size[1] / 2)))

card(RANKS[(HOUR - 2) % 12], '♣', False, 70, 40, -9)
card(RANKS[HOUR - 1], '♣', False, 50, 36, 6)                       # the hour card: 8 of clubs at 8
die(20, 56, 16, (200, 36, 36), (240, 240, 235), 4, 14)
die(98, 60, 13, (232, 230, 220), (24, 24, 24), 3, -10)
arr = np.asarray(img.convert('RGB'), float)
small = down(arr)
oa = np.asarray(obj.split()[3].resize((W, H), Image.BOX), float) / 255
lum = small.mean(2) / 255
red = (small[..., 0] - small[..., 1:].mean(2)) / 255
B8 = np.tile(bayer8(), (10, 18))[:H, :W]
# the cloth: tan in stitches (yellow, its shadow red, a few cream highlights), the grid of the weave
cl = ramp(np.clip((lum - 0.30) / 0.55, 0, 1), [K, RD, YL, WH], bayer8())
grid = (np.add.outer(np.arange(H) % 2, np.arange(W) % 2) == 2)
cl[grid & (cl == YL) & (B8 < 0.5)] = RD
idx = cl
o = oa > 0.5
ink = (lum < 0.42)
idx[o & ~ink] = WH                                       # the cards' white
idx[o & ink] = K                                         # their ink
idx[o & (red > 0.25)] = RD                               # red: the die
idx[o & (red > 0.25) & (lum > 0.62)] = WH                # its pips
dk = o & ink & (lum < 0.15)
edge = o & (lum > 0.42) & (lum < 0.7) & (red < 0.1)
idx[edge] = np.where(B8[edge] < 0.5, WH, K)             # card edges and the dice's shaded sides
save(idx, OUT + '/lucky%02d.png' % HOUR)
