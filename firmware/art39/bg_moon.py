import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'out')
from common import *
from scipy.ndimage import gaussian_filter
import math

S = 4
h, w = H * S, W * S
yy, xx = (np.mgrid[0:h, 0:w] + 0.5) / S
cx, cy, R = 96, 38, 30
dx, dy = (xx - cx) / R, (yy - cy) / R
rr = dx * dx + dy * dy
inside = rr < 1
z = np.sqrt(np.clip(1 - rr, 0, 1))
rng = np.random.default_rng(5)
# the surface: maria (dark seas) and craters
maria = gaussian_filter(rng.standard_normal((h, w)), 9 * S / 4)
maria = (maria - maria.mean()) / maria.std()
alb = 0.82 - 0.34 * np.clip(maria + 0.3, 0, 2) + gaussian_filter(rng.standard_normal((h, w)), 1.2) * 0.05
for _ in range(38):
    px_, py_ = rng.uniform(-0.9, 0.9, 2); cr = rng.uniform(0.03, 0.13)
    if px_ * px_ + py_ * py_ > 0.85: continue
    d = np.sqrt((dx - px_) ** 2 + (dy - py_) ** 2) / cr
    alb -= 0.24 * np.exp(-((d - 0.75) / 0.25) ** 2) * (d < 1.2)          # the crater's floor in shadow
    alb += 0.12 * np.exp(-((d - 1.0) / 0.14) ** 2)                        # its rim catches the light

def phase_img(age):
    ph = math.cos(age * 2 * math.pi)
    lit = np.clip(dx * math.sin(age * 2 * math.pi) - z * math.cos(age * 2 * math.pi), 0, 1)   # waxing: lit on the right (north of the equator)
    lum = np.where(inside, alb * np.clip(lit * 1.6, 0, 1) ** 0.7 + 0.07 * alb, 0)
    lum = np.where(inside & (rr > 0.96), np.maximum(lum, 0.10), lum)
    small = np.asarray(Image.fromarray((np.clip(lum, 0, 1) * 255).astype(np.uint8)).resize((W, H), Image.BOX), float) / 255
    return fs(np.stack([small * 255] * 3, 2), [K, WH], 0.85)
STARS = []
# a bare branch across the moon, in silhouette
br = Image.new('L', (w, h), 0); bd = ImageDraw.Draw(br)
r2 = np.random.default_rng(3)
def twig(x, y, a, L, wd, dep):
    x2, y2 = x + math.cos(a) * L, y + math.sin(a) * L
    bd.line([(x * S, y * S), (x2 * S, y2 * S)], fill=255, width=max(1, int(wd * S)))
    if dep:
        for k in range(2):
            twig(x2, y2, a + r2.uniform(-0.7, 0.7), L * r2.uniform(0.55, 0.75), wd * 0.65, dep - 1)
twig(134, 64, math.pi + 0.55, 22, 1.8, 5)
bm = np.asarray(br.resize((W, H), Image.BOX), float) / 255
BR = bm > 0.35
# stars
for _ in range(16):
    x, y = r2.integers(0, 70), r2.integers(0, H)
    STARS.append((x, y))

cover = np.asarray(Image.fromarray(inside.astype(np.uint8) * 255).resize((W, H), Image.BOX), float) / 255 > 0.5
bg = np.full((H, W), K)
for (x, y) in STARS:
    if not cover[y, x]: bg[y, x] = WH
save(bg, OUT + '/moon.png')
x0, y0 = cx - R - 1, cy - R - 1; n = 2 * R + 3
print('moon box', x0, y0, n)
for k in range(30):
    im = phase_img((k + 0.5) / 30 if False else k / 30)
    im = np.where(BR, K, im)
    box = np.where(cover, im, 8)[y0:y0 + n, x0:x0 + n]
    np.asarray(box, np.uint8).tofile(OUT + '/moon%02d.raw' % k)
    if k in (3, 8, 15, 22, 27):
        full = bg.copy(); m = cover & True; full[m] = np.where(BR, K, im)[m]; save(full, OUT + '/moon_ph%02d.png' % k)
