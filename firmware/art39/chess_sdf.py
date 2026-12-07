import numpy as np, math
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

