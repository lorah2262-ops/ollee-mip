import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'out')
from common import *
import math

HH, MM, SS = 10, 8, 33
SSx = 6                                                  # supersampling for shapes
yy, xx = np.mgrid[0:H, 0:W].astype(float)
X, Y = xx + 0.5, yy + 0.5
T = np.tile(BAY4, (H // 4 + 1, W // 4 + 1))[:H, :W]

def cover(drawfn):
    """Coverage (0..1) of shapes drawn by drawfn(draw, scale) at the watch's pixels."""
    im = Image.new('L', (W * SSx, H * SSx), 0); drawfn(ImageDraw.Draw(im), SSx)
    return np.asarray(im.resize((W, H), Image.BOX), float) / 255

def guilloche(cx, cy, r0):
    dx, dy = X - cx, Y - cy; r = np.hypot(dx, dy); th = np.arctan2(dy, dx)
    a = np.cos(r * 2.05 + th * 18); b = np.cos(r * 2.05 - th * 18)
    cell = np.maximum(a, b)                                        # barleycorn: overlapping turned waves
    lit = 0.5 + 0.5 * np.cos(th + 2.4)                             # the cut catches the light up-left
    ix, iy = xx.astype(int), yy.astype(int)
    hob = (((ix + iy) % 4 == 0) & ((ix - iy) % 4 == 0))            # clous de Paris: a hobnail lattice
    ring = (np.cos(r * 1.4) > 0.2)                                 # turned in rings, like the hand-guilloche
    v = ((hob | ((((ix + iy) % 4 == 2) & ((ix - iy) % 4 == 2)) & ring)) & (T < 0.04 + 0.66 * lit) & (r < r0)).astype(float) * 2
    return v, r, th

idx = np.full((H, W), K)
# the date dial, cut by the right edge
v2, r2, t2 = guilloche(160, 35, 55)
idx[(T < v2)] = WH
# matte channel between the dials
ch = (r2 >= 55)
cx, cy, R = 40, 35, 45
v1, r1, t1 = guilloche(cx, cy, R)
inner = r1 < R
idx[inner] = np.where(T[inner] < v1[inner], WH, K)
gap = (r1 >= R) & (r2 >= 55)
idx[gap] = np.where(T[gap] < 0.03, BL, K)
# the dials' polished edges: a rim of light where they turn away
for (c0, c1, rr) in ((cx, cy, R), (160, 35, 55)):
    dx, dy = X - c0, Y - c1; r = np.hypot(dx, dy); th = np.arctan2(dy, dx)
    rim = (r >= rr) & (r < rr + 1.3)
    lit = 0.5 + 0.5 * np.cos(th + 2.4)
    idx[rim] = np.where(T[rim] < lit[rim] * 0.95, WH, K)
# minute track
def ticks(d, s):
    for i in range(60):
        a = i * math.pi / 30 - math.pi / 2
        big = i % 5 == 0
        ri, ro, w = (37.6, 43.2, 1.6) if big else (40.6, 43.2, 0.7)
        d.line([((cx + math.cos(a) * ri) * s, (cy + math.sin(a) * ri) * s), ((cx + math.cos(a) * ro) * s, (cy + math.sin(a) * ro) * s)], fill=255, width=max(1, round(w * s)))
    for k in range(-12, 13):
        a = math.pi + k * 0.04
        big = k % 4 == 0
        ri = 48.5 if big else 51.2
        d.line([((160 + math.cos(a) * ri) * s, (35 + math.sin(a) * ri) * s), ((160 + math.cos(a) * 53.8) * s, (35 + math.sin(a) * 53.8) * s)], fill=255, width=max(1, round((1.6 if big else 0.7) * s)))
c = cover(ticks); idx[c > 0.45] = WH
# numerals: engraved italics with a black plate around them
def numeral(s, x, y, f):
    im = Image.new('1', (W, H), 0); dd = ImageDraw.Draw(im); dd.fontmode = '1'
    dd.text((x, y), s, font=f, fill=1, anchor='mm')
    m = np.asarray(im, bool)
    halo = np.asarray(Image.fromarray(m.astype(np.uint8) * 255).filter(ImageFilter.MaxFilter(3)), bool)
    idx[halo] = K; idx[m] = WH
f = font(GELASIO_I, 12)
for i, n in enumerate(['12', '1', '2', '3', '4', '5', '6', '7', '8', '9', '10', '11']):
    a = i * math.pi / 6 - math.pi / 2
    numeral(n, cx + math.cos(a) * 30.8, cy + math.sin(a) * 30.8, f)
for x in range(103, 110): idx[35, x] = RD                    # today's index on the date dial
save(idx, OUT + '/atelier.png')
