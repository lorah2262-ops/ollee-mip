// ---------------------------------------------------------------- 3.9: the art faces
// Fourteen faces laid out for the case window (131 x 71, fitNative 2):
//   VECTOR, CAMCORDER, NIGHT DRIVE, DISC, DESKTOP, OFFLINE, CRT (the 90s screens), and ATELIER, LUCKY,
//   MOON, NIGHT SKY, BLOOM, STAMP, CHESS (painted scenes, reduced and dithered to the 8 colours).
// Each face is a picture kept in flash (art39_data.h, made by art39/: LZ-packed, about 1 KB each)
// with only the time, the date and the phone's lines drawn on top. They are drawn when the minute
// changes (or a press), like the other faces; four show seconds only while you look (secOn) like
// ANALOG. No LED, no radio of their own: the weather, next event and batteries are the lines Pulse
// already sends for your own faces ('V', custom.c).
#ifndef ART39_GEN
#include "art39_data.h"
#else
enum { A39_VECTOR, A39_CAM, A39_DRIVE, A39_DISC, A39_DESK, A39_OFFLINE, A39_CRT };   // art39/gen_a.c paints these
static void art(int k) { (void) k; fitNative = 2; }
#endif

// ---- drawing helpers (also used by art39/gen_a.c to paint the pictures)
static void dpx(int x, int y, int c1, int c2, int lvl) { px(x, y, bayer(x, y) < lvl ? c2 : c1); }   // lvl 0..16: how much of c2
static void dfill(int x, int y, int w, int h, int c1, int c2, int lvl) { for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) dpx(i, j, c1, c2, lvl); }
static int clx0, cly0, clx1 = 130, cly1 = 70;                // clip box for lineC
static void lineC(int x0, int y0, int x1, int y1, int c)
{
    int dx = iabs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -iabs(y1 - y0), sy = y0 < y1 ? 1 : -1, e = dx + dy;
    for (;;)
    {
        if (x0 >= clx0 && x0 <= clx1 && y0 >= cly0 && y0 <= cly1) px(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * e;
        if (e2 >= dy) { e += dy; x0 += sx; }
        if (e2 <= dx) { e += dx; y0 += sy; }
    }
}
static void shadowText(int x, int y, const char *s, int c, int sc, int sh) { text(x + 1, y + 1, s, sh, sc); text(x, y, s, c, sc); }
static void d7(int x, int y, int w, int h, int t, const char *s, int c, int gap)
{
    for (; *s; s++)
    {
        if (*s == ':') { fill(x + 1, y + h / 3 - 1, t, t, c); fill(x + 1, y + 2 * h / 3, t, t, c); x += t + 3; }
        else { if (*s != ' ') digit7(x, y, w, h, t, *s - '0', c, -1); x += w + gap; }
    }
}
static void bevel(int x, int y, int w, int h, int up) { fill(x, y, w, 1, up ? WH : K); fill(x, y, 1, h, up ? WH : K); fill(x, y + h - 1, w, 1, up ? K : WH); fill(x + w - 1, y, 1, h, up ? K : WH); }
static int bay8(int x, int y)                                // 8 x 8 ordered dither, 0..63
{
    int v = 0;
    for (int k = 0; k < 3; k++) { int a = x >> k & 1, b = y >> k & 1; v |= ((a ^ b) << (2 * (2 - k) + 1)) | (b << (2 * (2 - k))); }
    return v;
}

#ifndef ART39_GEN
// ---- the pictures: LZ77, pixels as bytes (8 = see-through), flags in a byte per 8 tokens, a copy
// = 2 bytes: offset - 1 (11 bits), length - 3 (5 bits)
static void lzImg(const uint8_t *s, uint8_t *dst, int w, int h, int stride)
{
    int n = w * h, i = 0, x = 0, y = 0;
    while (i < n)
    {
        uint8_t f = *s++;
        for (int b = 0; b < 8 && i < n; b++)
        {
            if (f >> b & 1)
            {
                int v = s[0] << 8 | s[1]; s += 2;
                int l = (v & 31) + 3, j = i - (v >> 5) - 1;
                int sy = j / w, sx = j - sy * w;
                while (l-- > 0 && i < n)
                {
                    dst[y * stride + x] = dst[sy * stride + sx];
                    if (++sx == w) { sx = 0; sy++; }
                    if (++x == w) { x = 0; y++; }
                    i++;
                }
            }
            else
            {
                dst[y * stride + x] = *s++;
                if (++x == w) { x = 0; y++; }
                i++;
            }
        }
    }
}
static void art(int k) { fitNative = 2; lzImg(A39 + A39_OFF[k], fb, 131, 71, W); }
static void artOver(int k, int x0, int y0, int w, int h)      // a see-through picture over what is there
{
    lzImg(A39 + A39_OFF[k], cfScratch, w, h, w);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { uint8_t c = cfScratch[y * w + x]; if (c < 8) px(x0 + x, y0 + y, c); }
}
// glyphs from art39/gen_fonts.py: n, then per glyph: w h dx dy adv (signed bytes) and the rows
static const uint8_t *glyphAt(const uint8_t *g, int i) { while (i-- > 0) { int w = g[0], h = g[1]; g += 5 + ((w + 7) >> 3) * h; } return g; }
static void glyphDraw(const uint8_t *g, int x, int y, int c, int halo)   // pen at x, y on the baseline
{
    int w = g[0], h = g[1], dx = (int8_t) g[2], dy = (int8_t) g[3], bw = (w + 7) >> 3;
    const uint8_t *b = g + 5;
    for (int pass = halo >= 0 ? 0 : 1; pass < 2; pass++)
        for (int j = 0; j < h; j++) for (int i = 0; i < w; i++)
            if (b[j * bw + (i >> 3)] & (0x80 >> (i & 7)))
            {
                if (pass) px(x + dx + i, y + dy + j, c);
                else for (int a = -1; a <= 1; a++) for (int e = -1; e <= 1; e++) px(x + dx + i + a, y + dy + j + e, halo);
            }
}
static int glyphIdx(char ch) { return ch == ':' ? 10 : ch - '0'; }
static int popW(const uint8_t *f, const char *s) { int w = 0; for (; *s; s++) w += glyphAt(f + 1, glyphIdx(*s))[4]; return w; }
static int popTop(const uint8_t *f) { return (int8_t) glyphAt(f + 1, 8)[3]; }       // the 8's top, above the baseline
static int popH(const uint8_t *f) { return glyphAt(f + 1, 8)[1]; }
// a string of digits centred on (xc, ym) (ym = the digits' middle), or left at xc when left
static void popText(const uint8_t *f, int xc, int ym, const char *s, int c, int halo, int left)
{
    int x = left ? xc : xc - popW(f, s) / 2, yb = ym - popTop(f) - popH(f) / 2;
    for (; *s; s++) { const uint8_t *g = glyphAt(f + 1, glyphIdx(*s)); glyphDraw(g, x, yb, c, halo); x += g[4]; }
}
#endif

// ---- small things the faces share
static void hm(char *b, int lead)                    // "08:15" (lead: keep the hour's 0 in 12-hour time)
{
    int h = hour12(hh), k = 0;
    if (h >= 10 || lead || h24) b[k++] = (char) ('0' + h / 10);
    b[k++] = (char) ('0' + h % 10); b[k++] = ':'; b[k++] = (char) ('0' + mm / 10); b[k++] = (char) ('0' + mm % 10); b[k] = 0;
}
static char *cat(char *d, const char *s) { while (*s) *d++ = *s++; *d = 0; return d; }
static char *catN(char *d, int v, int w) { char t[8]; int n = 0; do t[n++] = (char) ('0' + v % 10); while ((v /= 10) || n < w); while (n) *d++ = t[--n]; *d = 0; return d; }
static int ampm(void) { return !h24; }
static const char *pm(void) { return hh >= 12 ? "PM" : "AM"; }
static const char *phoneLine(int k) { return k < CF_DATA && cfData[k][0] ? cfData[k] : ""; }
static int pctOf(const char *s) { int v = 0, n = 0; while (*s >= '0' && *s <= '9') { v = v * 10 + *s++ - '0'; n++; } return n ? (v > 100 ? 100 : v) : -1; }
static const char *weatherText(void) { const char *q = phoneLine(0); if (q[0] >= '0' && q[0] <= '4' && q[1]) q++; return q; }   // "27C CLOUDY"
static void eventTime(char *b)                        // "@10:30" from "10:30 LAB EXAM"
{
    const char *q = phoneLine(1);
    char *e = cat(b, "@");
    if (q[0] == 'N' && q[1] == 'O' && q[2] == 'W') { cat(e, "NOW"); return; }
    if (!(q[0] >= '0' && q[0] <= '9')) { cat(e, "--:--"); return; }
    for (int i = 0; q[i] && q[i] != ' ' && i < 5; i++) *e++ = q[i];
    *e = 0;
}

// ======================================================================== the 90s screens
static void faceVector(void)
{
    art(A39_VECTOR);
    char b[24], *e;
    e = cat(b, DOW3[dow]); e = cat(e, " "); e = catN(e, day, 2); e = cat(e, " "); cat(e, MON[mon]);
    textC(65, 3, b, WH, 1);
    hm(b, 1); d7(5, 15, 9, 15, 2, b, WH, 2);
    if (secOn()) { catN(b, ss, 2); tx(52, 15, b, RD); }
    // power: the watch, the phone, the board
    int pc[3] = { battery, pctOf(phoneLine(3)), pctOf(phoneLine(4)) };
    for (int k = 0; k < 3; k++)
    {
        int x = 86 + k * 14;
        for (int i = 0; i < 12; i++) { int full = 13 * (i + 1) / 12, h = pc[k] < 0 ? 0 : full * pc[k] / 100; px(x + i, 33 - full, BL); fill(x + i, 33 - h, 1, h, RD); }
    }
    // system information: the weather, the next event
    const char *wq = weatherText();
    if (wq[0])
    {
        int i = 0, k = 0;
        while (wq[i] && wq[i] != ' ' && k < 4) b[k++] = wq[i++];
        b[k++] = ' ';
        while (wq[i] == ' ') i++;
        for (int n = 0; wq[i] && wq[i] != ' ' && n < 3; n++) b[k++] = wq[i++];
        b[k] = 0;
    }
    else cat(b, "-- ---");
    tx(86, 55, b, WH);
    eventTime(b); tx(86, 62, b, WH);
    // the day as thruster output: one bar an hour
    for (int i = 0; i < 24; i++)
    {
        if (i < hh) fill(4 + i * 3, 61, 2, 7, RD);
        else if (i == hh) dfill(4 + i * 3, 61, 2, 7, K, RD, 2 + mm * 12 / 60);
        else fill(4 + i * 3, 67, 2, 1, BL);
    }
}

static void faceCamcorder(void)
{
    art(A39_CAM);
    char b[24], *e;
    hm(b, 0);
    int x = 12;
    text(x - 1, 22, b, CY, 3); text(x + 1, 22, b, MG, 3); text(x, 22, b, WH, 3);
    int xe = x + textw(b, 3) + 3;
    if (ampm()) text(xe, 20, pm(), YL, 1);
    if (secOn())
    {
        catN(b, ss, 2);
        text(xe - 1, 29, b, CY, 2); text(xe + 1, 29, b, MG, 2); text(xe, 29, b, WH, 2);
    }
    e = catN(b, day, 2); e = cat(e, " "); e = catN(e, mon + 1, 2); e = cat(e, " "); e = catN(e, yr, 4); e = cat(e, " "); cat(e, DOW3[dow]);
    shadowText(9, 58, b, YL, 1, K);
}

static void faceDrive(void)
{
    art(A39_DRIVE);
    char b[16], *e;
    hm(b, 1); textC(65, 33, b, K, 1);
    tx(18, 24, DOW3[dow], WH);
    e = cat(b, MON[mon]); e = cat(e, "."); catN(e, day, 1);
    textR(113, 24, b, WH, 1);
}

static void faceDisc(void)
{
    art(A39_DISC);
    char b[16], *e;
    int h = hour12(hh);
    b[0] = (char) ('0' + h / 10); b[1] = (char) ('0' + h % 10); b[2] = 0;
    d7(80, 6, 18, 26, 3, b, WH, 4);
    b[0] = (char) ('0' + mm / 10); b[1] = (char) ('0' + mm % 10);
    d7(80, 37, 18, 26, 3, b, WH, 4);
    e = cat(b, DOW3[dow]); e = cat(e, " "); catN(e, day, 2);
    tx(81, 64, b, CY);
}

static void faceDesk(void)
{
    art(A39_DESK);
    char b[32], *e;
    hm(b, 1); d7(15, 20, 12, 19, 3, b, K, 3);
    tx(84, 21, DOW3[dow], BL);
    e = cat(b, MON[mon]); e = cat(e, " "); catN(e, day, 1); tx(84, 30, b, BL);
    const char *q = phoneLine(1);
    if (!q[0]) q = "NO EVENTS SENT";
    int k = 0; for (; q[k] && k < 16; k++) b[k] = q[k]; b[k] = 0;
    tx(15, 42, b, K);
    int done = (hh * 60 + mm) * 16 / 1440;                    // the day so far, like a copy dialog
    for (int i = 0; i < 16; i++) fill(15 + i * 6, 52, 5, 4, i < done ? BL : WH);
    hm(b, 0); if (ampm()) { char *q2 = b; while (*q2) q2++; cat(q2, pm()); }
    textR(127, 63, b, K, 1);
}

static void faceOffline(void)
{
    art(A39_OFFLINE);
    static const char *const BOT[13] = { "......######....", ".....#......#...", ".....#.##.#.#...", ".....#......#...", ".....########...", "........##......", "...##########...",
        "..#.########.#..", "....########....", "....########....", "....##....##....", "....##....##....", "...###...###...." };
    static const char *const CAC[15] = { "...##....", "...##....", "#..##....", "#..##..#.", "#..##..#.", "####...#.", "...######", "...##....", "...##....", "...##....", "...##....", "...##....", "...##....", "...##....", "...##...." };
    int run = (hh * 60 + mm) * 7, jump = 0;                   // the desert moves on a little every minute
    for (int k = 0; k < 2; k++)
    {
        int x = 140 - (run + k * 83) % 170, tall = k ? 12 : 15;
        if (x > -10 && x < 131) bmp(x, 57 - tall, CAC + 15 - tall, tall, K);
        if (x > 2 && x < 32) jump = 1;                        // one coming: jump it
    }
    bmp(14, jump ? 22 : 34, BOT, 13, K);
    if (jump) for (int i = 0; i < 3; i++) fill(16 + i * 4, 50 + i, 2, 1, K);   // dust where it left the ground
    char b[16];
    hm(b, 1); text(70, 2, b, K, 2);
    catN(b, hh * 60 + mm, 5); tx(96, 18, b, K);
    char *e = cat(b, DOW3[dow]); e = cat(e, " "); catN(e, day, 2); tx(4, 3, b, K);
}

static void faceCRT(void)
{
    art(A39_CRT);
    char b[16], *e;
    e = cat(b, "CH "); catN(e, hour12(hh), 2); shadowText(12, 7, b, GR, 2, K);
    e = cat(b, DOW3[dow]); e = cat(e, " "); catN(e, day, 2); shadowText(84, 9, b, WH, 1, K);
    hm(b, 1); text(23, 24, b, K, 3); text(22, 23, b, GR, 3);
    int v, sec = secOn();
    if (sec) { e = cat(b, "SEC "); catN(e, ss, 2); v = ss * 20 / 60; }
    else { int bt = battery < 0 ? 0 : battery > 100 ? 100 : battery; e = cat(b, "BAT "); e = catN(e, bt, 1); cat(e, "%"); v = (bt * 20 + 50) / 100; }
    tx(13, 46, b, GR);
    for (int i = 0; i < 20; i++) fill(52 + i * 3, 47, 2, 5, i < v ? GR : BL);
}

#ifndef ART39_GEN
// ======================================================================== the painted scenes
// ---- ATELIER: the hands, measured along and across each hand (1/16 px), 2 x 2 samples a pixel
enum { AT_CX = 40, AT_CY = 35 };
// samples of the pixel whose corner is (qx, qy) from the hand's foot that fall inside a hand of length L
// (foot to tip), straight sides hw from its axis up to T, then tapering to the point. side > 0: only the lit half
static int handCov(int qx, int qy, int ca, int sa, int L, int T, int hw, int side)
{
    int c = 0;
    for (int j = 0; j < 2; j++) for (int i = 0; i < 2; i++)
    {
        int x = qx + i * 8 + 4, y = qy + j * 8 + 4;
        int a = (x * ca + y * sa) >> 10, p = (y * ca - x * sa) >> 10;
        if (a < 0 || a > L) continue;
        int lim = a <= T ? hw : hw * (L - a) / (L - T);
        if (p > lim || p < -lim) continue;
        if (side && p < 0) continue;
        c++;
    }
    return c;
}
static void baton(int a3600, int len16, int w16, int tail16)  // a polished baton: lit facet, shaded facet, a shadow on the dial
{
    int ca, sa; dirv(a3600, &ca, &sa);                        // x 1024; a3600 0 = 12 o'clock, clockwise
    int fx = AT_CX * 16 - ca * tail16 / 1024, fy = AT_CY * 16 - sa * tail16 / 1024;   // the foot (the pinion sits on a pixel corner)
    int L = len16 + tail16, T = L - w16 * 12 / 10, hw = w16 / 2;
    int tx_ = fx + ca * L / 1024, ty_ = fy + sa * L / 1024;
    int x0 = (fx < tx_ ? fx : tx_) / 16 - 3, x1 = (fx > tx_ ? fx : tx_) / 16 + 4;
    int y0 = (fy < ty_ ? fy : ty_) / 16 - 3, y1 = (fy > ty_ ? fy : ty_) / 16 + 4;
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++)
    {
        if ((unsigned) x >= 131 || (unsigned) y >= 71) continue;
        int qx = x * 16 - fx, qy = y * 16 - fy;
        int a = ((qx + 8) * ca + (qy + 8) * sa) >> 10, p = ((qy + 8) * ca - (qx + 8) * sa) >> 10;
        if (a < -48 || a > L + 48 || p > hw + 48 || p < -hw - 48) continue;   // only near the hand
        int out = handCov(qx, qy, ca, sa, L, T, hw, 0);
        if (out >= 2) px(x, y, handCov(qx, qy, ca, sa, L, T, hw, 1) >= 2 || ((x + y) & 1) == 0 ? WH : K);   // lit facet, the shaded one checkered
        else if (out == 1) px(x, y, K);                                          // its edge
        else if (handCov(qx - 21, qy - 26, ca, sa, L, T, hw, 0) >= 2) px(x, y, K);   // the shadow, down-right
    }
}
static void needle(int a3600)
{
    int ca, sa; dirv(a3600, &ca, &sa);
    int fx = AT_CX * 16 - ca * 192 / 1024, fy = AT_CY * 16 - sa * 192 / 1024, L = 192 + 672;
    int tx_ = fx + ca * L / 1024, ty_ = fy + sa * L / 1024;
    int x0 = (fx < tx_ ? fx : tx_) / 16 - 1, x1 = (fx > tx_ ? fx : tx_) / 16 + 1;
    int y0 = (fy < ty_ ? fy : ty_) / 16 - 1, y1 = (fy > ty_ ? fy : ty_) / 16 + 1;
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++)
        if ((unsigned) x < 131 && (unsigned) y < 71 && handCov(x * 16 - fx, y * 16 - fy, ca, sa, L, L, 7, 0) >= 2) px(x, y, RD);
    circle((AT_CX * 16 - ca * 144 / 1024) / 16, (AT_CY * 16 - sa * 144 / 1024) / 16, 2, RD, 1);   // the counterweight
    circle(AT_CX, AT_CY, 2, RD, 1);
}
static int mdays39(int m, int y) { static const uint8_t D[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 }; return m == 1 && y % 4 == 0 ? 29 : D[m]; }
static void faceAtelier(void)
{
    art(A39_ATELIER);
    // the date dial: yesterday, today (at the red index), tomorrow
    static const int8_t DX[3] = { -40, -42, -40 }, DY[3] = { 14, 0, -14 };   // r 42 around (160, 35), +-0.33 rad: yesterday below
    int n = mdays39(mon, yr);
    for (int k = 0; k < 3; k++)
    {
        int d = day - 1 + k; if (d < 1) d = mdays39((mon + 11) % 12, yr); if (d > n) d = 1;
        const uint8_t *g = glyphAt(A39_GEL13 + 1, d - 1);
        glyphDraw(g, 160 + DX[k], 35 + DY[k], WH, K);             // the glyphs are kept around their middle
    }
    int hA = (hh % 12) * 300 + mm * 5, mA = mm * 60;          // 1/3600 turns
    baton(hA, 22 * 16, 67, 64);
    baton(mA, 39 * 16, 51, 80);
    if (secOn()) needle(ss * 60);
    px(AT_CX, AT_CY, WH);
}

// ---- LUCKY: the hour is the card on top (12 is the king); Card Time's tab for the minutes
static void faceLucky(void)
{
    int h = hh % 12; if (!h) h = 12;
    art(A39_LUCKY0 + h - 1);
    fill(131 - 28, 0, 28, 17, K);
    ctNum(131 - 28 + 2, 1, mm / 10, WH); ctNum(131 - 28 + 14, 1, mm % 10, WH);
    char b[12], *e = cat(b, DOW3[dow]); e = cat(e, " "); catN(e, day, 1);
    int w = textw(b, 1) + 4;
    fill(131 - w, 18, w, 9, K); tx(131 - w + 2, 19, b, YL);
}

static void haloText(int x, int y, const char *s, int c, int halo)
{
    for (int a = -1; a <= 1; a++) for (int d = -1; d <= 1; d++) if (a || d) text(x + a, y + d, s, halo, 1);
    text(x, y, s, c, 1);
}

// ---- MOON: tonight's moon (30 phases painted), the time, the phase in words
static void faceMoon(void)
{
    art(A39_MOON);
    // the moon's age, in thousandths of a day since a new moon (6 Jan 2000, 18:14 UTC = 02:14 in Manila)
    uint32_t mins = epochOf(yr, mon + 1, day, hh, mm, 0) / 60;   // minutes since 2000
    int32_t t = (int32_t) (mins / 1440u * 1000u + mins % 1440u * 1000u / 1440u) - 6093;
    int P = 29531, age = (int) (((t % P) + P) % P);
    int k = (age * 30 + P / 2) / P % 30;
    artOver(A39_MOON0 + k, 65, 7, 63, 63);
    char b[24], *e;
    hm(b, 0);
    popText(b[4] ? A39_POP27 : A39_POP30, 5, 27, b, WH, K, 1);
    int a60 = age * 60 / P;                                     // 1/60 turns
    int lit = (1024 - isin(a60 + 15)) * 100 / 2048;             // % lit
    if (lit >= 98) cat(b, "FULL MOON");
    else if (lit <= 2) cat(b, "NEW MOON");
    else { e = cat(b, age < P / 2 ? "WAXING " : "WANING "); e = catN(e, lit, 1); cat(e, "%"); }
    haloText(6, 47, b, WH, K);
    int waxing = age < P / 2;
    if (lit >= 98) waxing = 0;                                  // full now: the next is the new moon
    else if (lit <= 2) waxing = 1;                              // new now: the next is the full moon
    int toNext = waxing ? P / 2 - age : P - age;
    if (toNext < 0) toNext += P;                                // new just before the cycle's end: this full moon
    int dd = (toNext + 500) / 1000;
    const char *what = waxing ? "FULL" : "NEW";
    if (dd <= 0) { e = cat(b, what); cat(e, " TONIGHT"); }
    else { e = cat(b, what); e = cat(e, " IN "); e = catN(e, dd, 1); cat(e, dd == 1 ? " DAY" : " DAYS"); }
    haloText(6, 57, b, WH, K);
}

// ---- NIGHT SKY
static void faceSky(void)
{
    art(A39_SKY);
    char b[32], *e;
    hm(b, 0);
    popText(b[4] ? A39_POP27 : A39_POP30, 61, 30, b, WH, K, 0);
    e = cat(b, DOW3[dow]); e = cat(e, " "); e = catN(e, day, 1);
    const char *w = weatherText();
    if (w[0]) { e = cat(e, "  "); int k = 0; while (w[k] && k < 12) *e++ = w[k++]; *e = 0; }
    haloText(61 - textw(b, 1) / 2, 47, b, CY, K);
}

// ---- BLOOM: the sprig's buds open as the hour goes on
static void faceBloom(void)
{
    art(A39_BLOOM);
    int openTo = 38 + 217 * mm / 59;                           // rank under this: open (0..255)
    for (int i = 0; i < A39_NTIPS; i++)
    {
        const int16_t *t = A39_TIPS[i];
        int fx = t[0], fy = t[1];                               // x 4
        int op = t[3] < openTo, r = op ? t[2] * 4 / 10 : 3;     // radius x 4 (closed: 0.7)
        int e = (r + (op ? 8 : 0)) / 4 + 1;                     // the puff and its halo, no further
        for (int dy = -e; dy <= e; dy++) for (int dx = -e; dx <= e; dx++)
        {
            int x = fx / 4 + dx, y = fy / 4 + dy;
            if ((unsigned) x >= 131 || (unsigned) y >= 71) continue;
            int ex = x * 4 + 2 - fx, ey = y * 4 + 2 - fy, d2 = ex * ex + ey * ey;
            int B = bay8(x, y);
            if (d2 <= r * r) px(x, y, (B < 58 || d2 < (r - 3) * (r - 3)) ? WH : K);
            else if (op)
            {
                int ro = r + 7;                                    // + 1.8 px of halo
                if (d2 <= ro * ro && fb[y * W + x] == K)
                {
                    int d = 0; while ((d + 1) * (d + 1) <= d2) d++;   // distance x 4
                    if (B * 25 < 48 * (ro - d)) px(x, y, WH);          // a faint halo: B/64 < 0.12 (ro - d) / 4
                }
            }
        }
    }
    char b[4];
    int h = hour12(hh);
    b[0] = (char) ('0' + h / 10); b[1] = (char) ('0' + h % 10); b[2] = 0;
    popText(A39_POP27, 105, 17, b, WH, -1, 0);
    b[0] = (char) ('0' + mm / 10); b[1] = (char) ('0' + mm % 10);
    popText(A39_POP27, 105, 46, b, WH, -1, 0);
    char d[12], *e = cat(d, DOW3[dow]); e = cat(e, " "); catN(e, day, 1);
    textC(105, 62, d, GR, 1);
}

// ---- STAMP: the hour on the stamp, the minutes in the postmark
static const uint8_t FAT[10][7] = {
    { 0x3E, 0x63, 0x67, 0x6B, 0x73, 0x63, 0x3E }, { 0x18, 0x38, 0x18, 0x18, 0x18, 0x18, 0x3C }, { 0x3E, 0x63, 0x03, 0x1E, 0x30, 0x60, 0x7F },
    { 0x7E, 0x03, 0x03, 0x3E, 0x03, 0x03, 0x7E }, { 0x0E, 0x1E, 0x36, 0x66, 0x7F, 0x06, 0x06 }, { 0x7F, 0x60, 0x7E, 0x03, 0x03, 0x63, 0x3E },
    { 0x1E, 0x30, 0x60, 0x7E, 0x63, 0x63, 0x3E }, { 0x7F, 0x03, 0x06, 0x0C, 0x18, 0x18, 0x18 }, { 0x3E, 0x63, 0x63, 0x3E, 0x63, 0x63, 0x3E },
    { 0x3E, 0x63, 0x63, 0x3F, 0x03, 0x06, 0x3C } };
static void faceStamp(void)
{
    art(A39_STAMP);
    int h = hour12(hh), n = h >= 10 ? 2 : 1;
    int xr = 61 + 7, x0 = xr - n * 8 + 1, y0 = 15;              // right edge where the mockup's 8 sat
    fill(x0 - 1, y0 - 1, n * 8 + 1, 9, BL);
    for (int k = 0; k < n; k++)
    {
        int d = k == 0 && n == 2 ? h / 10 : h % 10;
        for (int j = 0; j < 7; j++) for (int i = 0; i < 7; i++) if (FAT[d][j] & (0x40 >> i)) px(x0 + k * 8 + i, y0 + j, WH);
    }
    char b[12], *e;
    b[0] = (char) ('0' + mm / 10); b[1] = (char) ('0' + mm % 10); b[2] = 0;
    for (int a = -1; a <= 1; a++) for (int d = -1; d <= 1; d++) if (a || d) text(96 - 11 + a, 47 - 7 + d, b, K, 2);
    text(96 - 11, 47 - 7, b, RD, 2);
    e = cat(b, MON[mon]); e = cat(e, " "); catN(e, day, 1); tx(86, 6, b, RD);
    tx(86, 15, DOW3[dow], WH);
}

// ---- CHESS: a different position every hour, in 3D (painted in art39/chess_render.py)
static void chessIntro(int h, int f);                          // chess39.c
static void faceChess(void)
{
    int h = hh % 12; if (!h) h = 12;
    int f22 = animKind == AN_CINE && animN ? animF * 22 / animN : 22;   // the entrance runs 22 frames, or 11 (camera moves short)
    if (animKind == AN_CINE && f22 < 21)                       // coming in: the camera flies down into this hour's view,
    {                                                          // then the painting dissolves over it, then the time
        chessIntro(h, f22 < 15 ? f22 : 15);
        fitNative = 2;
        if (f22 < 16) return;
        lzImg(A39 + A39_OFF[A39_CHESS0 + h - 1], cfScratch, 131, 71, 131);
        int k = (f22 - 15) * 64 / 6;
        for (int y = 0; y < 71; y++) for (int x = 0; x < 131; x++) if (bay8(x, y) < k) fb[y * W + x] = cfScratch[y * 131 + x];
    }
    else art(A39_CHESS0 + h - 1);
    char b[12], *e;
    int hr = hour12(hh), w = (hr >= 10 ? 24 : 12) + 5 + 24;
    int x = 129 - w;
    fill(x - 2, 0, w + 4, 18, K);
    if (hr >= 10) { ctNum(x, 2, hr / 10, WH); x += 12; }
    ctNum(x, 2, hr % 10, WH); x += 12;
    fill(x + 1, 6, 2, 2, WH); fill(x + 1, 12, 2, 2, WH); x += 5;
    ctNum(x, 2, mm / 10, WH); ctNum(x + 12, 2, mm % 10, WH);
    e = cat(b, DOW3[dow]); e = cat(e, " "); catN(e, day, 1);
    int tw = textw(b, 1);
    fill(129 - tw - 2, 19, tw + 4, 9, K); tx(129 - tw, 20, b, WH);
    const char *mv = A39_MOVES[h - 1];
    tw = textw(mv, 1);
    fill(129 - tw - 2, 28, tw + 4, 9, K); tx(129 - tw, 29, mv, GR);
}
#endif
