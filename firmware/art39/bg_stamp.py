import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'out')
from common import *
from scipy.ndimage import gaussian_filter, median_filter
import math

idx = np.full((H, W), K)
B = np.tile(BAY4, (18, 33))[:H, :W]
idx[(np.tile(bayer8(), (10, 18))[:H, :W] < 0.02)] = MG                                    # a deep purple ground (a few magenta stitches in black)
# the stamp: 56 x 56 at x 20, y 7; art inside 46 x 46
sx, sy, sw = 20, 7, 57
aw = 47; ax, ay = sx + 5, sy + 5
S = 6
yy, xx = (np.mgrid[0:aw * S, 0:aw * S] + 0.5) / S
rng = np.random.default_rng(8)
warp1 = gaussian_filter(rng.standard_normal(xx.shape), 6 * S) * 22
warp2 = gaussian_filter(rng.standard_normal(xx.shape), 6 * S) * 22
cx, cy = 15, 31
X, Y = xx + warp1, yy + warp2
r = np.hypot(X - cx, Y - cy); th = np.arctan2(Y - cy, X - cx)
whirl = np.sin(r * 0.85 - th * 1.0)                       # a whirlpool, its rings drawn out by the current
current = np.sin((yy * 0.35 + xx * 0.12) + gaussian_filter(rng.standard_normal(xx.shape), 3 * S) * 25)
mix = np.exp(-r / 20)
v = whirl * mix + current * (1 - mix) * 0.8 + (yy / aw) * -0.3
v += np.where(r < 3, 1.5, 0)
small = Image.fromarray(((v - v.min()) / (v.max() - v.min()) * 255).astype(np.uint8)).resize((aw, aw), Image.BOX)
q = np.asarray(small, float) / 255
lv = np.digitize(q, [0.28, 0.55, 0.74])                 # four flat tones, like hand-placed pixel art
lv = median_filter(lv, 2)
art = np.array([BL, CY, CY, WH])[lv]
art[lv == 2] = CY; art[(lv == 2) & ((np.add.outer(np.arange(aw), np.arange(aw)) % 2) == 0)] = WH   # light teal: cream and teal woven
idx[ay:ay + aw, ax:ax + aw] = art
# the paper border with square perforations
for y in range(sy, sy + sw):
    for x in range(sx, sx + sw):
        inner = ax <= x < ax + aw and ay <= y < ay + aw
        if inner: continue
        edge = x in (sx, sx + sw - 1) or y in (sy, sy + sw - 1)
        tooth = ((x - sx) // 3) % 2 == 0 if y in (sy, sy + sw - 1) else ((y - sy) // 3) % 2 == 0
        if edge and not tooth: continue
        idx[y, x] = WH
for y in range(ay - 1, ay + aw + 1):
    for x in (ax - 1, ax + aw):
        idx[y, x] = BL
for x in range(ax - 1, ax + aw + 1):
    for y in (ay - 1, ay + aw):
        idx[y, x] = BL
# the value: the hour, in fat pixel numerals with a dark plate
D = {'8': ["0111110", "1100011", "1100011", "0111110", "1100011", "1100011", "0111110"]}
# the postmark: the minutes and the date, in red ink, half on the stamp
pcx, pcy, pr = 96, 47, 15
for a in range(0, 720):
    t = a * math.pi / 360
    for rr in (pr, pr - 1):
        x, y = int(round(pcx + math.cos(t) * rr)), int(round(pcy + math.sin(t) * rr))
        if 0 <= x < W and 0 <= y < H and (a // 9) % 7 != 0: idx[y, x] = RD
for k in range(4):                                       # the wavy cancel lines
    for x in range(62, 82):
        y = int(round(pcy - 7 + k * 5 + math.sin(x * 0.55) * 1.4))
        idx[y, x] = RD
save(idx, OUT + '/stamp.png')
print('plate at', ax + aw - 11, ay + 3, 'postmark', pcx, pcy)
