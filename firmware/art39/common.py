"""Paint high, reduce to the MIP: 131 x 71, 8 colours."""
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter

W, H = 131, 71
K, BL, GR, CY, RD, MG, YL, WH = range(8)
PAL = np.array([(21, 21, 21), (43, 68, 200), (59, 154, 62), (58, 163, 181), (207, 52, 52), (187, 61, 174), (214, 190, 53), (220, 218, 205)], float)
BAY4 = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]], float) / 16 + 1 / 32
BAY8 = None

def bayer8():
    b = np.zeros((8, 8))
    for y in range(8):
        for x in range(8):
            v, xc, yc = 0, x ^ y, y
            for bit in range(3):
                v = (v << 2) | (((xc >> bit) & 1) << 1) | ((yc >> bit) & 1)
            b[y, x] = v
    # standard recursive construction
    m = np.array([[0, 2], [3, 1]])
    for _ in range(2):
        n = m.shape[0]
        m = np.block([[4 * m, 4 * m + 2], [4 * m + 3, 4 * m + 1]])
    return (m + 0.5) / 64

def down(img, w=W, h=H):
    """Area-average a big RGB float array down to the watch."""
    im = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8))
    return np.asarray(im.resize((w, h), Image.BOX), float)

def fs(img, cols, strength=1.0, serp=True):
    """Floyd-Steinberg into the given palette indices."""
    a = img.copy()
    out = np.zeros(a.shape[:2], int)
    P = PAL[cols]
    h, w = out.shape
    for y in range(h):
        xs = range(w) if not serp or y % 2 == 0 else range(w - 1, -1, -1)
        d = 1 if not serp or y % 2 == 0 else -1
        for x in xs:
            p = a[y, x]
            i = int(np.argmin(((P - p) ** 2).sum(1)))
            out[y, x] = cols[i]
            e = (p - P[i]) * strength
            if 0 <= x + d < w: a[y, x + d] += e * 7 / 16
            if y + 1 < h:
                if 0 <= x - d < w: a[y + 1, x - d] += e * 3 / 16
                a[y + 1, x] += e * 5 / 16
                if 0 <= x + d < w: a[y + 1, x + d] += e * 1 / 16
    return out

def atkinson(img, cols):
    a = img.copy(); out = np.zeros(a.shape[:2], int); P = PAL[cols]; h, w = out.shape
    for y in range(h):
        for x in range(w):
            p = a[y, x]; i = int(np.argmin(((P - p) ** 2).sum(1))); out[y, x] = cols[i]; e = (p - P[i]) / 8
            for dx, dy in ((1, 0), (2, 0), (-1, 1), (0, 1), (1, 1), (0, 2)):
                if 0 <= x + dx < w and y + dy < h: a[y + dy, x + dx] += e
    return out

def ramp(lum, cols, mat=None):
    """Ordered dither along a ramp of colours (dark to light), lum 0..1 per pixel."""
    mat = BAY4 if mat is None else mat
    h, w = lum.shape
    t = np.tile(mat, (h // mat.shape[0] + 1, w // mat.shape[1] + 1))[:h, :w]
    n = len(cols) - 1
    v = np.clip(lum, 0, 1) * n
    lo = np.floor(v).clip(0, n - 1); f = v - lo
    idx = (lo + (f > t)).astype(int)
    return np.array(cols)[idx]

def save(idx, path, scale=4):
    rgb = PAL[idx].astype(np.uint8)
    Image.fromarray(rgb).resize((W * scale, H * scale), Image.NEAREST).save(path)
    np.asarray(idx, np.uint8).tofile(path.replace('.png', '.raw'))

def font(name, size):
    return ImageFont.truetype(name, size)

GELASIO_I = '/usr/share/fonts/truetype/google-fonts/ofl/gelasio/Gelasio-Italic[wght].ttf'
LORA_I = '/usr/share/fonts/truetype/google-fonts/Lora-Italic-Variable.ttf'

def text1(idx, x, y, s, f, col, anchor='la'):
    """Crisp text straight at watch pixels (no smoothing)."""
    im = Image.new('1', (W, H), 0); d = ImageDraw.Draw(im); d.fontmode = '1'
    d.text((x, y), s, font=f, fill=1, anchor=anchor)
    m = np.asarray(im, bool); idx[m] = col
    return m

CT_DIG = [[0,240,412,908,910,910,910,910,910,908,412,240,0,0,0,0],[0,240,368,112,112,112,112,112,112,112,112,508,0,0,0,0],[0,496,572,28,28,28,56,120,240,480,448,1020,0,0,0,0],
          [0,504,828,28,28,56,248,28,28,28,540,504,0,0,0,0],[0,56,120,248,504,440,824,824,1022,56,56,56,0,0,0,0],[0,508,384,384,384,504,284,28,28,28,540,496,0,0,0,0],
          [0,120,452,384,896,1016,988,910,910,908,476,248,0,0,0,0],[0,1020,28,28,56,56,120,112,112,224,224,448,0,0,0,0],[0,248,924,924,924,412,504,924,908,910,924,504,0,0,0,0],
          [0,240,920,924,924,924,926,508,12,28,56,496,0,0,0,0]]

def ctdig(idx, x, y, s, col, scale=1, shadow=None):
    for k, ch in enumerate(s):
        if ch == ':':
            for yy in (5, 10):
                for a in range(scale * 2):
                    for b in range(scale * 2):
                        idx[y + yy * scale + b, x + a] = col
            x += 3 * scale + 1
            continue
        g = CT_DIG[int(ch)]
        for yy in range(15):
            for xx in range(12):
                if g[yy] >> (11 - xx) & 1:
                    for a in range(scale):
                        for b in range(scale):
                            Y, X = y + yy * scale + b, x + xx * scale + a
                            if shadow is not None and 0 <= Y + 1 < H and 0 <= X + 1 < W and idx[Y + 1, X + 1] != col: idx[Y + 1, X + 1] = shadow
                            if 0 <= Y < H and 0 <= X < W: idx[Y, X] = col
        x += 11 * scale
    return x

from f5 import F5
def text5(idx, x, y, s, col, scale=1, halo=None):
    """The watch's own 5x7 capitals."""
    s = s.upper()
    pts = []
    for ch in s:
        c = ord(ch) - 32
        if c < 0 or c >= 95: c = 31
        for col_ in range(5):
            for row in range(7):
                if F5[c][col_] >> row & 1:
                    for a in range(scale):
                        for b in range(scale): pts.append((x + col_ * scale + a, y + row * scale + b))
        x += 6 * scale
    if halo is not None:
        for (X, Y) in pts:
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    if 0 <= X + dx < W and 0 <= Y + dy < H: idx[Y + dy, X + dx] = halo
    for (X, Y) in pts:
        if 0 <= X < W and 0 <= Y < H: idx[Y, X] = col
    return x
