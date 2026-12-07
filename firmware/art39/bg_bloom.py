import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'out')
from common import *
from scipy.ndimage import gaussian_filter
import math

S = 6
h, w = H * S, W * S
rng = np.random.default_rng(7)
stem = Image.new('L', (w, h), 0); sd = ImageDraw.Draw(stem)
flow = np.zeros((h, w))
tips = []

def branch(x, y, ang, length, depth, width):
    x2, y2 = x + math.cos(ang) * length, y + math.sin(ang) * length
    # a slight curve: two segments
    mx, my = (x + x2) / 2 + math.cos(ang + 1.57) * length * 0.06, (y + y2) / 2 + math.sin(ang + 1.57) * length * 0.06
    sd.line([(x * S, y * S), (mx * S, my * S), (x2 * S, y2 * S)], fill=255, width=max(1, int(width * S)))
    if depth == 0 or length < 3:
        tips.append((x2, y2)); return
    n = 2 if depth > 2 else rng.integers(2, 4)
    for k in range(n):
        a = ang + rng.uniform(-0.25, 0.25) + (k - (n - 1) / 2) * 0.75
        branch(x2, y2, a, length * rng.uniform(0.62, 0.82), depth - 1, max(0.35, width * 0.72))
    tips.append((x2, y2))

branch(42, 74, -math.pi / 2 - 0.04, 19, 5, 0.9)
small_s = np.asarray(stem.resize((W, H), Image.BOX), float) / 255
B8 = np.tile(bayer8(), (10, 18))[:H, :W]
idx = np.full((H, W), K)
grain = np.random.default_rng(2).random((H, W))
idx[grain < 0.004] = BL
idx[(small_s > 0.22)] = GR
idx[(small_s > 0.08) & (small_s <= 0.22) & (B8 < 0.5)] = GR
for y in range(8, 60):
    if y % 2 == 0: idx[y, 86] = GR
save(idx, OUT + '/bloom.png')
pr = np.random.default_rng(17)
P = [(round(tx_ * 4), round(ty_ * 4), int(pr.uniform(12, 21)), int(pr.random() * 255)) for (tx_, ty_) in tips if ty_ <= 50 and 0 <= tx_ < W]
open(OUT + '/bloom_tips.txt', 'w').write(repr(P))
