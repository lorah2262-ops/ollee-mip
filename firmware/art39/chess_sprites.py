"""CHESS game (3.9) piece sprites for the watch's 2.5D renderer (faces39.c): each kind x colour x camera yaw (8) x pitch (3),
orthographic, lit by the world's light, self-shadowed. Stored at PPU pixels per square."""
import numpy as np, math, sys, os
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from chess_sdf import piece
PPU = 72                                   # sprite pixels per board square at "1x"
SS = 2
U0, U1, V0, V1 = -0.46, 0.46, -0.32, 1.46
L = np.array([-0.6, 0.65, -0.45]); L /= np.linalg.norm(L)
YAWS = 8; PITCH = [12, 28, 50]
def render(kind, col, yaw, pitch):
    th = math.radians(pitch)
    e = np.array([math.sin(yaw) * math.cos(th), math.sin(th), -math.cos(yaw) * math.cos(th)])   # towards the camera
    right = np.array([math.cos(yaw), 0, math.sin(yaw)]); up = np.cross(e, right); up /= np.linalg.norm(up)
    # make 'up' point up the screen
    if up[1] < 0: up = -up
    W_, H_ = int((U1 - U0) * PPU) * SS, int((V1 - V0) * PPU) * SS
    us = U0 + (np.arange(W_) + 0.5) / (PPU * SS); vs = V1 - (np.arange(H_) + 0.5) / (PPU * SS)
    uu, vv = np.meshgrid(us, vs)
    turn = (0.6 if kind == 'B' else 0.75) + (math.pi if (col == 3) == (kind == 'N') else 0)   # knights face the other side
    Lw = -0.5 * right + 0.75 * np.array([0, 1.0, 0]) + 0.45 * e     # a studio light from the camera's upper left
    Lw /= np.linalg.norm(Lw)
    base = uu[..., None] * right + vv[..., None] * up + e * 4.0
    dirn = -e
    def f(p): return piece(kind, p[..., 0], p[..., 1], p[..., 2], turn)
    t = np.zeros(uu.shape); hit = np.zeros(uu.shape, bool)
    for _ in range(120):
        p = base + dirn * t[..., None]; dd = f(p)
        hit |= dd < 0.002; t = np.where(hit, t, t + np.maximum(dd, 0.002))
        if (t > 8).all(): break
    hit &= t < 8
    P = base + dirn * t[..., None]; h = 0.002
    N = np.stack([f(P + [h, 0, 0]) - f(P - [h, 0, 0]), f(P + [0, h, 0]) - f(P - [0, h, 0]), f(P + [0, 0, h]) - f(P - [0, 0, h])], -1)
    N /= np.linalg.norm(N, axis=-1, keepdims=True) + 1e-9
    diff = np.clip((N * Lw).sum(-1), 0, 1)
    sh = np.ones(uu.shape); ts = np.full(uu.shape, 0.03)
    for _ in range(30):
        q = P + N * 0.004 + Lw * ts[..., None]; hh = f(q)
        sh = np.minimum(sh, np.clip(8 * hh / ts, 0, 1)); ts += np.clip(hh, 0.01, 0.15)
    R = dirn - 2 * (dirn * N).sum(-1, keepdims=True) * N
    spec = np.clip((R * Lw).sum(-1), 0, 1) ** 24 * sh
    key = diff * sh
    alb = 1.0 if col == 3 else 0.42
    lum = np.clip(alb * (0.22 + 0.78 * key) + (0.55 if col == 3 else 0.9) * spec, 0, 1)
    a = hit.reshape(H_ // SS, SS, W_ // SS, SS).mean((1, 3))
    l = (lum * hit).reshape(H_ // SS, SS, W_ // SS, SS).sum((1, 3)) / np.maximum(hit.reshape(H_ // SS, SS, W_ // SS, SS).sum((1, 3)), 1)
    return l, a
out = {}
import itertools
for kind, col in itertools.product('PNBRQK', (3, 4)):
    for yi in range(YAWS if kind in 'NB' else 1):     # round pieces look the same from every side now
        for pi, pd in enumerate(PITCH):
            l, a = render(kind, col, yi * 2 * math.pi / YAWS, pd)
            out['%s%d_%d_%d' % (kind, col, yi, pi)] = np.stack([l, a])
    print(kind, col, flush=True)
np.savez_compressed(os.path.join(HERE, 'out', 'sprites.npz'), **out)
