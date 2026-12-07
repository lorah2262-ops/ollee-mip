/*
 * Watch UI for the Ollee board + LPM009M360A MIP (144 x 72, 8 colours).
 * Plain C, no libc: the same file runs in the browser emulator (WebAssembly)
 * and, later, in the STM32WB55 firmware.
 *
 * Buttons (Ollee schematic names):  L = LIGHT (PD1), C = MODE (PD0), A = ALARM (PE4)
 * v3.0: 11 faces (CASIO, BOLD, TIMELINE, ANALOG, INFO, CARD TIME, TIC MINT, TIC RED, TIC GLOBE,
 *       GLYPHS, PULSE) and the Pulse screens (pulse_ui.c). Notifications are kept across
 *       restarts in .noinit.
 */
#include <stdint.h>

#define W 144
#define H 72
enum { K = 0, BL = 1, GR = 2, CY = 3, RD = 4, MG = 5, YL = 6, WH = 7 };   // RGB bits

static uint8_t fb[W * H] __attribute__((aligned(4)));

// ---------------------------------------------------------------- drawing
static uint8_t *tgt = fb;                       // where drawing goes (the fitted window for overlays)
static int ox, oy;                              // and its offset
static int ovX0 = W, ovX1 = -1;                 // 3.6: the columns the tab overlay drew on (not fb)
static void px(int x, int y, int c)
{
    x += ox; y += oy;
    if ((unsigned) x < W && (unsigned) y < H)
    {
        tgt[y * W + x] = (uint8_t) c;
        if (tgt != fb) { if (x < ovX0) ovX0 = x; if (x > ovX1) ovX1 = x; }
    }
}
static void fill(int x, int y, int w, int h, int c)     // clipped once, then straight rows (most drawing comes here)
{
    x += ox; y += oy;
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y, x1 = x + w > W ? W : x + w, y1 = y + h > H ? H : y + h;
    if (tgt != fb && x1 > x0 && y1 > y0) { if (x0 < ovX0) ovX0 = x0; if (x1 - 1 > ovX1) ovX1 = x1 - 1; }
    typedef uint32_t __attribute__((may_alias)) u32a;
    uint32_t v = (uint8_t) c * 0x01010101u;
    for (int j = y0; j < y1; j++)
    {
        uint8_t *p = tgt + j * W;                         // rows start 4-aligned (W = 144): the middle goes 4 bytes at a time
        int i = x0;
        while (i < x1 && (i & 3)) p[i++] = (uint8_t) c;
        for (; i + 4 <= x1; i += 4) *(u32a *) (p + i) = v;
        while (i < x1) p[i++] = (uint8_t) c;
    }
}
static void clear(int c) { fill(0, 0, W, H, c); }
static int iabs(int v) { return v < 0 ? -v : v; }
static void line(int x0, int y0, int x1, int y1, int c, int t)
{
    int dx = iabs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -iabs(y1 - y0), sy = y0 < y1 ? 1 : -1, e = dx + dy;
    for (;;)
    {
        fill(x0 - t / 2, y0 - t / 2, t, t, c);
        if (x0 == x1 && y0 == y1)
            break;
        int e2 = 2 * e;
        if (e2 >= dy) { e += dy; x0 += sx; }
        if (e2 <= dx) { e += dx; y0 += sy; }
    }
}
static void circle(int cx, int cy, int r, int c, int filled)
{
    for (int y = -r; y <= r; y++)
        for (int x = -r; x <= r; x++)
        {
            int d = x * x + y * y;
            if (filled ? d <= r * r : (d <= r * r && d > (r - 1) * (r - 1)))
                px(cx + x, cy + y, c);
        }
}

// 7-segment digits with bevelled ends, like a Casio LCD
static void segH(int x, int y, int len, int t, int c)
{
    for (int i = 0; i < t; i++)
    {
        int in = iabs(2 * i - (t - 1)) / 2;
        fill(x + in, y + i, len - 2 * in, 1, c);
    }
}
static void segV(int x, int y, int len, int t, int c)
{
    for (int i = 0; i < t; i++)
    {
        int in = iabs(2 * i - (t - 1)) / 2;
        fill(x + i, y + in, 1, len - 2 * in, c);
    }
}
static const uint8_t SEG7[10] = { 0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F };   // gfedcba
static void digit7(int x, int y, int w, int h, int t, int d, int on, int off)
{
    uint8_t m = d < 0 ? 0 : SEG7[d % 10];
    int hh = h / 2;
    int seg[7][5] = {
        { 0, x + 1, y, w - 2, 0 },              // a
        { 1, x + w - t, y + 1, hh - 1, 0 },     // b
        { 1, x + w - t, y + hh + 1, hh - 2, 0 },// c
        { 0, x + 1, y + h - t, w - 2, 0 },      // d
        { 1, x, y + hh + 1, hh - 2, 0 },        // e
        { 1, x, y + 1, hh - 1, 0 },             // f
        { 0, x + 1, y + hh - t / 2, w - 2, 0 }, // g
    };
    for (int s = 0; s < 7; s++)
    {
        int c = (m >> s) & 1 ? on : off;
        if (c < 0)
            continue;
        if (seg[s][0] == 0)
            segH(seg[s][1], seg[s][2], seg[s][3], t, c);
        else
            segV(seg[s][1], seg[s][2], seg[s][3], t, c);
    }
}

// 5x7 font, columns, LSB at the top (ASCII 32..126)
static const uint8_t F5[95][5] = {
{0,0,0,0,0},{0,0,0x5F,0,0},{0,7,0,7,0},{0x14,0x7F,0x14,0x7F,0x14},{0x24,0x2A,0x7F,0x2A,0x12},{0x23,0x13,8,0x64,0x62},{0x36,0x49,0x55,0x22,0x50},{0,5,3,0,0},
{0,0x1C,0x22,0x41,0},{0,0x41,0x22,0x1C,0},{8,0x2A,0x1C,0x2A,8},{8,8,0x3E,8,8},{0,0x50,0x30,0,0},{8,8,8,8,8},{0,0x60,0x60,0,0},{0x20,0x10,8,4,2},
{0x3E,0x51,0x49,0x45,0x3E},{0,0x42,0x7F,0x40,0},{0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4B,0x31},{0x18,0x14,0x12,0x7F,0x10},{0x27,0x45,0x45,0x45,0x39},{0x3C,0x4A,0x49,0x49,0x30},{1,0x71,9,5,3},
{0x36,0x49,0x49,0x49,0x36},{6,0x49,0x49,0x29,0x1E},{0,0x36,0x36,0,0},{0,0x56,0x36,0,0},{0,8,0x14,0x22,0x41},{0x14,0x14,0x14,0x14,0x14},{0x41,0x22,0x14,8,0},{2,1,0x51,9,6},
{0x32,0x49,0x79,0x41,0x3E},{0x7E,0x11,0x11,0x11,0x7E},{0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22},{0x7F,0x41,0x41,0x22,0x1C},{0x7F,0x49,0x49,0x49,0x41},{0x7F,9,9,1,1},{0x3E,0x41,0x41,0x51,0x32},
{0x7F,8,8,8,0x7F},{0,0x41,0x7F,0x41,0},{0x20,0x40,0x41,0x3F,1},{0x7F,8,0x14,0x22,0x41},{0x7F,0x40,0x40,0x40,0x40},{0x7F,2,4,2,0x7F},{0x7F,4,8,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},
{0x7F,9,9,9,6},{0x3E,0x41,0x51,0x21,0x5E},{0x7F,9,0x19,0x29,0x46},{0x46,0x49,0x49,0x49,0x31},{1,1,0x7F,1,1},{0x3F,0x40,0x40,0x40,0x3F},{0x1F,0x20,0x40,0x20,0x1F},{0x7F,0x20,0x18,0x20,0x7F},
{0x63,0x14,8,0x14,0x63},{3,4,0x78,4,3},{0x61,0x51,0x49,0x45,0x43},{0,0,0x7F,0x41,0x41},{2,4,8,0x10,0x20},{0x41,0x41,0x7F,0,0},{4,2,1,2,4},{0x40,0x40,0x40,0x40,0x40},
{0,1,2,4,0},{0x20,0x54,0x54,0x54,0x78},{0x7F,0x48,0x44,0x44,0x38},{0x38,0x44,0x44,0x44,0x20},{0x38,0x44,0x44,0x48,0x7F},{0x38,0x54,0x54,0x54,0x18},{8,0x7E,9,1,2},{8,0x14,0x54,0x54,0x3C},
{0x7F,8,4,4,0x78},{0,0x44,0x7D,0x40,0},{0x20,0x40,0x44,0x3D,0},{0,0x7F,0x10,0x28,0x44},{0,0x41,0x7F,0x40,0},{0x7C,4,0x18,4,0x78},{0x7C,8,4,4,0x78},{0x38,0x44,0x44,0x44,0x38},
{0x7C,0x14,0x14,0x14,8},{8,0x14,0x14,0x18,0x7C},{0x7C,8,4,4,8},{0x48,0x54,0x54,0x54,0x20},{4,0x3F,0x44,0x40,0x20},{0x3C,0x40,0x40,0x20,0x7C},{0x1C,0x20,0x40,0x20,0x1C},{0x3C,0x40,0x30,0x40,0x3C},
{0x44,0x28,0x10,0x28,0x44},{0x0C,0x50,0x50,0x50,0x3C},{0x44,0x64,0x54,0x4C,0x44},{0,8,0x36,0x41,0},{0,0,0x7F,0,0},{0,0x41,0x36,8,0},{8,8,0x2A,0x1C,8},
};
static int text(int x, int y, const char *s, int c, int scale)
{
    for (; *s; s++)
    {
        int ch = (unsigned char) *s;
        if (ch < 32 || ch > 126)
            ch = '?';
        for (int col = 0; col < 5; col++)
            for (int row = 0; row < 7; row++)
                if (F5[ch - 32][col] >> row & 1)
                    fill(x + col * scale, y + row * scale, scale, scale, c);
        x += 6 * scale;
    }
    return x;
}
static int textw(const char *s, int scale) { int n = 0; while (s[n]) n++; return n * 6 * scale - scale; }

// ---------------------------------------------------------------- state
static int hh, mm, ss, dow, day, mon, yr, ms;
static int face, h24 = 1, toastT, tick;
static const char *toastMsg = "";
static int battery = 82;                                 // sample value until measured
#ifndef OLLEE_FW
static int steps = 6420;                                 // sample value (browser emulator only)
#endif
static const char *DOW[7] = { "SU", "MO", "TU", "WE", "TH", "FR", "SA" };
static const char *MON[12] = { "JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC" };
// the faces, in MODE order (v3.0: Cards, Tiles, Numbers, Tank XL and Crash were retired; 3.2 added F-91W)
// 3.8 adds the time tools (like the F-91W's own modes), the games and the data bank (tools38.c)
// 3.9 adds the art faces (faces39.c): the 90s screens and the painted scenes (ids 17..30; your own faces stay at 32)
enum { F_CLASSIC, F_BOLD, F_TIMELINE, F_ANALOG, F_INFO, F_CARDTIME, F_TICMINT, F_TICRED, F_TICGLOBE, F_GLYPHS, F_F91, F_PULSE,
       F_STOP, F_TIMER, F_ALARM, F_GAMES, F_DATA,
       F_VECTOR, F_CAMCORDER, F_DRIVE, F_DISC, F_DESK, F_OFFLINE, F_CRT, F_ATELIER, F_LUCKY, F_MOON, F_SKY, F_BLOOM, F_STAMP, F_CHESS, NFACES };
static const char *FACENAME[NFACES] = { "CASIO", "BOLD", "TIMELINE", "ANALOG", "INFO", "CARD TIME", "TIC MINT", "TIC RED", "TIC GLOBE", "GLYPHS", "F-91W", "PULSE",
       "STOPWATCH", "TIMER", "ALARM", "GAMES", "DATA BANK",
       "VECTOR", "CAMCORDER", "NIGHT DRIVE", "DISC", "DESKTOP", "OFFLINE", "CRT", "ATELIER", "LUCKY", "MOON", "NIGHT SKY", "BLOOM", "STAMP", "CHESS" };

static int hour12(int h) { if (!h24) { h %= 12; if (!h) h = 12; } return h; }
static void num2(char *b, int v) { b[0] = '0' + v / 10 % 10; b[1] = '0' + v % 10; b[2] = 0; }

// ---------------------------------------------------------------- design helpers
// Design rules for this MIP: it reflects room light, so white paper + black ink is the brightest,
// sharpest pairing. Colours are darker (each colour dot reflects only part of the light), so they
// are used only as small accents (red), never for the main reading. One grid: 4 px margins.
#define GHOST 8                                   // "off" LCD segments: a faint 1-in-4 dot pattern
static void pxg(int x, int y, int c)
{
    if (c == GHOST) { if ((x & 1) == 0 && (y & 3) == 1) px(x, y, K); }
    else px(x, y, c);
}
static void fillg(int x, int y, int w, int h, int c)
{
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++)
            pxg(i, j, c);
}
static void rrect(int x, int y, int w, int h, int c)          // filled, corners cut by 1 px
{
    fill(x + 1, y, w - 2, h, c);
    fill(x, y + 1, 1, h - 2, c);
    fill(x + w - 1, y + 1, 1, h - 2, c);
}
static void rframe(int x, int y, int w, int h, int c)         // 1 px outline, rounded corners
{
    fill(x + 1, y, w - 2, 1, c); fill(x + 1, y + h - 1, w - 2, 1, c);
    fill(x, y + 1, 1, h - 2, c); fill(x + w - 1, y + 1, 1, h - 2, c);
}
static void textR(int xr, int y, const char *s, int c, int scale) { text(xr - textw(s, scale), y, s, c, scale); }
static void textC(int xc, int y, const char *s, int c, int scale) { text(xc - textw(s, scale) / 2, y, s, c, scale); }
static void chip(int x, int y, const char *s, int bg, int fg)  // small inverted label
{
    rrect(x, y, textw(s, 1) + 5, 9, bg);
    text(x + 3, y + 1, s, fg, 1);
}

// 7-segment digit with ghost segments (bevelled like a Casio LCD)
static void seg7(int x, int y, int w, int h, int t, int d, int on)
{
    digit7(x, y, w, h, t, d, on, -1);
}
static void segGhost(int x, int y, int w, int h, int t, int d, int on)
{
    uint8_t m = d < 0 ? 0 : SEG7[d % 10];
    int hh2 = h / 2;
    int seg[7][4] = {
        { 0, x + 1, y, w - 2 }, { 1, x + w - t, y + 1, hh2 - 1 }, { 1, x + w - t, y + hh2 + 1, hh2 - 2 },
        { 0, x + 1, y + h - t, w - 2 }, { 1, x, y + hh2 + 1, hh2 - 2 }, { 1, x, y + 1, hh2 - 1 },
        { 0, x + 1, y + hh2 - t / 2, w - 2 },
    };
    for (int s2 = 0; s2 < 7; s2++)
    {
        int c = (m >> s2) & 1 ? on : GHOST;
        for (int i = 0; i < t; i++)
        {
            int in = iabs(2 * i - (t - 1)) / 2;
            if (seg[s2][0] == 0) fillg(seg[s2][1] + in, seg[s2][2] + i, seg[s2][3] - 2 * in, 1, c);
            else fillg(seg[s2][1] + i, seg[s2][2] + in, 1, seg[s2][3] - 2 * in, c);
        }
    }
}

// Bold numerals on a 5 x 9 grid, drawn as blocks with softened outer corners
static const char *G59[10][9] = {
    { "#####", "#...#", "#...#", "#...#", "#...#", "#...#", "#...#", "#...#", "#####" },
    { ".##..", "..#..", "..#..", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.." },
    { "#####", "....#", "....#", "....#", "#####", "#....", "#....", "#....", "#####" },
    { "#####", "....#", "....#", "....#", ".####", "....#", "....#", "....#", "#####" },
    { "#...#", "#...#", "#...#", "#...#", "#####", "....#", "....#", "....#", "....#" },
    { "#####", "#....", "#....", "#....", "#####", "....#", "....#", "....#", "#####" },
    { "#####", "#....", "#....", "#....", "#####", "#...#", "#...#", "#...#", "#####" },
    { "#####", "....#", "....#", "....#", "....#", "....#", "....#", "....#", "....#" },
    { "#####", "#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#", "#####" },
    { "#####", "#...#", "#...#", "#...#", "#####", "....#", "....#", "....#", "#####" },
};
static int gon(int d, int c, int r) { return c >= 0 && c < 5 && r >= 0 && r < 9 && G59[d][r][c] == '#'; }
static void bigDigit(int x, int y, int cw, int ch, int d, int col)
{
    if (d < 0) return;
    int k = (cw < ch ? cw : ch) / 2;                 // corner softening size
    for (int r = 0; r < 9; r++)
        for (int c = 0; c < 5; c++)
        {
            if (!gon(d, c, r)) continue;
            int x0 = x + c * cw, y0 = y + r * ch;
            fill(x0, y0, cw, ch, col);
            // soften convex outer corners
            int up = gon(d, c, r - 1), dn = gon(d, c, r + 1), lf = gon(d, c - 1, r), rt = gon(d, c + 1, r);
            for (int i = 0; i < k; i++)
                for (int j = 0; j < k - i; j++)
                {
                    if (!up && !lf) px(x0 + j, y0 + i, WH);
                    if (!up && !rt) px(x0 + cw - 1 - j, y0 + i, WH);
                    if (!dn && !lf) px(x0 + j, y0 + ch - 1 - i, WH);
                    if (!dn && !rt) px(x0 + cw - 1 - j, y0 + ch - 1 - i, WH);
                }
        }
}

// small icons
static void iconBattery(int x, int y, int pct)      // 20 x 9
{
    rframe(x, y, 18, 9, K);
    fill(x + 18, y + 3, 2, 3, K);
    int w = 14 * (pct < 0 ? 0 : pct > 100 ? 100 : pct) / 100;
    fill(x + 2, y + 2, w, 5, pct <= 20 ? RD : K);
}
static void iconBt(int x, int y, int c)             // 7 x 11 Bluetooth rune
{
    static const char *B[11] = { "..#....", "..##...", "#.#.#..", ".###...", "..#....", ".###...", "#.#.#..", "..##...", "..#....", ".......", "......." };
    static const char *R[9] = { "...#...", "...##..", ".#.#.#.", "..###..", "...#...", "..###..", ".#.#.#.", "...##..", "...#..." };
    (void) B;
    for (int j = 0; j < 9; j++) for (int i = 0; i < 7; i++) if (R[j][i] == '#') px(x + i, y + j, c);
}
static void iconClock(int x, int y, int c)          // 9 x 9
{
    circle(x + 4, y + 4, 4, c, 0);
    fill(x + 4, y + 2, 1, 3, c); fill(x + 4, y + 4, 2, 1, c);
}

static const char *DOW3[7] = { "SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT" };
static int uiBt;                                    // 0 off, 1 on, 2 failed (set by the firmware)

// ---------------------------------------------------------------- faces
// 1 CASIO: the F-91W the case was made for. Paper-white LCD, black bevelled segments with faint
//   "off" segments, day + date on top like the original, small seconds.
static int secOn(void);
static void faceClassic(void)
{
    clear(WH);
    text(4, 3, DOW[dow], K, 1);
    chip(19, 2, h24 ? "24H" : (hh < 12 ? "AM" : "PM"), K, WH);
    char b[16]; num2(b, mon + 1); b[2] = '-'; num2(b + 3, day);
    textR(140, 3, b, K, 1);
    int h = hour12(hh), y = 16, hh_ = 46;
    segGhost(2, y, 22, hh_, 6, h >= 10 ? h / 10 : -1, K);
    segGhost(27, y, 22, hh_, 6, h % 10, K);
    int colon = ss % 2 == 0 || !secOn() ? K : GHOST;    // the colon stops blinking when the seconds rest
    fillg(53, y + 12, 4, 5, colon); fillg(53, y + 29, 4, 5, colon);
    segGhost(61, y, 22, hh_, 6, mm / 10, K);
    segGhost(86, y, 22, hh_, 6, mm % 10, K);
    segGhost(114, y + 22, 12, 24, 3, secOn() ? ss / 10 : -1, K);   // resting: faint 88
    segGhost(128, y + 22, 12, 24, 3, secOn() ? ss % 10 : -1, K);
}

// 2 BOLD: the time and nothing else, as large and as black as the screen allows.
//   No seconds, so the screen changes once a minute: the most readable and the most frugal face.
static void faceNight(void)
{
    clear(WH);
    int h = hour12(hh);
    int o = (!h24 && h < 10) ? -16 : 0;             /* one-digit hour: centre the time */
    if (o == 0) bigDigit(3, 4, 6, 7, h >= 10 ? h / 10 : 0, K);
    bigDigit(36 + o, 4, 6, 7, h % 10, K);
    rrect(69 + o, 21, 6, 7, K); rrect(69 + o, 42, 6, 7, K);
    bigDigit(78 + o, 4, 6, 7, mm / 10, K);
    bigDigit(111 + o, 4, 6, 7, mm % 10, K);
    if (!h24)
    {
        if (o) chip(4, 60, hh < 12 ? "AM" : "PM", K, WH);
        else chip(67, 60, hh < 12 ? "A" : "P", K, WH);  /* two-digit hour: only the colon gap is free */
    }
}

// 3 TIMELINE: time, the day spelled out, and a bar showing where you are in the day.
static void facePixel(void)
{
    clear(WH);
    int h = hour12(hh);
    bigDigit(4, 5, 4, 4, h >= 10 ? h / 10 : (h24 ? 0 : -1), K);
    bigDigit(27, 5, 4, 4, h % 10, K);
    rrect(50, 15, 4, 4, K); rrect(50, 29, 4, 4, K);
    bigDigit(58, 5, 4, 4, mm / 10, K);
    bigDigit(81, 5, 4, 4, mm % 10, K);
    // date column
    text(108, 5, DOW3[dow], K, 2);
    text(108, 23, MON[mon], K, 1);
    char b[4]; num2(b, day);
    text(108, 33, b, RD, 2);
    if (!h24) text(130, 23, hh < 12 ? "AM" : "PM", K, 1);
    // day timeline: 0..24 h, filled up to now, red marker
    int x0 = 4, x1 = 140, y = 52, len = x1 - x0;
    int now = (hh * 60 + mm) * len / 1440;
    rframe(x0, y, len, 7, K);
    fill(x0 + 1, y + 1, now, 5, K);
    for (int t = 1; t < 4; t++) fill(x0 + t * len / 4, y + 7, 1, 2, K);
    fill(x0 + now - 1, y - 3, 3, 13, RD);
    text(x0, 62, "0", K, 1); textC(x0 + len / 4, 62, "6", K, 1); textC(x0 + len / 2, 62, "12", K, 1);
    textC(x0 + 3 * len / 4, 62, "18", K, 1); textR(x1, 62, "24", K, 1);
}

static int isin(int a)                   // sine * 1024, a in 1/60 turns
{
    static const int16_t q[16] = { 0, 107, 213, 316, 416, 512, 602, 685, 761, 828, 887, 935, 974, 1002, 1018, 1024 };
    a %= 60; if (a < 0) a += 60;
    if (a <= 15) return q[a];
    if (a <= 30) return q[30 - a];
    if (a <= 45) return -q[a - 30];
    return -q[60 - a];
}
static void hand(int cx, int cy, int a60, int len, int c, int t)
{
    line(cx, cy, cx + isin(a60) * len / 1024, cy - isin(a60 + 15) * len / 1024, c, t);
}
// finer angle for the hour hand: a720 = 1/720 turns (one step per minute)
static void hand720(int cx, int cy, int a720, int len, int c, int t)
{
    int a = a720 / 12, f = a720 % 12;
    int sx = (isin(a) * (12 - f) + isin(a + 1) * f) / 12, cy2 = (isin(a + 15) * (12 - f) + isin(a + 16) * f) / 12;
    line(cx, cy, cx + sx * len / 1024, cy - cy2 * len / 1024, c, t);
}

// 4 ANALOG: a clean dial (bold hour bars, fine minute dots), date set in type beside it.
static void faceAnalog(void)
{
    clear(WH);
    int cx = 35, cy = 36, r = 33;
    circle(cx, cy, r, K, 0); circle(cx, cy, r - 1, K, 0);
    for (int i = 0; i < 60; i++)
    {
        int sx = isin(i), sy = isin(i + 15);
        if (i % 5)
            px(cx + sx * (r - 4) / 1024, cy - sy * (r - 4) / 1024, K);
        else
            line(cx + sx * (r - 4) / 1024, cy - sy * (r - 4) / 1024, cx + sx * (r - (i % 15 ? 8 : 10)) / 1024,
                 cy - sy * (r - (i % 15 ? 8 : 10)) / 1024, K, i % 15 ? 2 : 3);
    }
    hand720(cx, cy, (hh % 12) * 60 + mm, 16, K, 4);
    hand(cx, cy, mm, 25, K, 3);
    if (secOn()) { hand(cx, cy, ss + 30, 6, RD, 1); hand(cx, cy, ss, 28, RD, 1); }
    circle(cx, cy, 3, K, 1); px(cx, cy, RD);
    // date: weekday, big day number, month
    fill(76, 8, 1, 56, K);
    text(84, 8, DOW3[dow], K, 2);
    int d = day;
    seg7(84, 28, 18, 28, 5, d / 10, K);
    seg7(105, 28, 18, 28, 5, d % 10, K);
    text(126, 28, MON[mon], RD, 1);
    if (!h24) text(126, 49, hh < 12 ? "AM" : "PM", K, 1);
}

// 5 INFO: the watch's own state in three tiles: battery, Bluetooth, clock crystal.
static void tile(int x, int y, int w, int h) { rframe(x, y, w, h, K); }
static void faceStatus(void)
{
    clear(WH);
    char b[16]; int h = hour12(hh);
    num2(b, h); b[2] = ':'; num2(b + 3, mm);
    text(4, 3, b, K, 2);
    char d[16]; const char *w = DOW3[dow]; const char *mn = MON[mon];
    d[0] = w[0]; d[1] = w[1]; d[2] = w[2]; d[3] = ' '; num2(d + 4, day); d[6] = ' '; d[7] = mn[0]; d[8] = mn[1]; d[9] = mn[2]; d[10] = 0;
    textR(140, 7, d, K, 1);
    fill(4, 21, 136, 1, K);
    // battery
    tile(4, 26, 42, 42);
#ifdef OLLEE_FW
    int mv = battMv, pct = battery;
#else
    int mv = 2950, pct = battery;
#endif
    iconBattery(15, 31, pct);
    num2(b, pct > 99 ? 99 : pct);
    if (mv) { int xe = text(13, 44, b, K, 2); text(xe, 49, "%", K, 1); } else textC(25, 44, "--", K, 2);
    char v[8]; v[0] = '0' + mv / 1000 % 10; v[1] = '.'; v[2] = '0' + mv / 100 % 10; v[3] = '0' + mv / 10 % 10; v[4] = 'V'; v[5] = 0;
    textC(25, 59, mv ? v : "--", K, 1);
    // bluetooth
    tile(51, 26, 42, 42);
    iconBt(68, 30, K);
    textC(72, 44, uiBt == 1 ? "ON" : uiBt == 2 ? "ERR" : "OFF", uiBt == 2 ? RD : K, 2);
    textC(72, 59, "BT", K, 1);
    // clock source
    tile(98, 26, 42, 42);
    iconClock(115, 30, K);
#ifdef OLLEE_FW
    const char *cs = clockSrc;
#else
    const char *cs = "LSE";
#endif
    int xtal = cs[2] == 'E';
    textC(119, 44, xtal ? "OK" : "RC", xtal ? K : RD, 2);
    textC(119, 59, "CLOCK", K, 1);
}

// ---------------------------------------------------------------- animation state
// Faces can animate briefly (about half a second to a second): when you switch faces, when the
// minute changes (GLYPHS) and when the hour changes (CARD TIME). The firmware asks
// w_anim() and draws frames quickly only while it returns 1, so the watch still sleeps otherwise.
enum { AN_NONE, AN_SWITCH, AN_MINUTE, AN_DEAL, AN_SEC, AN_TAB, AN_CUSTOM, AN_CINE };   // 3.9: AN_CINE = CHESS's camera coming in
// Springy easing (Balatro-like): 0 .. 256 with an overshoot past 256 before it settles.
static const int16_t SPRING[15] = { 0, 68, 191, 283, 315, 303, 275, 252, 242, 244, 251, 256, 259, 258, 256 };
static int spring(int t) { return t <= 0 ? 0 : t >= 14 ? 256 : SPRING[t]; }
static const uint8_t BAYER[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
static int bayer(int x, int y) { return BAYER[(y & 3) * 4 + (x & 3)]; }
// The Tic faces animate every second only for a while after a button press, then tick plainly,
// so the watch is not drawing 8 frames a second all day.
#define TIC_LIVELY_S 60
static int livelyT = TIC_LIVELY_S;
static uint32_t livelySec;                     // 3.6: when livelyT was last counted down (0 = just set)
// 3.6 seconds on demand: faces with a small seconds display (Casio, Analog, F-91W, Glyphs' shimmer,
// your own faces' seconds) show them for a minute after a press (the lively window), then drop
// them and are drawn once a minute like Bold. secAlways (Pulse: 'D' 1) keeps them all the time.
static int secAlways;
static int secOn(void) { return secAlways || livelyT > 0; }
static int animKind, animF, animN, oldH = -1, oldM = -1, lastMin = -1, lastHour = -1, fLastSec = -1;
static uint8_t snap[W * H] __attribute__((aligned(4)));   // the previous picture, for wipes (and Card Time's resting cards)
static int ctCacheSc = -1;                       // 3.6: the scene whose resting cards snap holds
static int csSnapOk;                             // 3.9: or the chess game's resting picture (chess39.c)
static int snapGames;                              // 3.8: or the GAMES face's fan (tools38.c)
static int animStep = 1;
static void startAnim(int kind, int frames) { animKind = kind; animF = 0; animN = frames; }

// ---------------------------------------------------------------- CARD TIME (after the Seiko EPD card watch)
// Each hour is a scene of real playing cards (Byron Knoll's public-domain deck), composed and
// reduced to this panel by cardtime/compose.py: the hour card large and tilted (A = 1 ... 10,
// J = 11, Q = 12), the cards of the hours before fanned underneath. Spades before noon, hearts
// after. The minutes sit in a black tab in the top-right corner, like on the Seiko.
#include "cardtime_data.h"
// Every new hour the banker clears the table and flicks the cards back in: the old cards are swept
// off towards the far side, then each card of the new hour comes skidding in from the dealer,
// spinning as it slides, oldest first, the hour card last, each landing with a small skid.
static void dirv(int a3600, int *dx, int *dy);
static uint8_t ctBuf[CT_MAXPIX];
static int ctCollect;                                    // 1: sweep the old cards away first
static void ctDraw(int k, int dx, int dy)                // a resting (unrotated) card
{
    static const uint8_t COLS[3] = { K, WH, RD };
    const int16_t *B = CT_BOX[k];
    int w = B[2], h = B[3], x0 = B[0] + dx, y0 = B[1] + dy, p = 0;
    for (uint32_t i = CT_SPR_OFF[k]; i < CT_SPR_OFF[k + 1] && p < w * h; i++)
    {
        int n = (CT_SPR[i] >> 2) + 1, code = CT_SPR[i] & 3;
        if (code == 3) { p += n; continue; }
        while (n-- && p < w * h)
        {
            int x = x0 + p % w, y = y0 + p / w;
            if (x >= 0 && x < W && y >= 0 && y < H) fb[y * W + x] = COLS[code];
            p++;
        }
    }
}
#define CT_TURN 1                                       // direction that undoes a card's tilt in ctSpin
static int ctSceneOf(int h24v) { int h = h24v % 12; if (!h) h = 12; return (h24v < 12 ? 0 : 12) + h - 1; }
static int ctScene(void) { return ctSceneOf(hh); }
static int ctOld;                                       // the scene being cleared away
// A card in flight: turned by a3600 / 3600 of a turn, then scaled by sx, sy / 256 along the screen
// axes (sx near 0 = seen edge-on while it flips over).
static void ctSpin(int k, int dx, int dy, int a3600, int sx, int sy)
{
    if (a3600 == 0 && sx == 256 && sy == 256) { ctDraw(k, dx, dy); return; }
    if (sx < 8 || sy < 8) return;
    static const uint8_t COLS[4] = { K, WH, RD, 255 };
    const int16_t *B = CT_BOX[k];
    int w = B[2], h = B[3], p = 0;
    for (uint32_t i = CT_SPR_OFF[k]; i < CT_SPR_OFF[k + 1] && p < w * h; i++)      // unpack the card
    {
        int n = (CT_SPR[i] >> 2) + 1, c = COLS[CT_SPR[i] & 3];
        while (n-- && p < w * h) ctBuf[p++] = (uint8_t) c;
    }
    int sn, mc; dirv(((a3600 % 3600) + 3600) % 3600, &sn, &mc);
    int cs = -mc;                                          // sin, cos * 1024
    int big = sx > sy ? sx : sy;
    int cx = B[0] + dx + w / 2, cy = B[1] + dy + h / 2, R = (w > h ? w : h) * 3 / 4 * big / 256 + 2;
    int ya = cy - R < 0 ? 0 : cy - R, yb = cy + R >= H ? H - 1 : cy + R;
    int xa = cx - R < 0 ? 0 : cx - R, xb = cx + R >= W ? W - 1 : cx + R;
    for (int y = ya; y <= yb; y++)
        for (int x = xa; x <= xb; x++)
        {
            int X = (x - cx) * 256 / sx, Y = (y - cy) * 256 / sy;
            int u = ((cs * X + sn * Y) >> 10) + w / 2, v = ((-sn * X + cs * Y) >> 10) + h / 2;
            if (u < 0 || u >= w || v < 0 || v >= h) continue;
            int c = ctBuf[v * w + u];
            if (c != 255) fb[y * W + x] = (uint8_t) c;
        }
}
// ---- the hour change: the banker clears the table, then flicks the new hour's cards in
//   gather  the old cards are drawn together towards the banker's side (the top edge),
//           one after another, straightening and getting smaller as they slide away from you
//   scoop   the gathered pile is scooped up off the top with a quick, speeding swoosh
//   deal    as the pile goes, the new hour's cards come skidding in from the dealer one by one,
//           spinning as they slide, oldest first, the hour card last, each landing with a small skid
enum { G_N = 7, L_N = 5, D_GAP = 3, D_FLY = 7 };
static int ctSweep(void) { return ctCollect ? G_N + (CT_FIRST[ctOld + 1] - CT_FIRST[ctOld] - 1) + L_N : 0; }
static int ctDealStart(void) { int sw = ctSweep(); return sw > 3 ? sw - 3 : sw; }   // dealing starts as the pile leaves
static int ctFrames(void)
{
    int sc = ctScene(), n = CT_FIRST[sc + 1] - CT_FIRST[sc];
    return ctDealStart() + (n - 1) * D_GAP + D_FLY + 1;
}
static int lerp(int a, int b, int t) { return a + (b - a) * t / 256; }
static void ctTab(void);
static void faceCardTime(void)
{
    int sc = ctScene(), first = CT_FIRST[sc], n = CT_FIRST[sc + 1] - first;
    int f = animKind == AN_DEAL ? animF : 9999;
    // 3.6: resting, the cards don't change all hour: keep them (in snap, free while no face
    // switch runs) and only the minutes tab is drawn again each minute
    typedef uint32_t __attribute__((may_alias)) u32c;
    if (f == 9999 && ctCacheSc == sc) { for (int i = 0; i < W * H / 4; i++) ((u32c *) fb)[i] = ((const u32c *) snap)[i]; ctTab(); return; }
    clear(K);
    if (f < ctSweep())                                    // the banker clears the table
    {
        static const int16_t SMOOTH[G_N] = { 13, 49, 97, 159, 207, 243, 256 };
        int o0 = CT_FIRST[ctOld], on = CT_FIRST[ctOld + 1] - o0, gEnd = G_N + on - 1;
        int tl = f - gEnd + 1, ldy = 0, lrot = 0;
        if (tl > 0) { ldy = -tl * tl * 110 / (L_N * L_N); lrot = tl * tl * 8; }
        for (int j = 0; j < on; j++)
        {
            int k = o0 + j, tg = f - j;
            int g = tg < 0 ? 0 : tg >= G_N ? 256 : SMOOTH[tg];
            const int16_t *B = CT_BOX[k];
            int fx = B[0] + B[2] / 2, fy = B[1] + B[3] / 2;
            int gx = 72 + (j - on / 2) * 3, gy = 14 + j;           // the pile, fanned a little
            int scl = lerp(256, 150, g);                              // smaller as it slides away
            int dx = (gx - fx) * g / 256, dy = (gy - fy) * g / 256 + ldy;
            int rot = CT_TURN * B[4] * 10 * g / 256 + (j - on / 2) * 40 * g / 256 + lrot;
            ctSpin(k, dx, dy, rot, scl, scl);
        }
    }
    // the deal: each card comes from the dealer's hand beyond the top edge, sliding fast and
    // spinning, then slows, skids a touch past its spot and settles (256 = resting)
    static const int16_t SLIDE[D_FLY] = { 102, 179, 225, 251, 261, 259, 256 };
    int d0 = f == 9999 ? -9999 : ctDealStart();
    for (int j = 0; j < n; j++)
    {
        int t = f - d0 - j * D_GAP, k = first + j;
        if (t < 0) break;                                 // not dealt yet (later cards lie on top)
        if (t >= D_FLY) { ctDraw(k, 0, 0); continue; }
        int p = SLIDE[t];
        const int16_t *B = CT_BOX[k];
        int fx = B[0] + B[2] / 2, fy = B[1] + B[3] / 2;
        int sx = 60 + j * 9, sy = -70;
        int dx = (sx - fx) * (256 - p) / 256, dy = (sy - fy) * (256 - p) / 256;
        int spin = (j & 1 ? -1 : 1) * (500 + j * 90);
        ctSpin(k, dx, dy, spin * (256 - p) / 256, 256, 256);
    }
    if (f == 9999) { for (int i = 0; i < W * H / 4; i++) ((u32c *) snap)[i] = ((const u32c *) fb)[i]; ctCacheSc = sc; snapGames = 0; csSnapOk = 0; }
    ctTab();
}
static void ctTab(void)
{
    // the minutes tab; on a new minute it drops in from above and bounces
    int x0 = W - 29, dy = animKind == AN_TAB ? -17 + 17 * spring(animF * 14 / animN) / 256 : 0;
    if (dy < 0) fill(x0, 0, 29, 16 + dy, K);
    else { fill(x0, 0, 29, 16 + dy, K); }
    px(x0, 15 + dy, fb[(15 + (dy > 0 ? dy : 0)) * W + x0 - 1]);
    for (int k = 0; k < 2; k++)
    {
        const uint16_t *g = CT_DIG[k ? mm % 10 : mm / 10];
        for (int y = 0; y < 15; y++)
            for (int x = 0; x < 12; x++)
                if (g[y] >> (11 - x) & 1) px(x0 + 2 + k * 12 + x, y + 1 + dy, WH);
    }
}

// ---------------------------------------------------------------- notifications (v2.3)
// Sent by the Pulse MIP app. Newest last; up to NOTE_MAX, the oldest goes when full. They live in
// .noinit RAM with a checksum, so turning Bluetooth off (a restart) doesn't lose unread ones.
// Viewer: MODE = done with this one (next), ALARM = next page, or done when on the last page,
// LIGHT = keep it up. 20 s without a press hides the viewer; unread ones stay (badge), and
// ALARM opens them again.
#define NOTE_MAX 8
#define NOTE_APP 16
#define NOTE_TITLE 28
#define NOTE_BODY 160
#define NOTE_GROUP 16
#define NOTE_MAGIC 0x4E6F7430u
typedef struct { uint8_t h, m, flags, pad; char app[NOTE_APP]; char title[NOTE_TITLE]; char body[NOTE_BODY]; char group[NOTE_GROUP]; } Note;
typedef struct { uint32_t magic, count, sum; Note n[NOTE_MAX]; } NoteStore;
#ifdef OLLEE_FW
#define NOINIT __attribute__((section(".noinit")))
#else
#define NOINIT
#endif
NOINIT NoteStore notes;
static int noteOn, noteCur, notePage, noteSecs, noteSlide, noteLastSec = -1;
#define NOTE_LINE 18                                  // characters per line in the bubble
#define NOTE_ROWS 3                                   // lines in the bubble

static uint32_t noteSum(void)
{
    uint32_t h = 2166136261u ^ notes.count;
    const uint8_t *p = (const uint8_t *) notes.n;
    int n = (int) (notes.count <= NOTE_MAX ? notes.count : 0) * (int) sizeof(Note);
    for (int i = 0; i < n; i++) h = (h ^ p[i]) * 16777619u;
    return h;
}
static void noteSeal(void) { notes.magic = NOTE_MAGIC; notes.sum = noteSum(); }
static void noteCheck(void)                           // at start-up: keep them only if intact
{
    if (notes.magic != NOTE_MAGIC || notes.count > NOTE_MAX || notes.sum != noteSum())
    {
        notes.count = 0;
        noteSeal();
    }
}
static void scopy(char *d, const uint8_t *s, int n, int cap)
{
    int k = 0;
    for (int i = 0; i < n && k < cap - 1; i++)
    {
        uint8_t ch = s[i];
        if (ch >= 'a' && ch <= 'z') ch = (uint8_t) (ch - 32);   // the 5x7 capitals read best on this screen
        if (ch == '\n' || (ch >= 32 && ch <= 126)) d[k++] = (char) ch;
    }
    d[k] = 0;
}
static void noteShow(int i) { noteOn = 1; noteCur = i; notePage = 0; noteSecs = 20; noteSlide = 0; animKind = AN_NONE; }
// data = app 0x1F title 0x1F body [0x1F group] (ASCII); h > 23: unknown time
static void notePush(int h, int m, int flags, const uint8_t *data, int n)
{
    if (notes.count >= NOTE_MAX)
    {
        for (int i = 1; i < NOTE_MAX; i++) notes.n[i - 1] = notes.n[i];
        notes.count = NOTE_MAX - 1;
    }
    Note *e = &notes.n[notes.count];
    const uint8_t *part[4] = { data, 0, 0, 0 };
    int len[4] = { n, 0, 0, 0 }, k = 0;
    for (int i = 0; i < n && k < 3; i++)
        if (data[i] == 0x1F) { len[k] = (int) (data + i - part[k]); k++; part[k] = data + i + 1; len[k] = (int) (data + n - part[k]); }
    e->h = (uint8_t) (h > 23 ? hh : h); e->m = (uint8_t) (h > 23 ? mm : m); e->flags = (uint8_t) flags; e->pad = 0;
    scopy(e->app, part[0], len[0], NOTE_APP);
    scopy(e->title, part[1] ? part[1] : (const uint8_t *) "", len[1], NOTE_TITLE);
    scopy(e->body, part[2] ? part[2] : (const uint8_t *) "", len[2], NOTE_BODY);
    scopy(e->group, part[3] ? part[3] : (const uint8_t *) "", len[3], NOTE_GROUP);
    notes.count++;
    noteSeal();
    noteShow((int) notes.count - 1);                   // the newest shows straight away
}
static void noteRemove(int i)
{
    if (i < 0 || i >= (int) notes.count) return;
    for (int j = i + 1; j < (int) notes.count; j++) notes.n[j - 1] = notes.n[j];
    notes.count--;
    noteSeal();
}
static void noteClear(void) { notes.count = 0; noteSeal(); noteOn = 0; }
// the length of the body line starting at s (word wrap at NOTE_LINE); *next = where the next starts
static int noteWrap(const char *s, int *next)
{
    int n = 0, sp = -1;
    while (s[n] && s[n] != '\n' && n < NOTE_LINE) { if (s[n] == ' ') sp = n; n++; }
    if (s[n] == '\n') { *next = n + 1; return n; }
    if (!s[n]) { *next = n; return n; }
    if (s[n] == ' ') { *next = n + 1; return n; }    // the break falls on a space
    if (sp > 0) { *next = sp + 1; return sp; }
    *next = n; return n;                              // one long word: cut it
}
static int noteLines(const char *s) { int c = 0, nx; while (*s) { noteWrap(s, &nx); s += nx; c++; } return c; }
static void noteDone(void)                            // MODE, or ALARM on the last page: read
{
    noteRemove(noteCur);
    if (notes.count == 0) { noteOn = 0; return; }
    noteShow(noteCur > 0 ? noteCur - 1 : (int) notes.count - 1);   // the next older one
    noteSlide = 3;                                    // no slide between them
}
static void noteButton(int b)                         // 0 = LIGHT, 1 = MODE, 2 = ALARM
{
    noteSecs = 20;
    if (b == 1) noteDone();
    else if (b == 2)
    {
        if ((notePage + 1) * NOTE_ROWS < noteLines(notes.n[noteCur].body)) notePage++;
        else noteDone();
    }
}
static uint32_t hash32(uint32_t x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }

// 4 x 7 block numerals (GLYPHS)
static const char *TF[10][7] = {
    { "####", "#..#", "#..#", "#..#", "#..#", "#..#", "####" }, { "..#.", ".##.", "..#.", "..#.", "..#.", "..#.", ".###" },
    { "####", "...#", "...#", "####", "#...", "#...", "####" }, { "####", "...#", "...#", ".###", "...#", "...#", "####" },
    { "#..#", "#..#", "#..#", "####", "...#", "...#", "...#" }, { "####", "#...", "#...", "####", "...#", "...#", "####" },
    { "####", "#...", "#...", "####", "#..#", "#..#", "####" }, { "####", "...#", "...#", "..#.", ".#..", ".#..", ".#.." },
    { "####", "#..#", "#..#", "####", "#..#", "#..#", "####" }, { "####", "#..#", "#..#", "####", "...#", "...#", "####" },
};
// is cell (c, r) of a 4-digit time layout lit? layout: d1 [c0..c0+3], d2, colon, d3, d4 (1 cell gaps)
static int timeCell(int h, int m, int c, int r, int *colon)
{
    *colon = 0;
    int hd = hour12(h);
    int dg[4] = { hd >= 10 ? hd / 10 : (h24 ? 0 : -1), hd % 10, m / 10, m % 10 };
    static const int X[4] = { 0, 5, 12, 17 };
    if (r < 0 || r > 6) return 0;
    for (int i = 0; i < 4; i++)
        if (c >= X[i] && c < X[i] + 4) return dg[i] >= 0 && TF[dg[i]][r][c - X[i]] == '#';
    if (c == 10 && (r == 2 || r == 4)) { *colon = 1; return 1; }
    return 0;
}

// ---------------------------------------------------------------- fisheye tiles (after the Fossil Big Tic)
// The grid is wrapped round a sphere: tiles are big in the middle and squeezed towards the edge,
// and the grid lines curve. sphere_lut.h says, for every pixel, where it lands on the flat grid.
#include "sphere_lut.h"
enum { T_OUT = -1, T_OFF = 0, T_ON = 1, T_GAP = 2 };
// look a pixel up on a grid of cols x rows tiles; spin shifts the grid sideways (in 1/64 tiles).
// returns the tile kind and its column / row.
// spanU / spanV: the u / v value (out of 127) where the grid ends.
static int tileCorner;                                     // set when the pixel sits where gap lines cross
static int sphTile(int u, int v, int cols, int rows, int spanU, int spanV, int spin, int *col, int *row)
{
    if (u == -128) return T_OUT;
    int fx = (u * cols * 32) / spanU + cols * 32 + spin;    // 1/64 tile units
    int fy = (v * rows * 32) / spanV + rows * 32;
    *col = fx >> 6; *row = fy >> 6;
    int gx = fx & 63, gy = fy & 63;
    tileCorner = gx < 8 && gy < 10;
    if (gx < 8 || gy < 10) return T_GAP;
    return T_ON;
}
// big sword hands with a white body and black edge, like the luminous hands on the real watch
static void dirv(int a3600, int *dx, int *dy)            // unit vector * 1024 for 1/3600 turns
{
    int a = a3600 / 60, f = a3600 % 60;
    *dx = (isin(a) * (60 - f) + isin(a + 1) * f) / 60;
    *dy = -(isin(a + 15) * (60 - f) + isin(a + 16) * f) / 60;
}
static void sword(int cx, int cy, int a3600, int len, int wid, int fillc, int edge)
{
    int dx, dy; dirv(a3600, &dx, &dy);
    int R = len + 3;
    for (int y = cy - R; y <= cy + R; y++)
        for (int x = cx - R; x <= cx + R; x++)
        {
            int px_ = (x - cx) * 16, py_ = (y - cy) * 16;          // 1/16 px
            int t = (px_ * dx + py_ * dy) / 1024;                   // along the hand
            int d = (px_ * dy - py_ * dx) / 1024; if (d < 0) d = -d;  // across
            int L = len * 16, w;
            if (t < -48 || t > L + 16) continue;
            int belly = L * 2 / 5;                                  // widest point
            if (t < 0) w = 14;
            else if (t < belly) w = 14 + (wid * 16 - 14) * t / belly;
            else w = wid * 16 * (L - t) / (L - belly);
            if (w < 0) w = 0;
            if (d <= w) px(x, y, t > L * 2 / 10 && d < w - 14 && t < L - 20 ? fillc : edge);
            else if (d <= w + 14 && t <= L + 12) px(x, y, edge);
        }
}
static void hub(int cx, int cy, int c1, int c2) { circle(cx, cy, 4, c2, 1); circle(cx, cy, 2, c1, 1); px(cx, cy, c2); }
static void ticHands(int c1, int c2)
{
    sword(72, 36, (hh % 12) * 300 + mm * 5, 20, 4, c1, c2);
    sword(72, 36, mm * 60 + (secOn() ? ss : 0), 33, 3, c1, c2);
    hub(72, 36, c1, c2);
}
static int digitOn(int d, int c, int r) { return d >= 0 && c >= 0 && c < 4 && r >= 0 && r < 7 && TF[d][r][c] == '#'; }
// is tile (c, r) lit for a two-digit number laid out on an 11 x 9 grid?
static int twoDigit(int n, int c, int r) { return c < 5 ? digitOn(n / 10, c - 1, r - 1) : digitOn(n % 10, c - 6, r - 1); }

// ---------------------------------------------------------------- TIC MINT, TIC RED: hands over ticking seconds
// The seconds are drawn huge in tiles on the bulging grid and tick every second with an LCD-style
// fade; the hour and minute are told by two sword hands. Mint (blue tiles) and Red (yellow tiles).
// How far tile row r has turned over to the new second (0 .. 16): the change runs down the face
// from the top row to the bottom row, each row fading over like an old LCD.
static int rowFade(int r, int rows)
{
    if (animKind != AN_SEC) return 16;
    int v = ((animF + 1) * 24 - r * 24 * (animN - 2) / rows) * 16 / 40;
    return v < 0 ? 0 : v > 16 ? 16 : v;
}
static void faceTic(int ground, int tile, int grid, int hand1, int hand2)
{
    // 3.6: resting (seconds on demand), the tiles show the minutes and the face is drawn once a minute
    int v = secOn() ? ss : mm, olds = secOn() ? (ss + 59) % 60 : mm;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
        {
            int i = y * W + x, c = 0, r = 0;
            int k = sphTile(SPH_U[i], SPH_V[i], 11, 9, 80, 62, 0, &c, &r);
            int fade = rowFade(r, 9);
            int nw = twoDigit(v, c, r), od = twoDigit(olds, c, r), b = bayer(x, y);
            int on = nw && od ? 1 : nw ? b < fade : od ? b >= fade : 0;
            if (k == T_GAP) fb[i] = on ? ground : ((x + y) & 1) == 0 || tileCorner ? grid : ground;
            else fb[i] = on ? tile : ground;
        }
    ticHands(hand1, hand2);
}
static void faceTicMint(void) { faceTic(WH, BL, CY, WH, K); }
static void faceTicRed(void) { faceTic(RD, YL, K, WH, K); }

// ---------------------------------------------------------------- TIC GLOBE (blue and yellow)
// A yellow lattice runs down the middle. On each side a blue mesh is pulled in towards it like a
// sheet sucked into a funnel, and the seconds digit on that side bends with the mesh. Every second
// the mesh flows a step in towards the middle while the digit fades over.
static void faceTicGlobe(void)
{
    int sv = secOn() ? ss : mm, olds = secOn() ? (ss + 59) % 60 : mm;   // 3.6: resting, the minutes
    int flow = secOn() ? (ss * 4 + (animKind == AN_SEC ? animF * 4 / animN : 4)) % 12 : 0;   // flows in during the tick   // mesh phase, half units
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
        {
            int i = y * W + x, gu = GLB_U[i], gv = GLB_V[i];
            if (gu == 255)                                       // the yellow lattice
            {
                int lx = (x - 72 + 300) % 6, ly = (y + 300 - 36) % 6;
                fb[i] = lx >= 1 && lx <= 3 && ly >= 1 && ly <= 3 ? BL : YL;
                continue;
            }
            int right = x >= 72;
            // the seconds digit: tens on the left, units on the right, 4 x 7 tiles, 12 x 8 units
            // digit rows follow the screen (half way to the mesh) so the numbers stay readable
            int ry = (y - 36) * 4 + gv / 2 + 120;                  // mostly screen rows, a little of the pinch
            int col = (gu - 12) / 25, row = ry >= 0 ? ry / 34 : -1;
            if (!right) col = 3 - col;                            // read left to right on the left side too
            int inTile = gu >= 12 && (gu - 12) % 25 >= 3 && ry >= 0 && ry % 34 >= 4;
            int dn = right ? sv % 10 : sv / 10, dold = right ? olds % 10 : olds / 10;
            int fade = rowFade(row, 7);
            int nw = inTile && digitOn(dn, col, row), od = inTile && digitOn(dold, col, row), b = bayer(x, y);
            int on = nw && od ? 1 : nw ? b < fade : od ? b >= fade : 0;
            // mesh lines, left out where they would crowd closer than about 3 pixels (no moire near the band)
            int nb = right ? (x < W - 1 ? GLB_U[i + 1] : gu) : (x > 0 ? GLB_U[i - 1] : gu);
            int dgu = nb == 255 ? 99 : (nb > gu ? nb - gu : gu - nb);
            int dgv = y < H - 1 ? GLB_V[i + W] - gv : 2; if (dgv < 0) dgv = -dgv;
            int mesh = (dgu <= 4 && (gu + flow) % 12 < 2) || (dgv <= 2 && ((gv % 6) + 6) % 6 == 0);
            fb[i] = on ? K : (mesh ? CY : BL);
        }
    ticHands(WH, K);
}

// ---------------------------------------------------------------- GLYPHS (after the Fossil glyph dial)
// A field of small invented glyphs on black. The ones that spell the time glow green; the rest
// stay dim blue and a few of them change every second. On the minute the green ones scramble
// and settle into the new time.
static int glyphDim;
static void gpx(int x, int y, int c) { if (!glyphDim || ((x + y) & 1)) px(x, y, c); }
#define px gpx
#define fill(X, Y, WW, HH, C) for (int _j = 0; _j < (HH); _j++) for (int _i = 0; _i < (WW); _i++) gpx((X) + _i, (Y) + _j, C)
static void glyph(int x, int y, uint32_t g, int c)        // 5 x 5 rune built from a few strokes
{
    int strokes = glyphDim ? 2 : 3 + (g & 1);
    for (int k = 0; k < strokes; k++, g >>= 5)
    {
        int t = g & 3, a = (g >> 2) & 3;
        int p = a == 3 ? 4 : a * 2;                       // row or column 0, 2, 4
        int from = (g >> 4) & 1 ? 0 : 2, len = (g >> 4) & 1 ? 5 : 3;
        if (t == 0) fill(x + from, y + p, len, 1, c);                 // horizontal stroke
        else if (t == 1) fill(x + p, y + from, 1, len, c);            // vertical stroke
        else if (t == 2) { for (int i = 0; i < 3; i++) px(x + p / 2 + i, y + 1 + i, c); }   // slash
        else { fill(x + 1, y + 1, 3, 1, c); fill(x + 1, y + 3, 3, 1, c); px(x + p / 2 + 1, y + 2, c); }   // box-ish
    }
}
#undef px
#undef fill
static int fitNative;                                     // the face already fits the visible width
#define VW_F91 131
static void faceGlyphs(void)
{
    clear(K);
    fitNative = 1;
    uint32_t minuteSeed = (uint32_t) (hh * 60 + mm) * 2654435761u;
    int scramble = animKind == AN_MINUTE && animF < animN - 2;
    for (int r = 0; r < 12; r++)
        for (int c = 0; c < 22; c++)                            // 22 cells: the visible width
        {
            int col, on = timeCell(hh, mm, c - 1, r - 2, &col);
            if (animKind == AN_MINUTE && animF < animN / 2) on = timeCell(oldH, oldM, c - 1, r - 2, &col);
            uint32_t id = (uint32_t) (r * 24 + c);
            uint32_t g = hash32(id * 977u + minuteSeed);
            if (!on && secOn() && (hash32(id + 0x51u) % 6) == (uint32_t) (ss % 6)) g = hash32(id * 31u + (uint32_t) ss * 7919u);  // shimmer
            if (on && scramble) g = hash32(id * 131u + (uint32_t) animF * 7u + minuteSeed);
            glyphDim = !on;
            int gx = c * 6 - 1;
            if (on) { int gc = col && ss % 2 && secOn() ? CY : GR; fill(gx, r * 6 + 1, 5, 5, gc); glyph(gx, r * 6 + 1, g, K); }   // carved rune
            else glyph(gx, r * 6 + 1, g, BL);
        }
}

// 12 F-91W: the owner's own F-91W, measured from a photo of its LCD and laid out for the case
//   window (131 x 71, fitNative 2): day in segment letters, the date over the seconds, PM, big
//   slanted digits and small seconds. Only the lit segments, no faint "off" ones.
static void f91Bar(int x, int y, int len, int t, int horiz)    // one bevelled segment
{
    for (int i = 0; i < t; i++)
    {
        int in = iabs(2 * i - (t - 1)) / 2;
        if (horiz) fill(x + in, y + i, len - 2 * in, 1, K); else fill(x + i, y + in, 1, len - 2 * in, K);
    }
}
// 7 segments + two middle verticals for the day's letters; bits a b c d e f g, h = centre top, i = centre bottom
static void f91Letter(int x, int y, int w, int h, int t, char ch)
{
    int m;
    switch (ch)
    {
    case 'S': m = 1|32|64|4|8; break;       case 'U': m = 2|4|8|16|32; break;
    case 'M': m = 1|2|4|16|32|128; break;   case 'O': m = 1|2|4|8|16|32; break;
    case 'T': m = 1|128|256; break;         case 'W': m = 2|4|8|16|32|256; break;
    case 'E': m = 1|8|16|32|64; break;      case 'H': m = 2|4|16|32|64; break;
    case 'F': m = 1|16|32|64; break;        case 'R': m = 1|2|16|32|64|256; break;
    case 'A': m = 1|2|4|16|32|64; break;    case 'L': m = 8|16|32; break;
    default: m = 0;
    }
    int h2 = h / 2;
    if (m & 1)   f91Bar(x + 1, y, w - 2, t, 1);
    if (m & 2)   f91Bar(x + w - t, y + 1, h2 - 1, t, 0);
    if (m & 4)   f91Bar(x + w - t, y + h2 + 1, h2 - 2, t, 0);
    if (m & 8)   f91Bar(x + 1, y + h - t, w - 2, t, 1);
    if (m & 16)  f91Bar(x, y + h2 + 1, h2 - 2, t, 0);
    if (m & 32)  f91Bar(x, y + 1, h2 - 1, t, 0);
    if (m & 64)  f91Bar(x + 1, y + h2 - t / 2, w - 2, t, 1);
    if (m & 128) f91Bar(x + w / 2 - t / 2, y + 1, h2 - 1, t, 0);
    if (m & 256) f91Bar(x + w / 2 - t / 2, y + h2 + 1, h2 - 2, t, 0);
}
static void f91Slant(int x, int y, int w, int h, int s)    // the LCD's italic: each row moves right by (bottom - row) * s / h
{
    for (int r = 0; r < h; r++)
    {
        int sh = (h - 1 - r) * s / h, yy = y + r;
        if (!sh || yy < 0 || yy >= H) continue;
        for (int i = w - 1; i >= 0; i--)
        {
            int src = x + i, dst = src + sh;
            if (dst < VW_F91) fb[yy * W + dst] = fb[yy * W + src];
        }
        for (int i = 0; i < sh; i++) fb[yy * W + x + i] = WH;
    }
}
static void faceF91(void)
{
    fitNative = 2;
    clear(WH);
    const char *dn = DOW[dow];
    f91Letter(45, 8, 10, 14, 2, dn[0]);                  // the day, a little left of the middle
    f91Letter(58, 8, 10, 14, 2, dn[1]);
    if (day >= 10) digit7(97, 8, 11, 14, 2, day / 10, K, -1);   // the date, over the seconds
    digit7(111, 8, 11, 14, 2, day % 10, K, -1);
    f91Slant(40, 8, 90, 14, 2);
    int h = hour12(hh);
    if (!h24) { if (hh >= 12) text(7, 18, "PM", K, 1); }
    else text(5, 18, "24H", K, 1);
    if (h >= 10 || h24) digit7(8, 30, 16, 34, 4, h / 10, K, -1);
    digit7(26, 30, 16, 34, 4, h % 10, K, -1);
    fill(47, 38, 3, 3, K); fill(46, 53, 3, 3, K);        // the colon
    digit7(54, 30, 16, 34, 4, mm / 10, K, -1);
    digit7(74, 30, 16, 34, 4, mm % 10, K, -1);
    if (secOn())
    {
        digit7(96, 39, 12, 25, 3, ss / 10, K, -1);       // small seconds
        digit7(110, 39, 12, 25, 3, ss % 10, K, -1);
    }
    f91Slant(6, 30, 120, 34, 3);
}

// ---------------------------------------------------------------- fitting the case window
// The panel sits a little to the right in the case: the window shows panel columns 2 .. 132 and
// rows 1 .. 71. Faces are drawn at 144 x 72 and then fitted into that window: the 13 spare columns
// (and 1 spare row) are taken out where two neighbouring columns are the same or nearly so (empty
// margins, gaps, the inside of thick strokes), so nothing important is lost. Where two columns
// that differ must share one, each pixel keeps the colour that is rarer on the screen (the ink, not
// the background), so thin lines and dots survive. The choice sticks from frame to frame unless it starts to cost
// detail, so nothing jitters. Faces that set fitNative are already laid out for the window and
// are only moved into place.
enum { VX0 = 2, VW = 131, VY0 = 1, VH = 71 };
static uint8_t fitPrevC[W], fitPrevR[H];
static void fitSelect(const int *cost0, int n, int need, uint8_t *prev, uint8_t *sel)
{
    int cost[W];
    for (int i = 0; i < n - 1; i++) cost[i] = cost0[i] * 4 + (prev[i] ? 0 : 1);
    for (int i = 0; i < n; i++) sel[i] = 0;
    for (int k = 0; k < need; k++)
    {
        int best = -1;
        for (int i = 0; i < n - 1; i++)
            if (!sel[i] && !sel[i + 1] && !(i && sel[i - 1] == 2) && (best < 0 || cost[i] < cost[best])) best = i;
        if (best < 0) break;
        sel[best] = 2; sel[best + 1] = 1;                 // 2 = first of a merged pair
    }
    for (int i = 0; i < n; i++) prev[i] = sel[i] == 2;
}
static void fitPick(const uint8_t *src, int n, int other, int strideA, int strideB, int need, uint8_t *prev, uint8_t *sel)
{
    int cost[W];
    for (int i = 0; i < n - 1; i++)
    {
        int d = 0;
        for (int j = 0; j < other; j++) d += src[i * strideA + j * strideB] != src[(i + 1) * strideA + j * strideB];
        cost[i] = d;
    }
    fitSelect(cost, n, need, prev, sel);
}
static uint16_t fitCount[16];                             // how common each colour is in this frame
static uint8_t fitMix(const uint8_t *s, int a, int b)
{
    // two different pixels must share one: keep the colour that is rarer on this screen, which is
    // the ink (thin strokes, dots, text) rather than the background
    if (s[a] == s[b]) return s[a];
    return fitCount[s[a] & 15] <= fitCount[s[b] & 15] ? s[a] : s[b];
}
// Choosing which columns and rows to merge is most of the work, and it hardly changes while only
// the seconds tick: the choice is made again when the picture really changes (a new minute, a
// new face, an animation; w_tick sets fitAgain) or every 30 frames, and reused in between.
// 3.6: only what changed. The choice is kept as a map (each window column and row: which picture
// column / row it comes from, and whether it is merged with the next one). While the map stays
// the same, a new frame is compared with the last one 4 bytes at a time, and only the window
// columns made from changed picture columns are worked out again (dst keeps the rest), and
// only those go to the panel (fitDirty). A face with seconds changes ~20 columns a second, not 131.
static uint8_t selC[W], selR[H];
static int fitAgain = 1, fitAge;
static uint8_t fitPrevSrc[W * H] __attribute__((aligned(4))); // the picture dst was made from
static uint8_t cSrc[VW], cMrg[VW], rSrc[VH], rMrg[VH];       // the map
static uint8_t fitDirty[W];                                  // window (dst) columns that may have changed
static uint8_t fitChg[W];
static int fitOk, fitMode = -1, fitFull;
static uint8_t fitPx(const uint8_t *s, int oc, int oy)        // one window pixel from the picture, by the map
{
    int x = cSrc[oc], y = rSrc[oy], i = y * W + x;
    uint8_t a = cMrg[oc] ? fitMix(s, i, i + 1) : s[i];
    if (!rMrg[oy]) return a;
    uint8_t b = cMrg[oc] ? fitMix(s, i + W, i + W + 1) : s[i + W];
    return a == b ? a : fitCount[a & 15] <= fitCount[b & 15] ? a : b;
}
static uint8_t cfScratch[W * H];                             // your own faces: a turned or slanted piece is drawn here first
static uint8_t pickCostC[VW], pickCostR[VH];             // how many pixels each merge mixed when it was chosen
static int fitSoft;                                          // a new minute: choose again only if it costs detail
static int fitMergeCostC(const uint8_t *s, int oc)          // rows where the two merged columns differ
{
    int x = cSrc[oc], d = 0;
    for (int y = 0; y < H; y++) d += s[y * W + x] != s[y * W + x + 1];
    return d;
}
static int fitMergeCostR(const uint8_t *s, int oy)          // columns where the two merged rows differ (after the column merges)
{
    int y = rSrc[oy], d = 0;
    for (int oc = 0; oc < VW; oc++)
    {
        int i = y * W + cSrc[oc];
        uint8_t a = cMrg[oc] ? fitMix(s, i, i + 1) : s[i], b = cMrg[oc] ? fitMix(s, i + W, i + W + 1) : s[i + W];
        d += a != b;
    }
    return d;
}
static void fitColumn(const uint8_t *src, uint8_t *dst, int oc)
{
    for (int oy = 0; oy < VH; oy++) dst[(VY0 + oy) * W + VX0 + oc] = fitPx(src, oc, oy);
}
static void fitScreen(const uint8_t *src, uint8_t *dst)
{
    int soft = fitSoft || ++fitAge >= 30, pick = fitAgain, full = !fitOk || fitMode != fitNative;
    fitSoft = 0;
    if (fitNative == 2 && !full) pick = soft = 0;         // laid out for the window: the map never changes
    if (!pick && soft && !full)                           // a new minute: choose again only if a merge now costs detail
    {
        fitAge = 0;
        for (int oc = 0; oc < VW && !pick; oc++)
            if (cMrg[oc] && fitMergeCostC(src, oc) > pickCostC[oc]) pick = 1;
        for (int oy = 0; oy < VH && !pick; oy++)
            if (rMrg[oy] && fitMergeCostR(src, oy) > pickCostR[oy]) pick = 1;
    }
    if (pick)
    {
        fitAgain = 0; fitAge = 0;
        uint16_t was[16];
        for (int i = 0; i < 16; i++) { was[i] = fitCount[i]; fitCount[i] = 0; }
        for (int i = 0; i < W * H; i++) fitCount[src[i] & 15]++;
        uint8_t nc_[VW], nm_[VW], nr_[VH], nrm_[VH];
        int nc = 0, merges = 0;
        if (fitNative) for (int x = 0; x < VW; x++) { nc_[x] = (uint8_t) x; nm_[x] = 0; }
        else
        {
            fitPick(src, W, H, 1, W, W - VW, fitPrevC, selC);
            for (int x = 0; x < W && nc < VW; x++) { if (selC[x] == 1) continue; nc_[nc] = (uint8_t) x; nm_[nc] = selC[x] == 2; merges |= nm_[nc]; nc++; }
        }
        if (fitNative == 2) for (int y = 0; y < VH; y++) { nr_[y] = (uint8_t) y; nrm_[y] = 0; }
        else
        {
            int rc[H];                                     // rows: how much each pair differs once the columns are merged
            for (int y = 0; y < H - 1; y++)
            {
                int d = 0;
                for (int x = 0; x < VW; x++)
                {
                    int i = y * W + nc_[x];
                    uint8_t a = nm_[x] ? fitMix(src, i, i + 1) : src[i], b = nm_[x] ? fitMix(src, i + W, i + W + 1) : src[i + W];
                    d += a != b;
                }
                rc[y] = d;
            }
            fitSelect(rc, H, H - VH, fitPrevR, selR);
            int ny = 0;
            for (int y = 0; y < H && ny < VH; y++) { if (selR[y] == 1) continue; nr_[ny] = (uint8_t) y; nrm_[ny] = selR[y] == 2; merges |= nrm_[ny]; ny++; }
        }
        for (int x = 0; x < VW; x++) if (nc_[x] != cSrc[x] || nm_[x] != cMrg[x]) { full = 1; cSrc[x] = nc_[x]; cMrg[x] = nm_[x]; }
        for (int y = 0; y < VH; y++) if (nr_[y] != rSrc[y] || nrm_[y] != rMrg[y]) { full = 1; rSrc[y] = nr_[y]; rMrg[y] = nrm_[y]; }
        for (int x = 0; x < VW; x++) pickCostC[x] = cMrg[x] ? fitMergeCostC(src, x) : 0;
        for (int y = 0; y < VH; y++) pickCostR[y] = rMrg[y] ? fitMergeCostR(src, y) : 0;
        if (merges)                                    // merged pixels keep the rarer colour: redo them all only if which is rarer changed
            for (int i = 0; i < 16 && !full; i++)
                for (int j = i + 1; j < 16; j++)
                    if ((was[i] <= was[j]) != (fitCount[i] <= fitCount[j]) || (was[j] <= was[i]) != (fitCount[j] <= fitCount[i])) { full = 1; break; }
    }
    fitFull = full;
    if (full)
    {
        uint32_t *b = (uint32_t *) dst, *p = (uint32_t *) fitPrevSrc;
        const uint32_t *s = (const uint32_t *) src;
        for (int i = 0; i < W * H / 4; i++) { b[i] = 0; p[i] = s[i]; }       // K = 0 around the window
        for (int oc = 0; oc < VW; oc++) fitColumn(src, dst, oc);
        for (int x = 0; x < W; x++) fitDirty[x] = 1;
        fitOk = 1; fitMode = fitNative;
        return;
    }
    // the same map: what changed since the last frame, 4 bytes at a time
    for (int x = 0; x < W; x++) { fitChg[x] = 0; fitDirty[x] = 0; }
    const uint32_t *s = (const uint32_t *) src;
    uint32_t *p = (uint32_t *) fitPrevSrc;
    int any = 0;
    for (int i = 0; i < W * H / 4; i++)
    {
        uint32_t d = s[i] ^ p[i];
        if (!d) continue;
        p[i] = s[i];
        int x = (i % (W / 4)) * 4;
        if (d & 0xFFu) fitChg[x] = 1;
        if (d & 0xFF00u) fitChg[x + 1] = 1;
        if (d & 0xFF0000u) fitChg[x + 2] = 1;
        if (d & 0xFF000000u) fitChg[x + 3] = 1;
        any = 1;
    }
    if (!any) return;
    for (int oc = 0; oc < VW; oc++)
    {
        int x = cSrc[oc];
        if (!fitChg[x] && !(cMrg[oc] && fitChg[x + 1])) continue;
        fitColumn(src, dst, oc);
        fitDirty[VX0 + oc] = 1;
    }
}
// ---------------------------------------------------------------- API
#ifdef __wasm__
#define EXPORT(n) __attribute__((export_name(#n)))
#else
#define EXPORT(n)
#endif
#include "pulse_ui.c"
#include "custom.c"                                    // your own faces, sent from Pulse (3.3)
#include "tools38.c"                                   // 3.8: stopwatch, timers, alarms, games, the data bank
#include "faces39.c"                                   // 3.9: the art faces
#ifndef ART39_GEN
#include "chess39.c"                                   // 3.9: CHESS, the 3D game
#endif
// The tab (unread, link) drawn into the fitted window. 3.6: it is only drawn again when it changes
// or the face under it changed; then the columns it covered are worked out again from the picture first.
static uint32_t ovSig = 0xFFFFFFFFu;
static int ovWas0 = W, ovWas1 = -1;
static void overlay(uint8_t *dst)
{
    int mins = 0, ti = tmTab(&mins);                      // 3.8: a running timer's tab (its minutes left)
    int present = !(scr || noteOn || face == PULSE_FACE || face == F_GAMES || face == F_DATA) && (notes.count || link_ || ti >= 0);
    uint32_t sig = present ? 1u | (uint32_t) (notes.count > 9 ? 9 : notes.count) << 1 | (uint32_t) link_ << 6 | (uint32_t) tabTop() << 8 | (uint32_t) tabDark() << 9
                             | (uint32_t) (ti + 1) << 10 | (uint32_t) (mins > 1023 ? 1023 : mins) << 12 : 0u;
    int under = 0;
    if (fitFull) { ovWas0 = W; ovWas1 = -1; ovSig = 0xFFFFFFFFu; }
    for (int x = ovWas0; x <= ovWas1; x++) if (fitDirty[x]) under = 1;
    if (sig == ovSig && !under) return;
    for (int x = ovWas0; x <= ovWas1; x++)            // take the old tab away
    {
        if (x >= VX0 && x < VX0 + VW) fitColumn(fitPrevSrc, dst, x - VX0);
        fitDirty[x] = 1;
    }
    ovSig = sig; ovWas0 = W; ovWas1 = -1;
    if (!present) return;
    tgt = dst; ox = VX0; oy = VY0;
    ovX0 = W; ovX1 = -1;
    tabOverlay();
    tgt = fb; ox = oy = 0;
    ovWas0 = ovX0; ovWas1 = ovX1;
    for (int x = ovX0; x <= ovX1; x++) fitDirty[x] = 1;
}
#ifdef OLLEE_FW
EXPORT(w_fb) uint8_t *w_fb(void) { return fb; }           // the firmware fits fb itself (w_fit) before sending it
// fit what is in fb into the case window; allowNative = 0 for the firmware's own screens (set time)
EXPORT(w_fit) void w_fit(uint8_t *dst, int allowNative)
{
    int keep = fitNative;
    if (!allowNative) fitNative = 0;
    fitScreen(fb, dst);
    fitNative = keep;
    if (allowNative) overlay(dst);
    else { ovSig = 0xFFFFFFFFu; ovWas0 = W; ovWas1 = -1; }
}
EXPORT(w_fitDirty) const uint8_t *w_fitDirty(void) { return fitDirty; }   // the window columns that may have changed
#else
static uint8_t outfb[W * H] __attribute__((aligned(4)));
EXPORT(w_fb) uint8_t *w_fb(void) { return outfb; }        // what the case window shows
// the browser emulator talks to the watch like the phone does: write a command into w_cmdBuf
static uint8_t cmdBuf[1600];
static char cmdReply[64];
EXPORT(w_cmdBuf) uint8_t *w_cmdBuf(void) { return cmdBuf; }
EXPORT(w_cmd) const char *w_cmd(int n) { cmdReply[0] = 0; if (n > 0 && !ui_cmd(cmdBuf, n, cmdReply)) { cmdReply[0] = '?'; cmdReply[1] = 0; } return cmdReply; }
#endif
// Pulse: the link state, events for the phone, LED requests, the app screens
EXPORT(w_link) void w_link(int s) { link_ = s; }
EXPORT(w_event) const char *w_event(void)                 // the next event for the phone, or 0
{
    static char out[12];
    if (!evN) return 0;
    for (int k = 0; k < 12; k++) out[k] = evq[0][k];
    for (int i = 1; i < evN; i++) for (int k = 0; k < 12; k++) evq[i - 1][k] = evq[i][k];
    evN--;
    return out;
}
EXPORT(w_blink) int w_blink(void) { int b = blinkReq; blinkReq = 0; return b; }   // ms of LED blink wanted
EXPORT(w_uiUp) int w_uiUp(void) { return scr != S_NONE; }
// does the picture change every second right now? If not, the firmware only draws on a new minute
// (or a press, or news from the phone): most faces show hours and minutes only.
EXPORT(w_everySecond) int w_everySecond(void)
{
    if (scr == S_CHESS && !noteOn && toastT <= 0 && !uiDirty) return chessAnimating();   // 3.9: the chess game: only while the camera moves
    if ((noteOn && noteSlide < 3) || toastT > 0 || animKind != AN_NONE || uiDirty) return 1;
    // 3.9: a notification at rest, a menu, a list, the QR wallet, a timer gone off don't change
    // by themselves (news from the phone sets uiDirty): drawn on a press, not every second. Their time-outs, and the
    // notification's 20 s, are counted in w_second (uiSecond), which runs in the watch's once-a-second wake anyway.
    if (noteOn) return 0;
    if (scr) return scr == S_MUSIC || scr == S_AI || scr == S_NAV;   // these move: the record, a sliding title, the listening bars
    if (editOn) return 0;
    switch (face)
    {
    case F_STOP: return tt.swOn && (secOn() || tS < splitUntil);       // 3.8: a running stopwatch, while you look
    case F_TIMER: { TTimer *T = &tt.t[tt.tSel]; return T->st == 1 && (secOn() || tmLeft(tt.tSel) < 62); }
    case F_TICMINT: case F_TICRED: case F_TICGLOBE: return secOn();   // resting: the minutes in the tiles
    case F_CLASSIC: case F_ANALOG: case F_GLYPHS: case F_F91: return secOn();
    case F_VECTOR: case F_CAMCORDER: case F_CRT: case F_ATELIER: return secOn();   // 3.9: seconds only while you look
    case F_PULSE: return muSt == 2;                           // the record turns while it plays
    default: return face >= CF_ID0 ? secOn() && cfEverySecond(face - CF_ID0) : 0;
    }
}
EXPORT(w_uiDirty) int w_uiDirty(void) { return uiDirty; }   // the phone changed something since the last frame
EXPORT(w_uiLight) int w_uiLight(void) { return scr != S_NONE && scr != S_NAV && scr != S_QR && !noteOn; }   // LIGHT is a button here
EXPORT(w_uiBack) void w_uiBack(void) { if (!noteOn) scr = S_NONE; }
EXPORT(w_uiCmd) int w_uiCmd(const uint8_t *b, int n, char *r) { return ui_cmd(b, n, r); }

EXPORT(w_face) int w_face(void) { return face; }
EXPORT(w_anim) int w_anim(void) { return animKind != AN_NONE || (scr == S_CHESS && chessAnimating()); }       // 1 while a short animation runs
// how many animation frames the next w_tick should advance: the firmware passes the real time
// since the last frame, so animations keep their speed even when a frame takes longer than 50 ms
EXPORT(w_step) void w_step(int ms) { int k = (ms + 25) / 50; animStep = k < 1 ? 1 : k > 3 ? 3 : k; }
EXPORT(w_set24) void w_set24(int on) { h24 = on; }
EXPORT(w_secAlways) void w_secAlways(int on) { secAlways = on; }
EXPORT(w_getSecAlways) int w_getSecAlways(void) { return secAlways; }
EXPORT(w_getLively) int w_getLively(void) { return livelyT; }
EXPORT(w_setLively) void w_setLively(int t) { livelyT = t; livelySec = 0; }   // the emulator's still pictures put it back
EXPORT(w_wake) void w_wake(void) { livelyT = TIC_LIVELY_S; livelySec = 0; }   // same as a button press for the lively window
EXPORT(w_noteOn) int w_noteOn(void) { return noteOn; }                  // the notification viewer is up
EXPORT(w_noteBusy) int w_noteBusy(void) { return noteOn && noteSlide < 3; }   // still dropping in
EXPORT(w_noteCount) int w_noteCount(void) { return (int) notes.count; }
EXPORT(w_noteTouch) void w_noteTouch(void) { if (noteOn) noteSecs = 20; }
EXPORT(w_setFace) void w_setFace(int f)                // from the phone: like MODE, straight to face f
{
    if (!faceOk(f) || f == face) return;
    editOn = 0;                                        // 3.8: no setting left open on a face that went
    livelyT = TIC_LIVELY_S; livelySec = 0;             // put on from the phone: you're looking
    for (int i = 0; i < W * H; i++) snap[i] = fb[i];
    ctCacheSc = -1; snapGames = 0; csSnapOk = 0;
    face = f; toastT = 8; toastMsg = faceName(face);
    if (face == F_CARDTIME) { ctCollect = 0; startAnim(AN_DEAL, ctFrames()); }
    else if (face == F_CHESS && chessIntroFrames()) startAnim(AN_CINE, chessIntroFrames());
    else if (face >= CF_ID0 && (cfTrig(face - CF_ID0) & 1)) cfPlay(face - CF_ID0);
    else startAnim(AN_SWITCH, 16);
}

EXPORT(w_restoreFace) void w_restoreFace(int f) { if (cfMoved && f >= 16 && f < 16 + CF_SLOTS) f += CF_ID0 - 16; if (faceOk(f)) face = f; }   /* at start-up, no animation */

EXPORT(w_button) int w_button(int b)     // 0 = L (LIGHT), 1 = C (MODE), 2 = A (ALARM); 1 = used
{
    livelyT = TIC_LIVELY_S; livelySec = 0;
    if (noteOn) { noteButton(b); return 1; }        // the notification viewer has the buttons
    if (uiButton(b)) return 1;                      // an app screen, or the PULSE face's menu
    toolsInit();
    if (!editOn && b != 1 && toolButton(b)) return 1;   // 3.8: 24HR (and LIGHT in the emulator) on the time tools, games, data bank
    if (b == 2 && notes.count > 0) { noteShow((int) notes.count - 1); noteSlide = 3; return 1; }   // unread: open them
    if (b == 1)
    {
        for (int i = 0; i < W * H; i++) snap[i] = fb[i];        // the face we leave, for the push
        ctCacheSc = -1; snapGames = 0; csSnapOk = 0;
        face = faceNext(face); toastT = 8; toastMsg = faceName(face);
        if (face == F_CARDTIME) { ctCollect = 0; startAnim(AN_DEAL, ctFrames()); }   // Card Time: the cards are dealt in
        else if (face == F_CHESS && chessIntroFrames()) startAnim(AN_CINE, chessIntroFrames());         // 3.9: CHESS: the camera comes down into the scene
        else if (face >= CF_ID0 && (cfTrig(face - CF_ID0) & 1)) cfPlay(face - CF_ID0);   // your face's own entrance
        else startAnim(AN_SWITCH, 16);                          // others: a digital-rain swipe
        return 1;
    }
#ifndef OLLEE_FW
    if (b == 0) { h24 = !h24; toastT = 6; toastMsg = h24 ? "24 HOUR" : "12 HOUR"; return 1; }
#endif
    return 0;
}

EXPORT(w_tick) void w_tick(int h, int m, int s, int wd, int d, int mo, int y, int milli)
{
    {
        static int fFace = -1, fMin = -1, fScr = -1, fHour = -1;
        int newMin = m != fMin && !(face == F_CARDTIME && h == fHour);   // 3.6: Card Time's cards stay all hour: only the tab changes
        if (face != fFace || scr != fScr || (animKind != AN_NONE && animKind != AN_TAB) || noteOn) fitAgain = 1;   // the tab dropping in: only the tab moves
        else if (newMin) fitSoft = 1;                     // 3.6: a new minute: choose again only if a merge would lose detail
        fFace = face; fMin = m; fScr = scr; fHour = h;
    }
    fitNative = 0; uiDirty = 0;
    hh = h; mm = m; ss = s; dow = wd; day = d; mon = mo; yr = y; ms = milli;
    {   // 3.6: the lively window counts real seconds (faces drawn once a minute used to keep it an hour)
        uint32_t nowS = (((uint32_t) (y - 2000) * 12u + (uint32_t) mo) * 31u + (uint32_t) d) * 86400u + (uint32_t) (h * 3600 + m * 60 + s);
        if (livelySec && livelyT > 0) { uint32_t dd = nowS - livelySec; livelyT = dd >= (uint32_t) livelyT ? 0 : livelyT - (int) dd; }
        livelySec = nowS;
    }
    tick++;
    if (lastMin >= 0 && m != lastMin && animKind == AN_NONE)
    {
        oldH = lastHour; oldM = lastMin;
        if (face == F_GLYPHS && livelyT > 0) startAnim(AN_MINUTE, 8);
        else if (face == F_CARDTIME && h != lastHour) { ctOld = ctSceneOf(lastHour); ctCollect = 1; startAnim(AN_DEAL, ctFrames()); }
        else if (face == F_CARDTIME && livelyT > 0) startAnim(AN_TAB, 12);
        else if (face == F_CHESS && h != lastHour && livelyT > 0 && chessIntroFrames()) startAnim(AN_CINE, chessIntroFrames());   // a new position: the camera brings it in (only while you look)
        else if (face >= CF_ID0 && ((cfTrig(face - CF_ID0) & 2) || ((cfTrig(face - CF_ID0) & 4) && h != lastHour))) cfPlay(face - CF_ID0);
    }
    {
        uint32_t now = (((uint32_t) (y - 2000) * 12u + (uint32_t) mo) * 31u + (uint32_t) d) * 86400u + (uint32_t) (h * 3600 + m * 60 + s);
        if (uLastSec < 0) { uSec = now; uLastSec = s; }
        else if (now != uSec) { uSec = now; uiSecond(); uLastSec = s; }   // 3.8: the whole time, not the seconds digit (a screen drawn once a minute is always at :00)
    }
#ifndef OLLEE_FW
    toolsInit();                                          // the emulator: the time tools run from here (the firmware: w_second)
    tS = epochOf(y, mo + 1, d, h, m, s); tMs = milli;
    ttDue(h, m, wd);
#endif
    if (face >= F_TICMINT && face <= F_TICGLOBE && s != fLastSec && fLastSec >= 0 && animKind == AN_NONE && livelyT > 0) startAnim(AN_SEC, 8);
    fLastSec = s;
    if (oldH < 0) { oldH = h; oldM = m; }
    lastMin = m; lastHour = h;
    if (scr) { fitNative = 2; uiDraw(); animKind = AN_NONE; }
    else if (face >= CF_ID0) faceCustom(face - CF_ID0);
    else switch (face)
    {
        case F_CLASSIC: faceClassic(); break;
        case F_BOLD: faceNight(); break;
        case F_TIMELINE: facePixel(); break;
        case F_ANALOG: faceAnalog(); break;
        case F_INFO: faceStatus(); break;
        case F_CARDTIME: faceCardTime(); break;
        case F_TICMINT: faceTicMint(); break;
        case F_TICRED: faceTicRed(); break;
        case F_TICGLOBE: faceTicGlobe(); break;
        case F_GLYPHS: faceGlyphs(); break;
        case F_F91: faceF91(); break;
        case F_STOP: faceStop(); break;
        case F_TIMER: faceTimer(); break;
        case F_ALARM: faceAlarm(); break;
        case F_GAMES: faceGames(); break;
        case F_DATA: faceData(); break;
        case F_VECTOR: faceVector(); break;
        case F_CAMCORDER: faceCamcorder(); break;
        case F_DRIVE: faceDrive(); break;
        case F_DISC: faceDisc(); break;
        case F_DESK: faceDesk(); break;
        case F_OFFLINE: faceOffline(); break;
        case F_CRT: faceCRT(); break;
#ifndef ART39_GEN
        case F_ATELIER: faceAtelier(); break;
        case F_LUCKY: faceLucky(); break;
        case F_MOON: faceMoon(); break;
        case F_SKY: faceSky(); break;
        case F_BLOOM: faceBloom(); break;
        case F_STAMP: faceStamp(); break;
        case F_CHESS: faceChess(); break;
#endif
        default: facePulse(); break;
    }
    if (animKind == AN_SWITCH)             // digital rain: streams of glyphs fall and leave the new face behind
    {
        enum { CW = 6, TRAIL = 6 };                       // glyph cell size, trail length in cells
        for (int col = 0; col < W / CW; col++)
        {
            uint32_t r = hash32((uint32_t) col * 2654435761u + 77u);
            int delay = (int) (r % 5), speed = 10 + (int) ((r >> 8) % 6);   // each stream starts and falls differently
            int head = (animF - delay) * speed;             // y of the bright leading glyph
            int x0 = col * CW;
            for (int y = 0; y < H; y++)
            {
                int cellTop = head - TRAIL * CW;            // above the trail: the new face is already there
                for (int x = x0; x < x0 + CW; x++)
                {
                    int i = y * W + x;
                    if (y > head + CW - 1) fb[i] = snap[i];  // not reached yet: still the old face
                    else if (y >= cellTop) fb[i] = K;        // the stream itself: black
                }
            }
            // glyphs in the stream, on a fixed grid so they tick down cell by cell like the film
            int hc = head >= 0 ? head / CW : -1;
            for (int c = hc - TRAIL; c <= hc; c++)
            {
                if (c < 0 || c * CW >= H) continue;
                uint32_t g = hash32((uint32_t) (col * 131 + c * 17) + (uint32_t) (animF / 2) * 7919u);
                int age = hc - c;                            // 0 = the head
                glyphDim = age >= TRAIL - 2;                 // the oldest glyphs fade out
                glyph(x0, c * CW, g, age == 0 ? WH : GR);
            }
            glyphDim = 0;
        }
    }
    if (animKind != AN_NONE && (animF += animStep) >= animN) animKind = AN_NONE;
    if (animKind == AN_NONE && face >= CF_ID0 && !scr && !noteOn && livelyT > 0 && (cfTrig(face - CF_ID0) & 16)) cfPlay(face - CF_ID0);   // loops while lively
    animStep = 1;
    if (toastT > 0)
    {
        const char *t = toastMsg;
        int w = textw(t, 1) + 10, ty = 1, cw = fitNative == 2 ? 131 : W;
        rrect((cw - w) / 2 - 1, ty - 1, w + 2, 13, WH);
        rrect((cw - w) / 2, ty, w, 11, K);
        text((cw - w) / 2 + 5, ty + 2, t, WH, 1);
        if (animKind == AN_NONE || (animF & 3) == 0) toastT--;
    }
    if (noteOn && (int) notes.count > noteCur)
    {
        if (noteSecs <= 0) noteOn = 0;                  // hidden, still unread (3.9: counted in uiSecond)
        else
        {
            animKind = AN_NONE;
            fitNative = 2;                       // laid out for the window
            noteDraw2();
            if (noteSlide < 3) noteSlide++;
        }
    }
    else noteOn = 0;
    noteLastSec = s;
#ifndef OLLEE_FW
    fitScreen(fb, outfb);                        // what the case window shows
    overlay(outfb);
#endif
}
