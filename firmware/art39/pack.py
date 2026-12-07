"""Pack the 3.9 art into ../art39_data.h: pictures LZ77-packed (pixels as bytes, 8 = see-through;
a flag byte per 8 tokens, bit set = copy: 2 bytes, offset - 1 (11 bits) and length - 3 (5 bits)),
the glyphs (gen_fonts.py), BLOOM's buds and CHESS's moves. Run the bg_*.py, gen_a.c and gen_fonts.py first."""
import os, json, ast
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); OUT = os.path.join(HERE, 'out')
WB, LB, MINM = 11, 5, 3
WIN, MAXL = 1 << WB, (1 << LB) + MINM - 1

def lz(data):
    n = len(data); out = bytearray(); i = 0; heads = {}
    def add(p):
        if p + 2 < n: heads.setdefault(bytes(data[p:p + 3]), []).append(p)
    while i < n:
        fp = len(out); out.append(0); f = 0
        for b in range(8):
            if i >= n: break
            best, bo = 0, 0
            for j in reversed(heads.get(bytes(data[i:i + 3]), [])):
                if i - j > WIN: break
                k = 0
                while k < MAXL and i + k < n and data[j + k] == data[i + k]: k += 1
                if k > best: best, bo = k, i - j
                if best == MAXL: break
            if best >= MINM:
                f |= 1 << b; v = ((bo - 1) << LB) | (best - MINM); out += bytes([v >> 8, v & 255])
                for p in range(i, i + best): add(p)
                i += best
            else:
                out.append(data[i]); add(i); i += 1
        out[fp] = f
    return bytes(out)

def unlz(c, n):                        # the watch's decoder, for the check
    o = bytearray(); p = 0
    while len(o) < n:
        f = c[p]; p += 1
        for b in range(8):
            if len(o) >= n: break
            if f >> b & 1:
                v = c[p] << 8 | c[p + 1]; p += 2
                off, l = (v >> LB) + 1, (v & ((1 << LB) - 1)) + MINM
                for _ in range(l):
                    if len(o) < n: o.append(o[-off])
            else: o.append(c[p]); p += 1
    return bytes(o)

imgs = []                              # (enum name or None, file, w, h)
for nm, f in (('VECTOR', 'vector'), ('CAM', 'cam'), ('DRIVE', 'drive'), ('DISC', 'disc'), ('DESK', 'desk'), ('OFFLINE', 'offline'), ('CRT', 'crt'), ('ATELIER', 'atelier')):
    imgs.append((nm, f, 131, 71))
for h in range(1, 13): imgs.append(('LUCKY0' if h == 1 else None, 'lucky%02d' % h, 131, 71))
imgs.append(('MOON', 'moon', 131, 71))
for k in range(30): imgs.append(('MOON0' if k == 0 else None, 'moon%02d' % k, 63, 63))
for nm, f in (('SKY', 'sky'), ('BLOOM', 'bloom'), ('STAMP', 'stamp')): imgs.append((nm, f, 131, 71))
for h in range(1, 13): imgs.append(('CHESS0' if h == 1 else None, 'chess%02d' % h, 131, 71))

blob = bytearray(); offs = []; names = []
for k, (nm, f, w, h) in enumerate(imgs):
    raw = np.fromfile(os.path.join(OUT, f + '.raw'), np.uint8)
    assert raw.size == w * h, (f, raw.size)
    assert raw.max() <= 8
    c = lz(bytes(raw)); assert unlz(c, w * h) == bytes(raw), f
    offs.append(len(blob)); blob += c
    if nm: names.append('A39_%s = %d' % (nm, k))
offs.append(len(blob))

fonts = json.load(open(os.path.join(OUT, 'fonts.json')))
def font_bytes(gl):
    b = bytearray([len(gl)])
    for g in gl:
        s, w, h, dx, dy, adv = g[:6]
        b += bytes([w, h, dx & 255, dy & 255, adv & 255]) + bytes(g[6:])
    return b
tips = ast.literal_eval(open(os.path.join(OUT, 'bloom_tips.txt')).read())
scenes = json.load(open(os.path.join(OUT, 'chess', 'scenes.json')))

with open(os.path.join(HERE, '..', 'art39_data.h'), 'w') as o:
    o.write('/* 3.9: the art faces\' pictures and glyphs, made by art39/ (see art39/README.md). Do not edit. */\n')
    o.write('enum { %s, A39_N = %d };\n' % (', '.join(names), len(imgs)))
    o.write('static const uint32_t A39_OFF[%d] = {%s};\n' % (len(offs), ','.join(map(str, offs))))
    o.write('static const uint8_t A39[%d] = {\n' % len(blob))
    for i in range(0, len(blob), 32): o.write('  ' + ','.join(str(x) for x in blob[i:i + 32]) + ',\n')
    o.write('};\n')
    for nm, key in (('A39_POP30', 'pop30'), ('A39_POP27', 'pop27'), ('A39_GEL13', 'gel13')):
        b = font_bytes(fonts[key])
        o.write('static const uint8_t %s[%d] = {%s};\n' % (nm, len(b), ','.join(map(str, b))))
    o.write('#define A39_NTIPS %d\nstatic const int16_t A39_TIPS[%d][4] = {%s};\n' % (len(tips), len(tips), ','.join('{%d,%d,%d,%d}' % t for t in tips)))
    o.write('static const char *const A39_MOVES[12] = {%s};\n' % ','.join('"%s"' % s['m'] for s in scenes))
print('pictures', len(imgs), 'bytes', len(blob), 'fonts', sum(len(font_bytes(v)) for v in fonts.values()))

# ---------------- CHESS game: the piece sprites (chess_sprites.py), 4 shades + see-through, a row at a time
SPR_PPU, SPR_U0, SPR_V1 = 72, -0.46, 1.46
def sprites_bytes():
    S = np.load(os.path.join(OUT, 'sprites.npz'))
    table, heads, data = [], [], bytearray()
    seen = {}
    for k, kind in enumerate('PNBRQK'):
        for c, col in enumerate((3, 4)):
            for y in range(8):
                for p in range(3):
                    key = '%s%d_%d_%d' % (kind, col, y if kind in 'NB' else 0, p)
                    if key not in seen:
                        l, a = S[key]
                        q = np.digitize(l, [0.15, 0.34, 0.55] if col == 3 else [0.26, 0.4, 0.6])
                        m = a > 0.5
                        ys, xs = np.where(m)
                        y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
                        q, m = q[y0:y1, x0:x1], m[y0:y1, x0:x1]
                        h, w = q.shape
                        ax, ay = round(-SPR_U0 * SPR_PPU) - x0, round(SPR_V1 * SPR_PPU) - y0
                        rows = []
                        body = bytearray()
                        for r in range(h):
                            rows.append(len(body))
                            v = np.where(m[r], q[r], 4)
                            i = 0
                            while i < w:
                                n = 1
                                while i + n < w and v[i + n] == v[i] and n < 32: n += 1
                                body.append((int(v[i]) << 5) | (n - 1)); i += n
                        seen[key] = len(heads)
                        heads.append((w, h, ax, ay, len(data)))
                        for o in rows: data += bytes([o & 255, o >> 8])
                        data += body
                    table.append(seen[key])
    return table, heads, data
if __name__ == '__main__':
    table, heads, data = sprites_bytes()
    with open(os.path.join(HERE, '..', 'art39_data.h'), 'a') as o:
        o.write('/* CHESS game sprites: index = ((kind P N B R Q K * 2 + black) * 8 + yaw) * 3 + pitch (12, 28, 50 deg);\n'
                '   head: w h ax ay (the base point), CS_SOFF its data; data: h row offsets (from the rows\' start), then rows of runs:\n'
                '   (shade 0-3, 4 = see-through) << 5 | length - 1. %d px a square. */\n' % SPR_PPU)
        o.write('#define CS_PPU %d\nstatic const uint8_t CS_IDX[288] = {%s};\n' % (SPR_PPU, ','.join(map(str, table))))
        assert max(max(h[:4]) for h in heads) < 256
        o.write('static const uint8_t CS_HEAD[%d][4] = {%s};\n' % (len(heads), ','.join('{%d,%d,%d,%d}' % h[:4] for h in heads)))
        o.write('static const uint32_t CS_SOFF[%d] = {%s};\n' % (len(heads), ','.join(str(h[4]) for h in heads)))
        o.write('static const uint8_t CS_SPR[%d] = {\n' % len(data))
        for i in range(0, len(data), 32): o.write('  ' + ','.join(str(x) for x in data[i:i + 32]) + ',\n')
        o.write('};\n')
        # CHESS face's entrance: each hour's standing pieces (kind, black, x, z in 1/256 square, from the board's middle)
        rows = []
        for sc in scenes:
            P = [('PNBRQK'.index(k), 1 if col == 4 else 0, round(x * 256), round(z * 256)) for k, x, z, col, turn, tilt in sc['p'] if not tilt][:6]
            P += [(255, 0, 0, 0)] * (6 - len(P))
            rows.append('{%s}' % ','.join('{%d,%d,%d,%d}' % q for q in P))
        o.write('static const int16_t CS_SCENE[12][6][4] = {%s};\n' % ','.join(rows))
    print('sprites', len(heads), 'bytes', len(data))
