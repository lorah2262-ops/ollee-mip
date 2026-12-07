import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'out')
from common import *
from scipy.ndimage import gaussian_filter
SS = 4
k = int(sys.argv[1])
pre = os.path.join(OUT, 'chess', 's%02d' % k)
out = os.path.join(OUT, 'chess%02d' % (k + 1))
c = np.load(pre + '_cls.npy')
cls = c[SS // 2::SS, SS // 2::SS]
pid = np.load(pre + '_pid.npy')[SS // 2::SS, SS // 2::SS]
cb = c.reshape(H, SS, W, SS); same = cb == cls[:, None, :, None]
PP = np.load(pre + '_parts.npz')
def avg(a): return (a.reshape(H, SS, W, SS) * same).sum((1, 3)) / np.maximum(same.sum((1, 3)), 1)
key = avg(PP['diff'] * PP['sh']); spec = avg(PP['spec'] * PP['sh']); ao = avg(PP['ao']); fog = avg(PP['fog'])
B = np.tile(bayer8(), (10, 18))[:H, :W]
yy, xx = np.mgrid[0:H, 0:W]
chk = (yy + xx) % 2 == 0
idx = np.full((H, W), K)
# the board: light squares grey (a dither of white), lit and near = denser; dark squares the black table
bm = (cls >= 0) & (cls <= 2)
lb = np.where(bm, (0.25 + 0.75 * key) * ao * fog ** 2, 0)   # the far board sinks into the dark
lb = gaussian_filter(lb, 0.8) / np.maximum(gaussian_filter(bm.astype(float), 0.8), 1e-3)
m = cls == 0
v = lb * 1.15
idx[m & (v > 0.62)] = WH; idx[m & (v > 0.36) & (v <= 0.62) & chk] = WH; idx[m & (v > 0.18) & (v <= 0.36) & (B < 0.25)] = WH; idx[m & (v > 0.08) & (v <= 0.18) & (B < 1/16)] = WH
m = cls == 1
v = lb * 1.15
idx[m & (v > 0.62)] = GR; idx[m & (v > 0.36) & (v <= 0.62) & chk] = GR; idx[m & (v > 0.18) & (v <= 0.36) & (B < 0.25)] = GR; idx[m & (v > 0.08) & (v <= 0.18) & (B < 1/16)] = GR
m = cls == 2
idx[m & (v > 0.3) & (B < 0.25)] = GR
# white pieces
m = cls == 3
idx[m & (key > 0.62)] = WH
idx[m & (key > 0.34) & (key <= 0.62) & chk] = WH
idx[m & (key > 0.12) & (key <= 0.34) & (B < 0.25)] = WH
idx[m & (spec > 0.5)] = WH
# black pieces: black, grey where the light falls, white where it shines
m = cls == 4
idx[m & (key > 0.55) & (B < 0.125)] = WH
idx[m & (key > 0.80) & (B < 0.25)] = WH
idx[m & (spec > 0.25)] = WH
# outlines: the board side of every piece black; a black piece against black gets a grey edge
near = np.zeros((H, W), bool); edge = np.zeros((H, W), bool)
for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
    o = np.roll(pid, (dy, dx), (0, 1))
    near |= o >= 0
    edge |= (o != pid)
idx[(pid < 0) & near & (cls >= 0)] = K
DIST = np.load(pre + '_pdist.npy')
for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
    o = np.roll(pid, (dy, dx), (0, 1))
    far = np.where(pid >= 0, DIST[np.clip(pid, 0, None)], 0) > np.where(o >= 0, DIST[np.clip(o, 0, None)], 0)
    idx[(pid >= 0) & (o >= 0) & (o != pid) & far] = K
bgn = np.zeros((H, W), bool)
for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)): bgn |= np.roll(cls, (dy, dx), (0, 1)) == -1
idx[(cls == 4) & bgn & chk] = WH
save(idx, out + '.png')
