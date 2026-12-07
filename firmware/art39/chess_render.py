"""CHESS (3.9): one 3D position per hour, ray-marched (signed distances: lathed pieces, an extruded knight),
lit from the front left with soft shadows. python3 chess_render.py <scene 0..11> -> out/chess/sNN_*.npy; then bg_chess.py."""
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
CH = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'out', 'chess')
from common import *
import math
SS = 4
RW, RH = W * SS, H * SS

def poly_sdf(px, py, pts):
    """2D signed distance to a closed polygon (iq), vectorized."""
    pts = np.asarray(pts, float)
    d = (px - pts[0, 0]) ** 2 + (py - pts[0, 1]) ** 2
    s = np.ones_like(px)
    n = len(pts)
    for i in range(n):
        j = i - 1
        ex, ey = pts[j, 0] - pts[i, 0], pts[j, 1] - pts[i, 1]
        wx, wy = px - pts[i, 0], py - pts[i, 1]
        t = np.clip((wx * ex + wy * ey) / (ex * ex + ey * ey), 0, 1)
        bx, by = wx - ex * t, wy - ey * t
        d = np.minimum(d, bx * bx + by * by)
        c1 = py >= pts[i, 1]; c2 = py < pts[j, 1]; c3 = ex * wy > ey * wx
        flip = (c1 & c2 & c3) | (~c1 & ~c2 & ~c3)
        s = np.where(flip, -s, s)
    return s * np.sqrt(d)

def circ(cx, cy, r, a0, a1, n=8):
    return [(cx + r * math.cos(a), cy + r * math.sin(a)) for a in np.linspace(a0, a1, n)]

BASE = [(0, 0), (0.36, 0), (0.36, 0.07), (0.31, 0.11), (0.30, 0.15), (0.24, 0.19)]
PAWN = BASE + [(0.13, 0.44), (0.19, 0.47), (0.19, 0.51), (0.11, 0.54)] + circ(0, 0.67, 0.155, -1.2, math.pi / 2, 7)
KING = BASE + [(0.14, 0.80), (0.23, 0.84), (0.23, 0.88), (0.14, 0.91), (0.20, 1.06), (0.19, 1.10), (0, 1.11)]
ROOK = BASE + [(0.20, 0.25), (0.18, 0.66), (0.27, 0.70), (0.27, 0.88), (0, 0.88)]
QUEEN = BASE + [(0.14, 0.80), (0.22, 0.84), (0.22, 0.88), (0.14, 0.91), (0.23, 1.06), (0.21, 1.09), (0, 1.03)]
BISHOP = BASE + [(0.12, 0.62), (0.19, 0.66), (0.19, 0.70), (0.11, 0.73)] + circ(0, 0.86, 0.14, -1.25, 1.3, 8) + [(0, 1.02)]
KBASE = BASE + [(0.22, 0.22), (0, 0.22)]
KN = [(0.20, 0.20), (0.24, 0.50), (0.19, 0.72), (0.10, 0.88), (0.06, 1.02), (0.00, 0.95), (-0.04, 1.00), (-0.08, 0.90),
      (-0.26, 0.80), (-0.34, 0.68), (-0.32, 0.62), (-0.22, 0.60), (-0.08, 0.64), (-0.06, 0.55), (-0.20, 0.38), (-0.22, 0.20)]

def box(x, y, z, hx, hy, hz):
    qx, qy, qz = np.abs(x) - hx, np.abs(y) - hy, np.abs(z) - hz
    return np.sqrt(np.maximum(qx, 0) ** 2 + np.maximum(qy, 0) ** 2 + np.maximum(qz, 0) ** 2) + np.minimum(np.maximum(qx, np.maximum(qy, qz)), 0)

def lathe(x, y, z, prof):
    r = np.sqrt(x * x + z * z)
    return poly_sdf(r, y, prof)

# pieces: (kind, square x, square z, colour 3=white 4=black, turn)
import sys, json
SCN = json.load(open(os.path.join(CH, 'scenes.json')))[int(sys.argv[1])]
PIECES = [tuple(p) for p in SCN['p']]          # kind, x, z, colour 3/4, turn, tilt (0 standing)

def piece(kind, x, y, z, turn):
    if kind == 'P': return lathe(x, y, z, PAWN)
    if kind == 'Q':
        d = lathe(x, y, z, QUEEN)
        r = np.sqrt(x * x + z * z)
        a = np.arctan2(z, x)
        a = (a + np.pi / 8) % (np.pi / 4) - np.pi / 8
        bx, bz = r * np.cos(a) - 0.21, r * np.sin(a)
        d = np.maximum(d, -(np.sqrt(bx * bx + (y - 1.07) ** 2 + bz * bz) - 0.075))
        return np.minimum(d, np.sqrt(x * x + (y - 1.12) ** 2 + z * z) - 0.06)
    if kind == 'B':
        d = lathe(x, y, z, BISHOP)
        c, s_ = math.cos(turn), math.sin(turn)
        u = c * x - s_ * z
        cut = np.abs((u + (y - 0.86) * 0.8) / 1.28) - 0.022
        d = np.maximum(d, -np.maximum(cut, np.maximum(0.80 - y, y - 1.02)))
        return np.minimum(d, np.sqrt(x * x + (y - 1.05) ** 2 + z * z) - 0.05)
    if kind == 'K':
        d = lathe(x, y, z, KING)
        d = np.minimum(d, box(x, y - 1.24, z, 0.035, 0.13, 0.035) - 0.01)
        d = np.minimum(d, box(x, y - 1.27, z, 0.10, 0.035, 0.035) - 0.01)
        return d
    if kind == 'R':
        d = lathe(x, y, z, ROOK)
        slot = np.minimum(box(x, y - 0.88, z, 0.045, 0.10, 0.5), box(x, y - 0.88, z, 0.5, 0.10, 0.045))
        return np.maximum(d, -slot)
    if kind == 'N':
        c, s = math.cos(turn), math.sin(turn)
        u, v = c * x - s * z, s * x + c * z
        p2 = poly_sdf(u, y, KN)
        ext = np.maximum(p2, np.abs(v) - 0.13)
        ext = np.minimum(ext, 0) + np.sqrt(np.maximum(p2, 0) ** 2 + np.maximum(np.abs(v) - 0.13, 0) ** 2) - 0.02
        return np.minimum(lathe(x, y, z, KBASE), ext)

def scene(px, py, pz):
    board = box(px, py + 0.15, pz, 4, 0.15, 4)
    d = board; m = np.zeros(px.shape, int)          # 0 board
    global PID
    PID = np.full(px.shape, -1)
    for k, (kind, sx, sz, col, turn, tilt) in enumerate(PIECES):
        lx, ly, lz = px - sx, py, pz - sz
        if tilt:                                   # lying on its side, its foot towards -u
            c0, s0 = math.cos(turn), math.sin(turn)
            u, w = c0 * lx + s0 * lz, -s0 * lx + c0 * lz
            dp = piece(kind, ly - 0.33, u + 0.55, w, 0)
        else:
            dp = piece(kind, lx, ly, lz, turn)
        nm = dp < d
        d = np.where(nm, dp, d); m = np.where(nm, col, m); PID = np.where(nm, k, PID)
    return d, m

def sdf(p):
    return scene(p[..., 0], p[..., 1], p[..., 2])[0]

# camera
eye = np.array([-1.85, 1.25, -2.3]); tgt = np.array([0.25, 0.5, 1.1])
fw = tgt - eye; fw /= np.linalg.norm(fw)
rt = np.cross([0, 1, 0], fw); rt /= np.linalg.norm(rt); up = np.cross(fw, rt)
yy, xx = np.mgrid[0:RH, 0:RW]
u = (xx + 0.5 - RW * 0.5) / RH; v = -(yy + 0.5 - RH * 0.5) / RH
f = 1.25
dirs = fw * f + u[..., None] * rt + v[..., None] * up
dirs /= np.linalg.norm(dirs, axis=-1, keepdims=True)
t = np.full((RH, RW), 0.5); hit = np.zeros((RH, RW), bool)
for i in range(140):
    p = eye + dirs * t[..., None]
    d = sdf(p)
    hit |= d < 0.002
    t = np.where(hit, t, t + d * 0.9)
    if (t > 30).all(): break
hit &= t < 25
P = eye + dirs * t[..., None]
dd, mat = scene(P[..., 0], P[..., 1], P[..., 2]); pid = np.where(hit, PID, -1)
e = 0.002
N = np.stack([sdf(P + [e, 0, 0]) - sdf(P - [e, 0, 0]), sdf(P + [0, e, 0]) - sdf(P - [0, e, 0]), sdf(P + [0, 0, e]) - sdf(P - [0, 0, e])], -1)
N /= np.linalg.norm(N, axis=-1, keepdims=True) + 1e-9
L = np.array([-0.6, 0.65, -0.45]); L /= np.linalg.norm(L)
diff = np.clip((N * L).sum(-1), 0, 1)
# soft shadow
sh = np.ones((RH, RW)); ts = np.full((RH, RW), 0.02)
for i in range(60):
    q = P + N * 0.004 + L * ts[..., None]
    h = sdf(q)
    sh = np.minimum(sh, np.clip(10 * h / ts, 0, 1))
    ts = ts + np.clip(h, 0.01, 0.2)
sh = np.clip(sh, 0, 1)
R = dirs - 2 * (dirs * N).sum(-1, keepdims=True) * N
spec = np.clip((R * L).sum(-1), 0, 1) ** 24
rim = np.clip(1 + (dirs * N).sum(-1), 0, 1) ** 3
# ambient occlusion-ish
ao = np.ones((RH, RW))
for k in range(1, 5):
    hk = 0.06 * k
    ao -= (hk - sdf(P + N * hk)) * (0.6 / k)
ao = np.clip(ao, 0, 1)
top = (N[..., 1] > 0.9) & (np.abs(P[..., 1]) < 0.01) & (mat == 0)
sq = ((np.floor(P[..., 0]) + np.floor(P[..., 2])) % 2 == 0)
light = diff * sh
lum = np.zeros((RH, RW)); cls = np.full((RH, RW), -1)    # -1 bg, 0 light sq, 1 dark sq, 2 board side, 3 white, 4 black
cls[hit & (mat == 0) & top & ~sq] = 0
cls[hit & (mat == 0) & top & sq] = 1
cls[hit & (mat == 0) & ~top] = 2
cls[hit & (mat == 3)] = 3
cls[hit & (mat == 4)] = 4
fog = np.clip(1 - (t - 3.5) / 6, 0.15, 1)                  # the table fades into the dark like Card Time
lum = np.where(cls == 3, (0.18 + 0.85 * light + 0.6 * spec) * ao, lum)
lum = np.where(cls == 4, (0.02 + 0.30 * light + 0.9 * spec * sh + 0.35 * rim) * ao, lum)
lum = np.where(cls <= 1, (0.20 + 0.75 * light) * ao * fog, lum)
lum = np.where(cls == 2, (0.10 + 0.35 * light) * fog, lum)
lum = np.where(cls == -1, 0, lum)
L2 = np.array([0.55, 0.35, 0.75]); L2 /= np.linalg.norm(L2)
rim2 = np.clip((N * L2).sum(-1), 0, 1) * np.clip(1 + (dirs * N).sum(-1), 0, 1) ** 1.5
np.savez(os.path.join(CH, 's%02d_parts.npz' % int(sys.argv[1])), diff=diff, sh=sh, spec=spec, rim=rim2, ao=ao, fog=fog, ny=N[..., 1])
O = os.path.join(CH, 's%02d' % int(sys.argv[1])); np.save(O + '_cls.npy', cls); np.save(O + '_pid.npy', pid); np.save(O + '_pdist.npy', np.array([np.hypot(p[1] - eye[0], p[2] - eye[2]) for p in PIECES]))
print('rendered', hit.mean())
