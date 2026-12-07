"""CARD TIME scenes for the 144 x 72 MIP, after the Seiko SDGA001 card display.
Each hour is a photographed-looking arrangement of real playing cards (Byron Knoll's public-domain
deck): the hour card large, tilted and cropped by the screen, the previous hours fanned underneath.
Scenes are composed at 8x, reduced, and mapped to the panel's colours (black, white, red) with an
ordered dither for greys. Minutes are drawn by the watch in the top-right tab at run time."""
from PIL import Image, ImageDraw, ImageFilter
import math, os

SS = 8                                    # supersampling
CW, CH = 144 * SS, 72 * SS
RANKS = ['A', '2', '3', '4', '5', '6', '7', '8', '9', '10', 'J', 'K']   # 1 .. 12 o'clock (12 is the king)
HERE = os.path.dirname(os.path.abspath(__file__))
_cache = {}


def card(rank, suit):
    k = (rank, suit)
    if k not in _cache:
        _cache[k] = Image.open(os.path.join(HERE, f'{rank}{suit}.png')).convert('RGBA')
    return _cache[k]


def place(canvas, rank, suit, cx, cy, height, angle, shadow=True):
    """Paste a card centred at (cx, cy) (screen px), card height in screen px, angle in degrees."""
    im = card(rank, suit)
    h = int(height * SS); w = int(im.width * h / im.height)
    im = im.resize((w, h), Image.LANCZOS)
    # thin dark border so stacked white cards separate (the artwork's own edge is very light)
    d = ImageDraw.Draw(im)
    r = int(h * 0.045)
    d.rounded_rectangle([0, 0, w - 1, h - 1], radius=r, outline=(0, 0, 0, 255), width=SS)
    im = im.rotate(angle, resample=Image.BICUBIC, expand=True)
    x, y = int(cx * SS - im.width / 2), int(cy * SS - im.height / 2)
    if shadow:                                      # a soft drop shadow to the lower right
        a = im.split()[3].filter(ImageFilter.GaussianBlur(SS * 1.2))
        sh = Image.new('RGBA', im.size, (0, 0, 0, 255)); sh.putalpha(a.point(lambda v: int(v * 0.85)))
        canvas.alpha_composite(sh, (x + SS * 2, y + SS * 2))
    canvas.alpha_composite(im, (x, y))


def prev_ranks(h, n):
    return [RANKS[(h - 1 - k) % 12] for k in range(n, 0, -1)]   # oldest first


def scene(hour, suit):
    """hour 1..12, suit 'S' or 'H'."""
    c = Image.new('RGBA', (CW, CH), (0, 0, 0, 255))
    r = RANKS[hour - 1]
    style = 'court' if r in ('J', 'Q', 'K') else ('fanR' if hour % 2 else 'fanL')
    H0 = 104                                         # one card size for the whole scene
    if style == 'fanL':
        # like the Seiko 10: big card turned on its side, earlier hours peeking out below-left
        for i, pr in enumerate(prev_ranks(hour, 2)):
            k = 2 - i                                    # 2 = oldest
            place(c, pr, suit, 94 - k * 8, 42 + k * 9, H0, 66 + k * 5)
        place(c, r, suit, 94, 42, H0, 66)
    elif style == 'fanR':
        # like the Seiko 7: big card on the left, earlier hours fanned out to the right
        for i, pr in enumerate(prev_ranks(hour, 3)):
            k = 3 - i
            place(c, pr, suit, 44 + k * 22, 58 + k * 5, H0, -12 - k * 13, shadow=True)
        place(c, r, suit, 44, 58, H0, -12)
    else:
        # like the Seiko queen: close on the court card, the stack of earlier hours behind
        for i, pr in enumerate(prev_ranks(hour, 3)):
            k = 3 - i
            place(c, pr, suit, 84 - k * 3, 76, 156, 0, shadow=False)
        place(c, r, suit, 84, 76, 156, 0)
    return c.convert('RGB')


BAYER = [[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]


def to_panel(img):
    """144x72 indices: 0 black, 7 white, 4 red. Flat colours of the deck are classified rather than
    dithered (the artwork is line art), so it stays crisp: dark lines black, red red, blue/grey
    fills a fine 50% pattern, yellow and light fills white."""
    small = img.resize((144, 72), Image.LANCZOS)
    px = small.load()
    out = []
    for y in range(72):
        for x in range(144):
            r, g, b = px[x, y]
            lum = (r * 299 + g * 587 + b * 114) / 1000
            if r > 110 and r > g * 1.6 and r > b * 1.6: v = 4             # red
            elif lum < 118: v = 0                                        # ink (keeps thin engraved lines)
            elif b > r + 25 and b > g:                                   # blue fills: grey pattern
                v = 0 if (x + y) & 1 else 7
            elif lum < 150 and (x + y) % 2 == 0 and (x // 1 + y) % 4 == 0: v = 0   # light greys: sparse dots
            else: v = 7
            out.append(v)
    return out


PAL = {0: (28, 30, 27), 7: (214, 216, 204), 4: (196, 58, 48)}

from PIL import ImageFont
_F = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', 15)
def digit_bitmaps():
    """0-9 as 1-bit bitmaps, same height, for the minutes tab."""
    out = []
    for d in '0123456789':
        im = Image.new('L', (12, 16), 0)
        ImageDraw.Draw(im).text((1, -2), d, font=_F, fill=255)
        bb = im.getbbox()
        out.append([[1 if im.getpixel((x, y)) > 110 else 0 for x in range(12)] for y in range(16)])
    return out
DIG = digit_bitmaps()
def minutes_tab(idx, mm):
    """black tab in the top-right corner with the minutes in white"""
    w, h = 29, 16
    x0 = 144 - w
    for y in range(h):
        for x in range(x0, 144):
            if (x == x0 and y == h - 1): continue                 # soften the corner
            idx[y * 144 + x] = 0
    for k, d in enumerate((mm // 10, mm % 10)):
        g = DIG[d]
        for y in range(16):
            for x in range(12):
                if g[y][x]: 
                    xx, yy = x0 + 3 + k * 12 + x - 1, y + 1
                    if 0 <= yy < h: idx[yy * 144 + xx] = 7
    return idx


def preview(idx, scale=4):
    im = Image.new('RGB', (144 * scale, 72 * scale))
    d = ImageDraw.Draw(im)
    for i, v in enumerate(idx):
        x, y = i % 144, i // 144
        d.rectangle([x * scale, y * scale, x * scale + scale - 1, y * scale + scale - 1], fill=PAL[v])
    return im


if __name__ == '__main__':
    import sys
    hours = [int(a) for a in sys.argv[1:]] or [10, 7, 12, 11, 1, 4]
    S = 4
    tiles = []
    for h in hours:
        for su in (SUITS if 'SUITS' in globals() else ('S', 'H')):
            tiles.append(preview(minutes_tab(to_panel(scene(h, su)), (h * 7 + 1) % 60), S))
    cols = 2
    out = Image.new('RGB', (cols * (144 * S + 20) + 20, (len(tiles) + 1) // 2 * (72 * S + 20) + 20), (40, 42, 46))
    for i, t in enumerate(tiles):
        out.paste(t, (20 + (i % cols) * (144 * S + 20), 20 + (i // cols) * (72 * S + 20)))
    out.save(os.path.join(HERE, 'proto.png'))
    print('ok')
