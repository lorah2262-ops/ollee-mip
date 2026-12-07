import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'out')
from common import *
from scipy.ndimage import gaussian_filter, sobel

S = 4
h, w = H * S, W * S
rng = np.random.default_rng(11)

def fbm(seed, octaves=6):
    r = np.random.default_rng(seed); v = np.zeros((h, w)); amp = 1.0; tot = 0
    for o in range(octaves):
        sig = 40 / (2 ** o) * S / 4 * 1.0 + 0.6
        n = gaussian_filter(r.standard_normal((h, w)), sig)
        n /= n.std() + 1e-9
        v += n * amp; tot += amp; amp *= 0.55
    return v / tot

yy, xx = np.mgrid[0:h, 0:w] / S
# cumulus banks: big soft masses at the edges, a clear sky in the middle
mass = np.zeros((h, w))
for cx, cy, r in ((4, 4, 34), (40, -10, 26), (-10, 44, 30), (128, 22, 28), (140, 60, 30), (70, 88, 30), (20, 84, 28), (108, 88, 28), (96, -14, 22)):
    mass += np.exp(-(((xx - cx) / r) ** 2 + ((yy - cy) / (r * 0.8)) ** 2))
d = mass + fbm(5) * 0.45
cloud = np.clip((d - 0.5) / 0.3, 0, 1)                     # soft billows
# light from the upper left, and the moon's glow on the tops
height = gaussian_filter(cloud, 3 * S / 4)
gx, gy = sobel(height, 1), sobel(height, 0)
shade = np.clip(0.6 - (gx * 0.7 + gy * 0.9) * 6, 0, 1)
detail = fbm(9, 5) * 0.12
lum_cloud = np.clip(0.45 + 0.6 * shade + detail, 0, 1)
# the night sky: deep navy, lighter near the clouds
sky = 0.03 + 0.10 * np.clip(mass * 0.8, 0, 1) + fbm(21, 4) * 0.025
lum = sky * (1 - cloud) + lum_cloud * cloud
small = np.asarray(Image.fromarray((lum * 255).astype(np.uint8)).resize((W, H), Image.BOX), float) / 255
cl = np.asarray(Image.fromarray((cloud * 255).astype(np.uint8)).resize((W, H), Image.BOX), float) / 255
sky_i = ramp(np.clip(small * 2.2, 0, 1) ** 1.6, [K, BL], bayer8())
cld_i = ramp(np.clip((small - 0.12) / 0.88, 0, 1) ** 0.9, [K, CY, WH], bayer8())
B8 = np.tile(bayer8(), (10, 18))[:H, :W]
idx = np.where(cl > B8 * 0.6 + 0.12, cld_i, sky_i)
idx[(small > 0.93) & (B8 < 0.12)] = YL                       # a warm glint on the brightest tops
# stars in the clear sky
r2 = np.random.default_rng(4)
for _ in range(14):
    x, y = r2.integers(0, W), r2.integers(0, H)
    if cl[y, x] < 0.02 and small[y, x] < 0.2: idx[y, x] = WH
save(idx, OUT + '/sky.png')
