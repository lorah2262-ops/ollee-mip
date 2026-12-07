// The 90s screens' pictures (3.9): everything that doesn't change, drawn with the watch's own
// drawing code; faces39.c draws the time, the date and the phone's lines on top.
//   gcc -O1 -DART39_GEN -I.. gen_a.c -o /tmp/gen_a -lm && /tmp/gen_a out
#include "../faces.c"
#include <stdio.h>
#include <math.h>
static void bgVector(void)
{
    clear(K);
    static const uint8_t L[10] = { 3, 6, 2, 5, 7, 1, 4, 6, 2, 5 };
    for (int i = 0; i < 10; i++) { fill(2 + i * 3, 2, 2, L[i], RD); fill(100 + i * 3, 2, 2, L[9 - i], RD); }
    rframe(33, 1, 65, 10, WH);
    rframe(1, 12, 80, 46, WH);
    clx0 = 2; cly0 = 13; clx1 = 79; cly1 = 56;
    int hz = 35;
    fill(2, hz, 78, 1, WH);
    static const int ys[7] = { 37, 39, 42, 45, 49, 53, 56 };
    for (int k = 0; k < 7; k++) fill(2, ys[k], 78, 1, k < 2 ? BL : WH);
    for (int i = -9; i <= 9; i++) lineC(41 + i * 2, hz, 41 + i * 14, 57, WH);
    circle(64, 28, 5, WH, 0); fill(58, 29, 13, 1, K); fill(58, 31, 13, 1, K);
    circle(11, 46, 2, WH, 0);
    rframe(83, 12, 47, 23, WH); tx(86, 14, "POWER", RD);
    rframe(83, 36, 47, 34, WH);
    tx(86, 38, "SYSTEM", RD); tx(86, 46, "INFO.", RD);
    rframe(1, 59, 80, 11, WH);
}
static void bgCam(void)
{
    for (int y = 0; y < 71; y++) { int lv = y < 36 ? 5 - y / 9 : 1 + (y - 36) / 12; dfill(0, y, 131, 1, K, BL, (y % 3 == 0) ? lv / 2 : lv); }
    for (int x = 0; x < 131; x += 1) if ((x * 37 + 11) % 7 < 2) px(x, 52 + (x % 3 == 0), x & 1 ? MG : CY);
    static const int C[4][2] = { { 3, 3 }, { 127, 3 }, { 3, 67 }, { 127, 67 } };
    for (int k = 0; k < 4; k++) { int x = C[k][0], y = C[k][1], sx = k & 1 ? -1 : 1, sy = k & 2 ? -1 : 1; for (int i = 0; i < 8; i++) { px(x + i * sx, y, WH); px(x, y + i * sy, WH); } }
    shadowText(9, 7, "PLAY", WH, 1, K);
    for (int i = 0; i < 4; i++) fill(35 + i, 7 + i, 1, 7 - 2 * i, WH);
    shadowText(103, 7, "SP", WH, 1, K);
    rframe(116, 7, 9, 6, WH); fill(125, 9, 1, 2, WH); fill(118, 9, 5, 2, WH);
}
static void bgDrive(void)
{
    for (int y = 0; y < 71; y++) dfill(0, y, 131, 1, K, BL, y < 20 ? 3 + y / 5 : y < 58 ? 6 : 9 - (y - 58) / 3);
    for (int y = 4; y < 20; y++) { int l = 36 - (y - 4), r = 95 + (y - 4); fill(l, y, r - l, 1, K); for (int x = l + 2; x < r - 2; x++) if (y > 5) dpx(x, y, K, (x - y) % 23 < 6 ? CY : BL, (x - y) % 23 < 6 ? 9 : 4); }
    fill(8, 17, 115, 4, K); fill(9, 17, 113, 1, WH); fill(8, 21, 6, 6, K); fill(117, 21, 6, 6, K);
    for (int x = 10; x < 121; x += 2) px(x, 18, BL);
    fill(13, 22, 105, 27, K); dfill(14, 22, 103, 1, K, BL, 8);
    for (int s = 0; s < 2; s++)
    {
        int x = s ? 86 : 16;
        fill(x, 29, 29, 12, RD);
        dfill(x + 4, 31, 21, 8, RD, YL, 7);
        dfill(x + 10, 33, 9, 4, YL, WH, 6);
        for (int y = 32; y < 41; y += 3) fill(x, y, 29, 1, K);
    }
    rrect(48, 30, 35, 13, WH); rframe(48, 30, 35, 13, K);
    circle(65, 25, 2, WH, 0);
    fill(9, 49, 113, 8, K); dfill(10, 49, 111, 1, K, CY, 6); dfill(10, 55, 111, 2, K, BL, 5);
    for (int y = 59; y < 71; y++) { int lv = 10 - (y - 59); if (lv < 1) lv = 1; dfill(18, y, 26, 1, (y & 1) ? BL : K, RD, lv); dfill(88, y, 26, 1, (y & 1) ? BL : K, RD, lv); }
}
static void bgDisc(void)
{
    clear(K);
    rframe(2, 2, 70, 67, WH); rframe(4, 4, 66, 63, CY);
    for (int y = 10; y < 62; y += 12) { fill(0, y, 3, 6, WH); }
    int cx = 37, cy = 35;
    static const uint8_t P[6] = { MG, CY, YL, WH, BL, RD };
    for (int y = -30; y <= 30; y++) for (int x = -30; x <= 30; x++)
    {
        float r = sqrtf((float) (x * x + y * y));
        if (r > 29.5f) continue;
        if (r < 10) { if (r > 8.5f) px(cx + x, cy + y, WH); else if (r > 6 && r < 7.2f) px(cx + x, cy + y, CY); else if (r < 3) px(cx + x, cy + y, K); else dpx(cx + x, cy + y, K, BL, 3); continue; }
        float a = atan2f((float) y, (float) x);
        float v = r * 0.28f + sinf(a * 2 + r * 0.18f) * 2.2f + sinf(a * 5) * 0.6f;
        int band = ((int) floorf(v) % 6 + 6) % 6;
        float f = v - floorf(v);
        dpx(cx + x, cy + y, P[band], P[(band + 1) % 6], (int) (f * 16));
        if (r > 28.5f) px(cx + x, cy + y, WH);
    }
    for (int i = 0; i < 9; i++) px(20 + i, 16 + i / 2, WH);
}
static void bgDesk(void)
{
    dfill(0, 0, 131, 71, CY, BL, 2);
    dfill(7, 3, 117, 55, WH, K, 4); bevel(7, 3, 117, 55, 1);
    fill(10, 6, 111, 9, BL); tx(13, 7, "CLOCK.EXE", WH);
    for (int b = 0; b < 2; b++) { int x = 103 + b * 9; dfill(x, 7, 8, 7, WH, K, 4); bevel(x, 7, 8, 7, 1); }
    fill(105, 12, 4, 1, K); for (int i = 0; i < 4; i++) { px(114 + i, 9 + i, K); px(117 - i, 9 + i, K); }
    fill(10, 17, 111, 38, WH); bevel(10, 17, 111, 38, 0);
    dfill(0, 61, 131, 10, WH, K, 4); fill(0, 61, 131, 1, WH);
    fill(2, 62, 33, 9, WH); bevel(2, 62, 33, 9, 1);
    for (int i = 0; i < 3; i++) fill(6 - i, 64 + i, 1 + 2 * i, 1, BL);
    for (int i = 0; i < 2; i++) fill(5 + i, 67 + i, 3 - 2 * i, 1, BL);
    tx(11, 63, "MENU", K);
    fill(84, 62, 45, 9, WH); bevel(84, 62, 45, 9, 0);
    fill(14, 51, 98, 6, WH); bevel(14, 51, 98, 6, 0);
}
static void bgOffline(void)
{
    clear(WH);
    static const char *const CLOUD[5] = { "....#####.....", "..##.....##...", ".#.........###", "#............#", "##############" };
    bmp(40, 12, CLOUD, 5, K); bmp(86, 24, CLOUD, 5, K);
    fill(0, 57, 131, 1, K);
    for (int i = 0; i < 18; i++) fill((i * 23) % 128, 60 + (i * 7) % 8, 2 + i % 3, 1, K);
    tx(56, 3, "HI", K);
}
static void bgCRT(void)
{
    clear(K);
    for (int y = 3; y < 68; y++) for (int x = 4; x < 127; x++)
    {
        float nx = (x - 65.5f) / 62.f, ny = (y - 35.5f) / 33.f;
        if (nx * nx * nx * nx + ny * ny * ny * ny > 1) continue;
        dpx(x, y, K, BL, (y & 1) ? 1 : 4);
    }
    for (int i = 0; i < 14; i++) dpx(14 + i, 7 + i / 3, BL, WH, 8);
    static const uint8_t BARS[7] = { WH, YL, CY, GR, MG, RD, BL };
    for (int i = 0; i < 7; i++) fill(16 + i * 14, 55, 14, 7, BARS[i]);
}
static void save1(const char *dir, const char *name)
{
    char p[256]; snprintf(p, sizeof p, "%s/%s.raw", dir, name);
    FILE *o = fopen(p, "wb"); for (int y = 0; y < 71; y++) fwrite(fb + y * W, 1, 131, o); fclose(o);
}
int main(int argc, char **argv)
{
    const char *d = argc > 1 ? argv[1] : "out";
    bgVector(); save1(d, "vector");
    bgCam(); save1(d, "cam");
    bgDrive(); save1(d, "drive");
    bgDisc(); save1(d, "disc");
    bgDesk(); save1(d, "desk");
    bgOffline(); save1(d, "offline");
    bgCRT(); save1(d, "crt");
    return 0;
}
