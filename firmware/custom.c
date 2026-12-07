// ---------------------------------------------------------------- your own faces (3.3)
// Faces made in Pulse's face maker are sent over Bluetooth as small files ('P') and drawn here
// from building blocks, so a new face needs no firmware update. They live in .noinit RAM with a
// checksum like the notes: a restart keeps them, a flat battery loses them and Pulse sends them
// again (it compares the checksum in 'S'). 'R' sets the order MODE goes through (and leaves
// faces out).
//
// A face file:  'P' 'F' version(1) background name-length name...  block-count  blocks...
// A block, 13 bytes (+ its text for TEXT):
//   0 type      1 x+64     2 y+64     3 w       4 h        5 t (thickness, or the text's scale)
//   6 colours (low 3 bits: the ink, bits 4-6: the second colour: shadow, outline, the box behind)
//   7 turn (256 = a full turn, clockwise)   8 spin (0 still, 1 seconds, 2 minutes, 3 hours)
//   9 slant (signed: pixels the top moves right)   10 font (0 segments, 1 bold, 2 pixel; + 16: hours and
//   date with a leading zero, + 32: the month as a number, the day in 2 letters)
//   11 flags (CF_*)   12 extra (TEXT: its length; numbers: the gap, 0 = auto; AMPM: 1 hides AM, 2 hides 24H)
// DRAW (3.4): a picture w x h at x, y; its data follows the block, length = extra | t << 8, as runs:
//   a byte under 0x80 = that many + 1 clear pixels, else colour (bits 4-6) for (bits 0-3) + 1 pixels
// 3.5: FLIP = a DRAW of several frames (data: count, frame length x 50 ms, then each frame: length
//   lo hi, runs); CARD = one of Card Time's own cards (w: which, mode in extra: 0 = card w of this
//   hour's hand, 1 = card w of the deck; x, y = how far from where Card Time puts it; h = size %);
//   CTTAB = Card Time's minutes tab; CLIP = the next (extra) pieces are cut to the box x y w h;
//   DATA = a line from the phone (extra = which: 0 weather, 1 next event, 2 now playing, 3 phone
//   battery, 4 a second battery (any); Pulse sends them with 'V'), drawn in the 5x7 capitals at scale t.
// After the pieces, optional animation: 'A' trigger steps, then 10 bytes a step: piece, from dx, dy,
//   turn (256 = a turn), size %, colour (255 = its own), wait, takes (x 50 ms), ease | then << 4,
//   show. Each step brings its piece from the "from" state to where it rests; steps add up.
//   trigger bits: 1 when the face appears, 2 every minute, 4 every hour, 8 LIGHT, 16 loop while lively.
// Text is drawn in the 5x7 capitals; the first window pixel is x 0, y 0 (the case window, 131 x 71).
#define CF_SLOTS 8
#define CF_MAX 1500                               // 3.4: room for a drawing (was 232)
#define CF_ID0 32                                  // face ids 32..39 are your own faces (16..23 before 3.8, which added built-in faces)
#define CF_MAGIC 0x43466333u                       // 3.8 (3.3-3.7: 0x43466332, with the old ids in the MODE order)
#define CF_MAGIC_OLD 0x43466332u
typedef struct { uint32_t magic, sum; uint16_t len[CF_SLOTS]; uint8_t nOrder, pad[3]; uint8_t order[32]; uint8_t d[CF_SLOTS][CF_MAX]; } CfStore;
NOINIT CfStore cf;

enum { CB_TIME = 1, CB_HOURS, CB_MINUTES, CB_SECONDS, CB_COLON, CB_DAY, CB_DATE, CB_MONTH, CB_AMPM,
       CB_BATTERY, CB_BATTPCT, CB_LINK, CB_UNREAD, CB_TEXT, CB_BOX, CB_LINE, CB_RING, CB_TICKS, CB_DAYBAR, CB_YEAR, CB_DRAW,
       CB_CARD, CB_CTTAB, CB_FLIP, CB_CLIP, CB_DATA };
enum { CF_GHOST = 1, CF_BLINK = 2, CF_ONLY12 = 4, CF_ONLY24 = 8, CF_SHADOW = 16, CF_OUTLINE = 32, CF_MIRROR = 64, CF_BACK = 128 };
#define CF_EMPTY 0xFF

static uint32_t cfSum(void)
{
    uint32_t h = 2166136261u;
    const uint8_t *p = (const uint8_t *) cf.len;
    int n = (int) (sizeof(CfStore) - 8);
    for (int i = 0; i < n; i++) h = (h ^ p[i]) * 16777619u;
    return h;
}
static void cfSeal(void) { cf.magic = CF_MAGIC; cf.sum = cfSum(); }
// 3.9: the MODE order outgrew cf.order[32] (31 faces built in + 8 of yours): it lives here now, in its own
// section after the 3.8 stores so every older store keeps its place. cf.order is only read once, to move it.
#ifdef OLLEE_FW
#define NOINIT3 __attribute__((section(".noinit3")))
#else
#define NOINIT3
#endif
#define OX_MAGIC 0x4F583339u
#define OX_MAX 56
typedef struct { uint32_t magic, sum; uint8_t n, pad[3]; uint8_t ids[OX_MAX]; } OrderX;
NOINIT3 OrderX mord;
static uint32_t oxSum(void)
{
    uint32_t h = 2166136261u;
    const uint8_t *p = &mord.n;
    for (int i = 0; i < (int) (sizeof mord - 8); i++) h = (h ^ p[i]) * 16777619u;
    return h;
}
static void oxSeal(void) { mord.magic = OX_MAGIC; mord.sum = oxSum(); }
static int cfMoved;                                 // 3.8: your faces moved from ids 16..23 to 32..39 at this start-up
static void cfCheck(void)                           // at start-up: keep them only if intact
{
    if (cf.magic == CF_MAGIC_OLD && cf.nOrder <= 32 && cf.sum == cfSum())   // kept by 3.3-3.7: move your faces' ids along
    {
        for (int i = 0; i < cf.nOrder; i++) if (cf.order[i] >= 16 && cf.order[i] < 16 + CF_SLOTS) cf.order[i] = (uint8_t) (cf.order[i] + CF_ID0 - 16);
        cfSeal(); cfMoved = 1;
    }
    int ok = cf.magic == CF_MAGIC && cf.nOrder <= 32 && cf.sum == cfSum();
    for (int i = 0; ok && i < CF_SLOTS; i++) ok = cf.len[i] <= CF_MAX;
    if (!ok)
    {
        for (int i = 0; i < CF_SLOTS; i++) cf.len[i] = 0;
        cf.nOrder = 0;
        cfSeal();
    }
    if (!(mord.magic == OX_MAGIC && mord.n <= OX_MAX && mord.sum == oxSum()))
    {
        mord.n = 0;
        if (cf.magic == CF_MAGIC && cf.nOrder && cf.nOrder <= 32)      // 3.8's order: keep it, the new faces after it
        {
            for (int k = 0; k < cf.nOrder; k++) mord.ids[mord.n++] = cf.order[k];
            for (int f = F_VECTOR; f < NFACES && mord.n < OX_MAX; f++) mord.ids[mord.n++] = (uint8_t) f;
        }
        oxSeal();
    }
}
static int cfValid(int slot)
{
    return slot >= 0 && slot < CF_SLOTS && cf.len[slot] >= 7 && cf.len[slot] <= CF_MAX && cf.d[slot][0] == 'P' && cf.d[slot][1] == 'F' && 6 + cf.d[slot][4] <= cf.len[slot];
}
static int faceOk(int f) { return (f >= 0 && f < NFACES) || cfValid(f - CF_ID0); }
static const char *faceName(int f)
{
    static char nm[16];
    if (f >= 0 && f < NFACES) return FACENAME[f];
    if (!cfValid(f - CF_ID0)) return "?";
    const uint8_t *d = cf.d[f - CF_ID0];
    int n = d[4] > 14 ? 14 : d[4], k = 0;
    for (int i = 0; i < n; i++) { uint8_t ch = d[5 + i]; if (ch >= 'a' && ch <= 'z') ch -= 32; if (ch >= 32 && ch < 127) nm[k++] = (char) ch; }
    nm[k] = 0;
    return k ? nm : "MY FACE";
}
static int faceNext(int f)                          // what MODE shows after face f
{
    if (mord.n)
    {
        int at = -1;
        for (int i = 0; i < mord.n; i++) if (mord.ids[i] == f) { at = i; break; }
        for (int k = 1; k <= mord.n; k++)
        {
            int g = mord.ids[(at + k + mord.n) % mord.n];
            if (faceOk(g)) return g;
        }
    }
    for (int k = 1; k <= NFACES + CF_SLOTS; k++)    // no order (or none of it valid): every face
    {
        int i = (f < NFACES ? f : NFACES + f - CF_ID0) + k;
        i %= NFACES + CF_SLOTS;
        int g = i < NFACES ? i : CF_ID0 + i - NFACES;
        if (faceOk(g)) return g;
    }
    return 0;
}

// ---- turning: a sine table, 256 steps a turn, x 1024
static const int16_t SINQ[65] = { 0, 25, 50, 75, 100, 125, 150, 175, 200, 224, 249, 273, 297, 321, 345, 369, 392, 415, 438, 460, 483, 505, 526, 548, 569, 590, 610, 630, 650, 669, 688, 706, 724, 742, 759, 775, 792, 807, 822, 837, 851, 865, 878, 891, 903, 915, 926, 936, 946, 955, 964, 972, 980, 987, 993, 999, 1004, 1009, 1013, 1016, 1019, 1021, 1023, 1024, 1024 };
static int cfSin(int a) { a &= 255; return a < 64 ? SINQ[a] : a < 128 ? SINQ[128 - a] : a < 192 ? -SINQ[a - 128] : -SINQ[256 - a]; }
static int cfCos(int a) { return cfSin(a + 64); }
static int rdiv(int v, int d) { return v >= 0 ? (v + d / 2) / d : -((-v + d / 2) / d); }

// ---- the pieces
static int cfGon(int d, int c, int r) { return d >= 0 && d <= 9 && c >= 0 && c < 5 && r >= 0 && r < 9 && G59[d][r][c] == '#'; }
static void cfDigit(int font, int x, int y, int w, int h, int t, int d, int c, int ghost)
{
    if (font == 0)
    {
        if (ghost) segGhost(x, y, w, h, t, d, c);
        else if (d >= 0) digit7(x, y, w, h, t, d, c, -1);
    }
    else if (font == 1)
    {
        int cw = w / 5 < 1 ? 1 : w / 5, ch = h / 9 < 1 ? 1 : h / 9;
        for (int r = 0; r < 9; r++) for (int k = 0; k < 5; k++)
        {
            if (cfGon(d, k, r)) fill(x + k * cw, y + r * ch, cw, ch, c);
            else if (ghost && cfGon(8, k, r)) fillg(x + k * cw, y + r * ch, cw, ch, GHOST);
        }
    }
    else if (d >= 0) { char s[2] = { (char) ('0' + d), 0 }; text(x, y, s, c, t < 1 ? 1 : t); }
}
static void cfCell(int font, int w, int h, int t, int *cw, int *ch)
{
    if (font == 2) { int s = t < 1 ? 1 : t; *cw = 5 * s; *ch = 7 * s; }
    else if (font == 1) { *cw = (w / 5 < 1 ? 1 : w / 5) * 5; *ch = (h / 9 < 1 ? 1 : h / 9) * 9; }
    else { *cw = w; *ch = h; }
}
static int cfGap(const uint8_t *b, int cw) { return b[12] ? b[12] : ((b[10] & 3) == 2 ? (b[5] < 1 ? 1 : b[5]) : (cw + 2) / 5 < 1 ? 1 : (cw + 2) / 5); }
static void cfLetter(int x, int y, int w, int h, int t, char ch, int c, int ghost)   // segment letters for the day
{
    int m;
    switch (ch)
    {
    case 'S': m = 1|32|64|4|8; break;       case 'U': m = 2|4|8|16|32; break;
    case 'M': m = 1|2|4|16|32|128; break;   case 'O': m = 1|2|4|8|16|32; break;
    case 'T': m = 1|128|256; break;         case 'W': m = 2|4|8|16|32|256; break;
    case 'E': m = 1|8|16|32|64; break;      case 'H': m = 2|4|16|32|64; break;
    case 'F': m = 1|16|32|64; break;        case 'R': m = 1|2|16|32|64|256; break;
    case 'A': m = 1|2|4|16|32|64; break;    default: m = 0;
    }
    int h2 = h / 2;
    for (int pass = ghost ? 0 : 1; pass < 2; pass++)
    {
        int mm2 = pass ? m : 511 & ~m, col = pass ? c : GHOST;
        for (int s = 0; s < 9; s++)
        {
            if (!(mm2 >> s & 1)) continue;
            int hz = s == 0 || s == 3 || s == 6, sx, sy, len;
            switch (s)
            {
            case 0: sx = x + 1; sy = y; len = w - 2; break;
            case 1: sx = x + w - t; sy = y + 1; len = h2 - 1; break;
            case 2: sx = x + w - t; sy = y + h2 + 1; len = h2 - 2; break;
            case 3: sx = x + 1; sy = y + h - t; len = w - 2; break;
            case 4: sx = x; sy = y + h2 + 1; len = h2 - 2; break;
            case 5: sx = x; sy = y + 1; len = h2 - 1; break;
            case 6: sx = x + 1; sy = y + h2 - t / 2; len = w - 2; break;
            case 7: sx = x + w / 2 - t / 2; sy = y + 1; len = h2 - 1; break;
            default: sx = x + w / 2 - t / 2; sy = y + h2 + 1; len = h2 - 2; break;
            }
            for (int i = 0; i < t; i++)
            {
                int in = iabs(2 * i - (t - 1)) / 2;
                if (hz) fillg(sx + in, sy + i, len - 2 * in, 1, col); else fillg(sx + i, sy + in, 1, len - 2 * in, col);
            }
        }
    }
}
static int cfTail(const uint8_t *b) { return b[0] == CB_TEXT ? b[12] : (b[0] == CB_DRAW || b[0] == CB_FLIP) ? (b[12] | b[5] << 8) : 0; }
// what the phone sent with 'V' (weather, next event, phone battery, a second battery)
#define CF_DATA 6
static char cfData[CF_DATA][24];
static const char *cfDataText(int k) { return k == 2 ? (muTitle[0] ? muTitle : "NO MUSIC") : k < CF_DATA && cfData[k][0] ? cfData[k] : "--"; }
static int cfFrame;                                // the flipbook frame being drawn   // bytes after the block
static void cfItoa(char *s, int v) { char t[8]; int n = 0; do t[n++] = (char) ('0' + v % 10); while (v /= 10); int k = 0; while (n) s[k++] = t[--n]; s[k] = 0; }

// the block's box before turning (x0, y0 inclusive; x1, y1 exclusive), and its text if it has one
typedef struct { int x0, y0, x1, y1; } CfBox;
static int cfHoursNow(void) { return hour12(hh); }
static const char *cfAmpm(const uint8_t *b)
{
    if (h24) return (b[12] & 2) ? "" : "24H";
    return hh >= 12 ? "PM" : (b[12] & 1) ? "" : "AM";
}
static void cfMeasure(const uint8_t *b, const uint8_t *txt, CfBox *o)
{
    int type = b[0], x = b[1] - 64, y = b[2] - 64, w = b[3], h = b[4], t = b[5], font = b[10] & 3;
    int cw, ch, g, s = t < 1 ? 1 : t;
    cfCell(font, w, h, t, &cw, &ch);
    g = cfGap(b, cw);
    int ww = w, hh2 = h;
    char tmp[24];
    switch (type)
    {
    case CB_TIME: { int cd = font == 2 ? 5 * s : (t < 2 ? 2 : t); ww = 4 * cw + 4 * g + cd; hh2 = ch; break; }
    case CB_HOURS: case CB_MINUTES: case CB_SECONDS: case CB_DATE: ww = 2 * cw + g; hh2 = ch; break;
    case CB_YEAR: ww = 4 * cw + 3 * g; hh2 = ch; break;
    case CB_COLON: ww = font == 2 ? 5 * s : (t < 2 ? 2 : t); hh2 = ch; break;
    case CB_DAY:
        if (font == 0) { ww = 2 * w + g; hh2 = h; }
        else { ww = textw((b[10] & 32) ? DOW[dow] : DOW3[dow], s); hh2 = 7 * s; }
        break;
    case CB_MONTH: ww = textw((b[10] & 32) ? "12" : MON[mon], s); hh2 = 7 * s; break;
    case CB_AMPM: ww = textw("24H", s); hh2 = 7 * s; break;
    case CB_BATTERY: ww = 20; hh2 = 9; break;
    case CB_BATTPCT: cfItoa(tmp, battery); ww = textw(tmp, s) + 6 * s; hh2 = 7 * s; break;
    case CB_LINK: ww = 7; hh2 = 7; break;
    case CB_UNREAD: ww = 11 + 6 * s; hh2 = 9 > 7 * s ? 9 : 7 * s; break;
    case CB_TEXT: { int n = b[12]; ww = n * 6 * s - s; hh2 = 7 * s; (void) txt; break; }
    case CB_BOX: case CB_DAYBAR: break;
    case CB_LINE: { int tt = t < 1 ? 1 : t; o->x0 = x - tt / 2; o->x1 = o->x0 + tt; o->y0 = y - w; o->y1 = y + 1; return; }
    case CB_RING: case CB_TICKS: hh2 = w; break;
    case CB_DRAW: case CB_FLIP: break;
    case CB_CTTAB: ww = 29; hh2 = 16; break;
    case CB_DATA: { const char *q = cfDataText(b[12]); ww = textw(q, s) + (b[12] == 0 ? 11 : 0); hh2 = 7 * s > 9 ? 7 * s : 9; break; }
    case CB_CARD: case CB_CLIP: break;
    default: ww = 0; hh2 = 0;
    }
    o->x0 = x; o->y0 = y; o->x1 = x + ww; o->y1 = y + hh2;
}
static void cfDraw(const uint8_t *b, const uint8_t *txt)
{
    int type = b[0], x = b[1] - 64, y = b[2] - 64, w = b[3], h = b[4], t = b[5], font = b[10] & 3, zero = (b[10] & 16) != 0;
    int c = b[6] & 7, ghost = (b[11] & CF_GHOST) != 0;
    int cw, ch, g, s = t < 1 ? 1 : t;
    cfCell(font, w, h, t, &cw, &ch);
    g = cfGap(b, cw);
    char tmp[24];
    switch (type)
    {
    case CB_TIME:
    {
        int hv = cfHoursNow(), cd = font == 2 ? 5 * s : (t < 2 ? 2 : t);
        cfDigit(font, x, y, cw, ch, t, (hv >= 10 || h24 || zero) ? hv / 10 : -1, c, ghost);
        cfDigit(font, x + cw + g, y, cw, ch, t, hv % 10, c, ghost);
        int cx = x + 2 * cw + 2 * g;
        if (font == 2) text(cx, y, ":", c, s);
        else { fill(cx, y + ch * 3 / 10 - cd / 2, cd, cd, c); fill(cx, y + ch * 7 / 10 - cd / 2, cd, cd, c); }
        cfDigit(font, cx + cd + 2 * g - g, y, cw, ch, t, mm / 10, c, ghost);
        cfDigit(font, cx + cd + 2 * g - g + cw + g, y, cw, ch, t, mm % 10, c, ghost);
        break;
    }
    case CB_HOURS: case CB_MINUTES: case CB_SECONDS: case CB_DATE:
    {
        int v = type == CB_HOURS ? cfHoursNow() : type == CB_MINUTES ? mm : type == CB_SECONDS ? ss : day;
        int blankTens = ((type == CB_HOURS && !h24) || type == CB_DATE) && !zero;
        cfDigit(font, x, y, cw, ch, t, (v >= 10 || !blankTens) ? v / 10 : -1, c, ghost);
        cfDigit(font, x + cw + g, y, cw, ch, t, v % 10, c, ghost);
        break;
    }
    case CB_YEAR:
    {
        int v = yr;
        for (int i = 3; i >= 0; i--) { cfDigit(font, x + i * (cw + g), y, cw, ch, t, v % 10, c, ghost); v /= 10; }
        break;
    }
    case CB_COLON:
    {
        int cd = font == 2 ? 5 * s : (t < 2 ? 2 : t);
        if (font == 2) text(x, y, ":", c, s);
        else { fill(x, y + ch * 3 / 10 - cd / 2, cd, cd, c); fill(x, y + ch * 7 / 10 - cd / 2, cd, cd, c); }
        break;
    }
    case CB_DAY:
        if (font == 0) { const char *dn = DOW[dow]; cfLetter(x, y, w, h, t < 1 ? 1 : t, dn[0], c, ghost); cfLetter(x + w + g, y, w, h, t < 1 ? 1 : t, dn[1], c, ghost); }
        else text(x, y, (b[10] & 32) ? DOW[dow] : DOW3[dow], c, s);
        break;
    case CB_MONTH: if (b[10] & 32) { tmp[0] = (char) ('0' + (mon + 1) / 10); tmp[1] = (char) ('0' + (mon + 1) % 10); tmp[2] = 0; text(x, y, tmp, c, s); } else text(x, y, MON[mon], c, s); break;
    case CB_AMPM: text(x, y, cfAmpm(b), c, s); break;
    case CB_BATTERY: iconBattery(x, y, battery); break;
    case CB_BATTPCT: { cfItoa(tmp, battery); int e = 0; while (tmp[e]) e++; tmp[e] = '%'; tmp[e + 1] = 0; text(x, y, tmp, c, s); break; }
    case CB_LINK: if (link_ == 2) circle(x + 3, y + 3, 3, c, 1); else if (link_ == 1) circle(x + 3, y + 3, 3, c, 0); break;
    case CB_UNREAD:
        if (notes.count)
        {
            fill(x, y + 1, 9, 1, c); fill(x, y + 7, 9, 1, c); fill(x, y + 1, 1, 7, c); fill(x + 8, y + 1, 1, 7, c);
            line(x + 1, y + 2, x + 4, y + 5, c, 1); line(x + 7, y + 2, x + 4, y + 5, c, 1);
            cfItoa(tmp, (int) notes.count); text(x + 11, y + 1, tmp, c, s);
        }
        break;
    case CB_TEXT:
    {
        int n = b[12] > 22 ? 22 : b[12];
        for (int i = 0; i < n; i++) { uint8_t q = txt[i]; if (q >= 'a' && q <= 'z') q -= 32; tmp[i] = (char) (q >= 32 && q < 127 ? q : ' '); }
        tmp[n] = 0; text(x, y, tmp, c, s);
        break;
    }
    case CB_BOX:
        if (!t) fill(x, y, w, h, c);
        else { fill(x, y, w, t, c); fill(x, y + h - t, w, t, c); fill(x, y, t, h, c); fill(x + w - t, y, t, h, c); }
        break;
    case CB_DAYBAR:
    {
        int f = (hh * 60 + mm) * (w - 2) / 1440;
        fill(x, y, w, 1, c); fill(x, y + h - 1, w, 1, c); fill(x, y, 1, h, c); fill(x + w - 1, y, 1, h, c);
        fill(x + 1, y + 1, f, h - 2, c);
        break;
    }
    case CB_LINE: { int tt = t < 1 ? 1 : t; fill(x - tt / 2, y - w, tt, w + 1, c); break; }
    case CB_RING:
    {
        int r = w / 2, cx = x + r, cy = y + r;
        if (!t) circle(cx, cy, r, c, 1);
        else for (int k = 0; k < t && k < r; k++) circle(cx, cy, r - k, c, 0);
        break;
    }
    case CB_TICKS:
    {
        int r = w / 2, cx = x + r, cy = y + r, len = h < 1 ? 1 : h;
        for (int k = 0; k < 12; k++)
        {
            int a = k * 256 / 12, l = (k % 3 == 0) ? len + len / 2 : len;
            int x0 = cx + rdiv(cfSin(a) * (r - l), 1024), y0 = cy - rdiv(cfCos(a) * (r - l), 1024);
            int x1 = cx + rdiv(cfSin(a) * r, 1024), y1 = cy - rdiv(cfCos(a) * r, 1024);
            line(x0, y0, x1, y1, c, t < 1 ? 1 : t);
        }
        break;
    }
    case CB_DRAW:                                  // your drawing: runs of clear or coloured pixels, row by row
    {
        int n = b[12] | b[5] << 8, k = 0, total = w * h;
        for (int i = 0; i < n && k < total; i++)
        {
            uint8_t v = txt[i];
            if (v < 0x80) { k += v + 1; continue; }
            int col = (v >> 4) & 7, run = (v & 15) + 1;
            for (int j = 0; j < run && k < total; j++, k++) px(x + k % w, y + k / w, col);
        }
        break;
    }
    case CB_FLIP:                                  // a flipbook: frame cfFrame of n
    {
        int n = b[12] | b[5] << 8, frames = n > 0 ? txt[0] : 0, p = 2, total = w * h;
        if (!frames) break;
        int want = cfFrame % frames;
        for (int f = 0; f < want && p + 2 <= n; f++) p += 2 + (txt[p] | txt[p + 1] << 8);
        if (p + 2 > n) break;
        int len = txt[p] | txt[p + 1] << 8, k = 0;
        p += 2;
        for (int i = 0; i < len && p + i < n && k < total; i++)
        {
            uint8_t v = txt[p + i];
            if (v < 0x80) { k += v + 1; continue; }
            int col = (v >> 4) & 7, run = (v & 15) + 1;
            for (int j = 0; j < run && k < total; j++, k++) px(x + k % w, y + k / w, col);
        }
        break;
    }
    case CB_CTTAB:                                 // Card Time's minutes tab, as Card Time draws it
        fill(x, y, 29, 16, K);
        if (x > 0 && (unsigned) (y + 15) < 71) px(x, y + 15, fb[(y + 15) * W + x - 1]);
        for (int k = 0; k < 2; k++)
        {
            const uint16_t *g = CT_DIG[k ? mm % 10 : mm / 10];
            for (int yy = 0; yy < 15; yy++)
                for (int xx = 0; xx < 12; xx++)
                    if (g[yy] >> (11 - xx) & 1) px(x + 2 + k * 12 + xx, y + 1 + yy, c == K ? WH : c);
        }
        break;
    case CB_DATA:
    {
        int xo = 0;
        if (b[12] == 0)                            // weather: a little sun or cloud first
        {
            const char *q = cfData[0];
            int ic = q[0] >= '0' && q[0] <= '4' ? q[0] - '0' : 0;
            if (ic == 1) { circle(x + 4, y + 4, 2, YL, 1); for (int a = 0; a < 8; a++) px(x + 4 + cfSin(a * 32) * 4 / 1024, y + 4 - cfCos(a * 32) * 4 / 1024, YL); }
            else if (ic >= 2) { circle(x + 3, y + 5, 2, c, 1); circle(x + 6, y + 4, 3, c, 1); fill(x + 2, y + 5, 7, 3, c); if (ic >= 3) { px(x + 3, y + 9, BL); px(x + 6, y + 9, BL); } }
            xo = 11;
        }
        const char *q = cfDataText(b[12]);
        if (b[12] == 0 && q[0] >= '0' && q[0] <= '4' && q[1]) q++;
        text(x + xo, y + (b[12] == 0 ? 1 : 0), q, c, s);
        break;
    }
    }
}

#ifndef OLLEE_FW
static int16_t cfBoxes[64][6];                      // the face maker reads where each block landed (by block number)
static int cfBoxN, cfCur;
#define CF_BOX(a, b2, c2, d2, e2, f2) do { if (cfCur >= 0 && cfCur < 64) { int16_t *o = cfBoxes[cfCur]; o[0] = (int16_t) (a); o[1] = (int16_t) (b2); o[2] = (int16_t) (c2); o[3] = (int16_t) (d2); o[4] = (int16_t) (e2); o[5] = (int16_t) (f2); } } while (0)
#endif
static void cfPut(int x, int y, int c) { if ((unsigned) x < 131 && (unsigned) y < 71) fb[y * W + x] = (uint8_t) c; }
static void cfBlockAt(const uint8_t *b, const uint8_t *txt, int scl);
// where Card Time's fit (144 -> 131 columns, 72 -> 71 rows) moves each card's middle on the window:
// worked out from the face itself (mip/firmware/tools: ctfit), so a CARD piece at x 0, y 0 sits where Card Time puts it
static const int8_t CT_WIN[86][2] = {{-13,-1},{-13,-1},{-12,-1},{-6,-1},{-10,0},{-10,-1},{-10,-1},{-13,0},{-13,0},{-13,0},{-3,0},{-11,0},{-11,-1},{-11,-1},{-13,0},{-13,0},{-13,0},{-5,0},{-11,-1},{-11,-1},{-13,-1},{-13,-1},{-13,-1},{-13,-1},{-5,-1},{-11,-1},{-11,-1},{-13,-1},{-13,-1},{-13,-1},{-13,-1},{-3,-1},{-11,-1},{-11,-1},{-13,-1},{-11,0},{-11,0},{-11,0},{-11,-1},{-11,0},{-11,0},{-11,0},{-11,-1},{-13,-1},{-13,-1},{-13,-1},{-3,-1},{-11,0},{-11,-1},{-11,-1},{-13,0},{-13,0},{-13,0},{-4,1},{-11,0},{-11,-1},{-11,-1},{-13,0},{-13,0},{-13,0},{-3,0},{-11,-1},{-11,-1},{-11,-1},{-13,-1},{-13,-1},{-13,-1},{-7,-1},{-11,-1},{-11,-1},{-11,-1},{-13,-1},{-13,-1},{-13,-1},{-4,-1},{-11,-1},{-11,-1},{-11,-1},{-11,0},{-11,0},{-11,0},{-11,-1},{-11,0},{-11,0},{-11,0},{-11,-1}};
// a piece, moved by its animation now: offset, turn, size (256 = its own), colour (-1 = its own)
static void cfBlock(const uint8_t *b, const uint8_t *txt, int ax, int ay, int at, int scl, int acol)
{
    uint8_t c[13];
    for (int i = 0; i < 13; i++) c[i] = b[i];
    int x = c[1] + ax, y = c[2] + ay;
    c[1] = (uint8_t) (x < 0 ? 0 : x > 255 ? 255 : x);
    c[2] = (uint8_t) (y < 0 ? 0 : y > 255 ? 255 : y);
    c[7] = (uint8_t) (c[7] + at);
    if (acol >= 0) c[6] = (uint8_t) ((c[6] & 0xF8) | (acol & 7));
    cfBlockAt(c, txt, scl);
}
static void cfBlockAt(const uint8_t *b, const uint8_t *txt, int scl)
{
    int flags = b[11];
    if ((flags & CF_BLINK) && (ss & 1) && secOn()) return;          // resting seconds: no blinking
    if (!secOn() && (b[0] == CB_SECONDS || b[8] == 1)) return;     // 3.6 seconds on demand: seconds and second hands rest
    if ((flags & CF_ONLY12) && h24) return;
    if ((flags & CF_ONLY24) && !h24) return;
    CfBox bx;
    if (b[0] == CB_CARD)                           // one of Card Time's cards, turned and sized by Card Time's own code
    {
        int sc = ctScene(), k = b[12] == 1 ? b[3] : CT_FIRST[sc] + b[3];
        if (k < 0 || k >= 86 || (b[12] != 1 && k >= CT_FIRST[sc + 1])) return;
        const int16_t *B = CT_BOX[k];
        int a = b[7];
        switch (b[8]) { case 1: a += ss * 256 / 60; break; case 2: a += (mm * 60 + ss) * 256 / 3600; break; case 3: a += ((hh % 12) * 60 + mm) * 256 / 720; break; }
        int pc = b[4] ? b[4] : 100;
        int sx = 256 * pc / 100 * scl / 256, sy = sx;      // Card Time's own pixels (100 % = as Card Time shows it)
        int cx = B[0] + B[2] / 2 + CT_WIN[k][0] + b[1] - 64, cy = B[1] + B[3] / 2 + CT_WIN[k][1] + b[2] - 64;
        ctSpin(k, cx - (B[0] + B[2] / 2), cy - (B[1] + B[3] / 2), (a & 255) * 3600 / 256, sx, sy);
#ifndef OLLEE_FW
        { int hw = B[2] * sx / 512, hh3 = B[3] * sy / 512; CF_BOX(cx - hw, cy - hh3, cx + hw, cy + hh3, cx, cy); }
#endif
        return;
    }
    if (b[0] == CB_CLIP) return;
    cfMeasure(b, txt, &bx);
    if (bx.x1 <= bx.x0 || bx.y1 <= bx.y0) return;
    if (scl == 256 && b[0] == CB_LINE && !(int8_t) b[9] && !(flags & (CF_MIRROR | CF_SHADOW | CF_OUTLINE | CF_BACK)))
    {                                              // a hand: drawn straight at its angle (cheap, it may tick every second)
        int a = b[7];
        switch (b[8])
        {
        case 1: a += ss * 256 / 60; break;
        case 2: a += (mm * 60 + ss) * 256 / 3600; break;
        case 3: a += ((hh % 12) * 60 + mm) * 256 / 720; break;
        }
        int x = b[1] - 64, y = b[2] - 64, len = b[3];
        line(x, y, x + rdiv(cfSin(a) * len, 1024), y - rdiv(cfCos(a) * len, 1024), b[6] & 7, b[5] < 1 ? 1 : b[5]);
#ifndef OLLEE_FW
        CF_BOX(bx.x0, bx.y0, bx.x1, bx.y1, x, y);
#endif
        return;
    }
    // 1) draw the block alone into the scratch picture (free while a face draws)
    uint8_t *keepT = tgt; int kx = ox, ky = oy;
    tgt = cfScratch; ox = oy = 0;
    fill(bx.x0 - 1, bx.y0 - 1, bx.x1 - bx.x0 + 2, bx.y1 - bx.y0 + 2, CF_EMPTY);
    cfDraw(b, txt);
    tgt = keepT; ox = kx; oy = ky;
    // 2) how it turns
    int ang = b[7];
    switch (b[8])
    {
    case 1: ang += ss * 256 / 60; break;
    case 2: ang += (mm * 60 + ss) * 256 / 3600; break;
    case 3: ang += ((hh % 12) * 60 + mm) * 256 / 720; break;
    }
    ang &= 255;
    int slant = (int8_t) b[9], mirror = (flags & CF_MIRROR) != 0;
    int pvx = b[0] == CB_LINE ? b[1] - 64 : (bx.x0 + bx.x1) / 2, pvy = b[0] == CB_LINE ? b[2] - 64 : (bx.y0 + bx.y1) / 2;
    int bh = bx.y1 - bx.y0, fg2 = (b[6] >> 4) & 7;
    int simple = !ang && !slant && !mirror && scl == 256;
    int x0 = bx.x0, y0 = bx.y0, x1 = bx.x1, y1 = bx.y1;
    if (!simple && !ang && scl == 256)             // slant or mirror only: the box, wider by the slant
    {
        x0 = bx.x0 - iabs(slant) - 1; x1 = bx.x1 + iabs(slant) + 1;
    }
    else if (!simple)                              // turned: the circle the box can sweep
    {
        int m2 = 0;
        int cx[4] = { bx.x0 - iabs(slant), bx.x1 + iabs(slant), bx.x0 - iabs(slant), bx.x1 + iabs(slant) }, cy[4] = { bx.y0, bx.y0, bx.y1, bx.y1 };
        for (int i = 0; i < 4; i++) { int dx = cx[i] - pvx, dy = cy[i] - pvy, d = dx * dx + dy * dy; if (d > m2) m2 = d; }
        int m = 0;
        while (m * m < m2) m++;
        m = m * scl / 256 + 1;
        x0 = pvx - m - 1; x1 = pvx + m + 2; y0 = pvy - m - 1; y1 = pvy + m + 2;
    }
    if (x0 < -1) x0 = -1;
    if (y0 < -1) y0 = -1;
    if (x1 > 132) x1 = 132;
    if (y1 > 72) y1 = 72;
    if (flags & CF_BACK) { CfBox q = bx; for (int y = q.y0 - 1; y <= q.y1; y++) for (int x = q.x0 - 1; x <= q.x1; x++) if (simple) cfPut(x, y, fg2); }
    int sn = cfSin(ang), cs = cfCos(ang);
    for (int pass = 0; pass < 2; pass++)
    {
        if (!pass && !(flags & (CF_SHADOW | CF_OUTLINE))) continue;
        for (int y = y0; y < y1; y++)
            for (int x = x0; x < x1; x++)
            {
                int sx = x, sy = y;
                if (!simple)
                {
                    int dx = x - pvx, dy = y - pvy;
                    sx = pvx + rdiv((cs * dx + sn * dy) * 256 / scl, 1024);
                    sy = pvy + rdiv((-sn * dx + cs * dy) * 256 / scl, 1024);
                    if (slant && bh) sx -= (bx.y1 - 1 - sy) * slant / bh;
                    if (mirror) sx = bx.x0 + bx.x1 - 1 - sx;
                }
                if (sx < bx.x0 || sx >= bx.x1 || sy < bx.y0 || sy >= bx.y1 || (unsigned) sx >= W || (unsigned) sy >= H) continue;
                uint8_t v = cfScratch[sy * W + sx];
                if (v == CF_EMPTY) continue;
                if (pass) { cfPut(x, y, v); continue; }
                if (flags & CF_SHADOW) cfPut(x + 1, y + 1, fg2);
                if (flags & CF_OUTLINE) for (int k = -1; k <= 1; k++) for (int j = -1; j <= 1; j++) cfPut(x + j, y + k, fg2);
            }
    }
#ifndef OLLEE_FW
    CF_BOX(bx.x0, bx.y0, bx.x1, bx.y1, pvx, pvy);
#endif
}
static int cfBlocks(int slot, const uint8_t **first)       // the number of blocks, and where they start
{
    const uint8_t *d = cf.d[slot];
    int p = 5 + d[4];
    *first = d;
    if (p >= cf.len[slot]) return 0;
    *first = d + p + 1;
    return d[p];
}
// the animation after the pieces: its trigger, steps and length (ms); 0 steps = none
static int cfAnim(int slot, int *trig, const uint8_t **steps)
{
    const uint8_t *d = cf.d[slot], *b;
    int n = cfBlocks(slot, &b), len = cf.len[slot];
    for (int i = 0; i < n && b + 13 <= d + len; i++) b += 13 + cfTail(b);
    *trig = 0;
    if (b + 3 > d + len || b[0] != 'A') return 0;
    int k = b[2];
    if (b + 3 + k * 10 > d + len) k = (int) (d + len - b - 3) / 10;
    *trig = b[1];
    *steps = b + 3;
    return k;
}
static int cfAnimMs(const uint8_t *st, int k)       // how long it all takes
{
    int end = 0;
    for (int i = 0; i < k; i++)
    {
        const uint8_t *q = st + i * 10;
        int then = q[8] >> 4, reps = then == 1 ? 2 : then == 2 ? 3 : then == 3 ? 3 : 1;
        int e = (q[6] + q[7] * reps) * 50;
        if (e > end) end = e;
    }
    return end;
}
static int cfEase(int e, int p)                    // p 0..256 -> 0..256 (bouncy overshoots a little)
{
    if (p <= 0) return 0;
    if (p >= 256) return 256;
    switch (e)
    {
    case 1: return spring(p * 14 / 256);            // bouncy: Card Time's own spring
    case 2: return p;                               // straight
    case 3: return p < 128 ? 0 : 256;               // snap
    default: return p * p / 256 * (768 - 2 * p) / 256;   // smooth
    }
}
static int cfForceT = -1;                          // the face maker shows a moment of the animation
static void faceCustom(int slot)
{
    fitNative = 2;
    if (!cfValid(slot)) { clear(WH); return; }
    const uint8_t *d = cf.d[slot], *b, *st = 0;
    int bg = d[3] & 7, n = cfBlocks(slot, &b), len = cf.len[slot], trig;
    int k = cfAnim(slot, &trig, &st);
    int t = cfForceT >= 0 ? cfForceT : animKind == AN_CUSTOM ? animF * 50 : -1;
    clear(bg);
#ifndef OLLEE_FW
    for (int i = 0; i < 64; i++) for (int j = 0; j < 6; j++) cfBoxes[i][j] = 0;
    cfBoxN = n < 64 ? n : 64;
#endif
    static uint8_t keep[131 * 71];                 // what a clipping group may not draw over
    int clipLeft = 0, cx0 = 0, cy0 = 0, cx1 = 0, cy1 = 0;
    for (int i = 0; i < n; i++)
    {
        if (b + 13 > d + len) break;
        int tl = cfTail(b);
        if (b + 13 + tl > d + len) break;
        if (b[0] == CB_CLIP)
        {
            for (int y = 0; y < 71; y++) for (int x = 0; x < 131; x++) keep[y * 131 + x] = fb[y * W + x];
            clipLeft = b[12]; cx0 = b[1] - 64; cy0 = b[2] - 64; cx1 = cx0 + b[3]; cy1 = cy0 + b[4];
#ifndef OLLEE_FW
            cfCur = i; CF_BOX(cx0, cy0, cx1, cy1, cx0, cy0);
#endif
            b += 13 + tl;
            continue;
        }
        // where this piece's animation has it now
        int ax = 0, ay = 0, at = 0, scl = 256, acol = -1, hide = 0;
        cfFrame = t >= 0 && b[0] == CB_FLIP && tl > 1 ? t / ((b[14] ? b[14] : 4) * 50) : 0;
        for (int j = 0; j < k; j++)
        {
            const uint8_t *q = st + j * 10;
            if (q[0] != i) continue;
            int wait = q[6] * 50, dur = q[7] * 50 > 0 ? q[7] * 50 : 50, then = q[8] >> 4, ease = q[8] & 15;
            int p;                                 // 0 = the from state, 256 = resting
            if (t < 0) p = 256;
            else if (t < wait) p = 0;
            else
            {
                int u = t - wait, reps = then == 1 ? 2 : then == 2 ? 3 : then == 3 ? 3 : 1;
                if (u >= dur * reps) p = 256;
                else if (then == 3) { int r = u / dur, f = (u % dur) * 256 / dur; p = r == 1 ? 256 - f : f; }   // there, back, there
                else p = (u % dur) * 256 / dur;
            }
            if ((q[9] & 1) && t >= 0 && t < wait) hide = 1;          // appears when its step starts
            if ((q[9] & 2) && t >= 0 && t >= wait + dur) hide = 1;   // goes when it ends
            int e = 256 - cfEase(ease, p);         // how much of the from state is left
            ax += (int8_t) q[1] * e / 256;
            ay += (int8_t) q[2] * e / 256;
            at += (int8_t) q[3] * e / 256;
            if (q[4] && q[4] != 100) scl = scl * (256 * 100 + (q[4] - 100) * e) / (256 * 100);
            if (q[5] != 255 && e > 128) acol = q[5];
        }
#ifndef OLLEE_FW
        cfCur = i;
#endif
        if (!hide && scl > 8) cfBlock(b, b + 13, ax, ay, at, scl, acol);
        b += 13 + tl;
        if (clipLeft && --clipLeft == 0)
            for (int y = 0; y < 71; y++)
                for (int x = 0; x < 131; x++)
                    if (x < cx0 || x >= cx1 || y < cy0 || y >= cy1) fb[y * W + x] = keep[y * 131 + x];
    }
    if (clipLeft)
        for (int y = 0; y < 71; y++)
            for (int x = 0; x < 131; x++)
                if (x < cx0 || x >= cx1 || y < cy0 || y >= cy1) fb[y * W + x] = keep[y * 131 + x];
}
static int cfPlayMs(int slot)                      // the steps, and each flipbook three times round
{
    int trig; const uint8_t *st = 0;
    int k = cfAnim(slot, &trig, &st), ms = k ? cfAnimMs(st, k) : 0;
    const uint8_t *d = cf.d[slot], *b;
    int n = cfBlocks(slot, &b), len = cf.len[slot];
    for (int i = 0; i < n && b + 13 <= d + len; i++)
    {
        if (b[0] == CB_FLIP && cfTail(b) >= 2) { int c = b[13] * (b[14] ? b[14] : 4) * 50 * 3; if (c > ms) ms = c; }
        b += 13 + cfTail(b);
    }
    return ms > 20000 ? 20000 : ms;
}
static void cfPlay(int slot)                       // the face's animation, from the start
{
    int ms = cfPlayMs(slot);
    if (ms > 0) startAnim(AN_CUSTOM, ms / 50 + 2);
}
static int cfTrig(int slot) { int trig = 0; const uint8_t *st; if (cfValid(slot)) cfAnim(slot, &trig, &st); return trig; }
static int cfEverySecond(int slot)                 // does it change every second?
{
    if (!cfValid(slot)) return 0;
    const uint8_t *d = cf.d[slot], *b;
    int n = cfBlocks(slot, &b), len = cf.len[slot];
    for (int i = 0; i < n && b + 13 <= d + len; i++)
    {
        if (b[0] == CB_SECONDS || b[8] == 1 || (b[11] & CF_BLINK)) return 1;
        b += 13 + cfTail(b);
    }
    return 0;
}
// the phone's commands: 'P' slot file (put), 'p' slot (delete), 'R' ids... (MODE order)
static int cfCmd(const uint8_t *b, int n, char *r)
{
    if (b[0] == 'P')
    {
        if (n < 3 || b[1] >= CF_SLOTS || n - 2 > CF_MAX || b[2] != 'P' || (n > 3 && b[3] != 'F')) { r[0] = 'E'; r[1] = 'R'; r[2] = 'R'; r[3] = ' '; r[4] = 'P'; r[5] = 0; return 1; }
        int s = b[1];
        for (int i = 0; i < n - 2; i++) cf.d[s][i] = b[2 + i];
        cf.len[s] = (uint16_t) (n - 2);
        cfSeal();
        r[0] = 'O'; r[1] = 'K'; r[2] = ' '; r[3] = 'P'; r[4] = ' '; cfItoa(r + 5, s);
        return 1;
    }
    if (b[0] == 'p')
    {
        if (n < 2 || b[1] >= CF_SLOTS) { r[0] = 'E'; r[1] = 'R'; r[2] = 'R'; r[3] = ' '; r[4] = 'p'; r[5] = 0; return 1; }
        cf.len[b[1]] = 0;
        cfSeal();
        if (face == CF_ID0 + b[1]) face = 0;
        r[0] = 'O'; r[1] = 'K'; r[2] = ' '; r[3] = 'p'; r[4] = 0;
        return 1;
    }
    if (b[0] == 'V')                               // 'V' key text: a line from the phone for DATA pieces
    {
        if (n < 2 || b[1] >= CF_DATA) { r[0] = 'E'; r[1] = 'R'; r[2] = 'R'; r[3] = ' '; r[4] = 'V'; r[5] = 0; return 1; }
        scopy(cfData[b[1]], b + 2, n - 2, 24);
        r[0] = 'O'; r[1] = 'K'; r[2] = ' '; r[3] = 'V'; r[4] = 0;
        return 1;
    }
    if (b[0] == 'R')                               // 3.9: up to 56 ids (was 32)
    {
        int k = n - 1 > OX_MAX ? OX_MAX : n - 1;
        for (int i = 0; i < k; i++) mord.ids[i] = b[1 + i];
        mord.n = (uint8_t) (k < 0 ? 0 : k);
        oxSeal();
        r[0] = 'O'; r[1] = 'K'; r[2] = ' '; r[3] = 'R'; r[4] = ' '; cfItoa(r + 5, mord.n);
        return 1;
    }
    return 0;
}
EXPORT(w_cfSum) uint32_t w_cfSum(void) { return (cf.sum ^ mord.sum * 31u) & 0x7FFFFFFFu; }   // 3.9: and the MODE order
EXPORT(w_light) void w_light(void) { if (face >= CF_ID0 && (cfTrig(face - CF_ID0) & 8)) cfPlay(face - CF_ID0); }   // LIGHT on a face that plays on it
EXPORT(w_cfAnimAt) void w_cfAnimAt(int ms) { cfForceT = ms; }
EXPORT(w_cfAnimLen) int w_cfAnimLen(int slot) { return cfValid(slot) ? cfPlayMs(slot) : 0; }
#ifndef OLLEE_FW
EXPORT(w_cfBoxes) int16_t *w_cfBoxes(void) { return &cfBoxes[0][0]; }
EXPORT(w_cfBoxN) int w_cfBoxN(void) { return cfBoxN; }
#endif
