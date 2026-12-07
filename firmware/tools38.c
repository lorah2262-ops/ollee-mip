// ---------------------------------------------------------------- 3.8: time tools, games, data bank
// Included by faces.c after custom.c. Everything here is drawn for the case window (fitNative 2).
//
// Power: nothing here runs on its own. The watch already wakes once a second to flip the screen's
// polarity (the MIP needs it); main.c calls w_second() in that wake and it only compares a few
// numbers: a running timer's end, this minute against the alarms. The faces redraw once a minute
// like the others, every second only while a stopwatch or timer runs and you're looking (seconds
// on demand, as 3.6), and the games only when you press. No new wakeups, no radio.
//
// Faces (in the MODE order, like the F-91W's own modes):
//   STOPWATCH (ST)  24HR start / stop, LIGHT lap (SPL for 5 s) or, stopped, reset
//   TIMER (TR)      24HR start / pause, LIGHT reset (paused) or the next of 3 timers; hold MODE: set it
//   ALARM (AL)      24HR on / off, LIGHT the next of 4 alarms; hold MODE: set it
//   GAMES           LIGHT the next game, 24HR play (video poker, blackjack, hi-lo, golf solitaire)
//   DATA BANK       24HR the next entry, LIGHT the next letter
// Setting (hold MODE 3 s on TR or AL): 24HR +, LIGHT -, MODE the next field, the last one saves.
// A timer or alarm going off: its screen, the LED flashing in colour (timers green, alarms yellow)
// for up to a minute, and "!T|t|n" / "!T|a|n" to Pulse (which can ring the phone).
//
// Phone -> watch:  J t n hh mm ss name      timer n (0-2): length and name
//                  J a n h m days on label  alarm n (0-3): days bit 0 = Monday .. bit 6 = Sunday, 0 = once
//                  j t n / j a n            -> "j|t|n|len|name" / "j|a|n|h|m|days|on|label"
//                  Y total n title 1F value 1F line 1F line 1F tag   data bank entry n of total (0 = empty it)
// 'S' adds: own faces start at (32), the time settings' checksum (0 = never set), the data bank's.
#ifdef OLLEE_FW
#define NOINIT2 __attribute__((section(".noinit2")))     // after .noinit: the 3.7 stores keep their places
#else
#define NOINIT2
#endif
static uint32_t fnv1(const void *p, int n, uint32_t h) { const uint8_t *b = (const uint8_t *) p; for (int i = 0; i < n; i++) h = (h ^ b[i]) * 16777619u; return h; }
static int put_(char *r, const char *s) { int k = 0; while (s[k]) { r[k] = s[k]; k++; } r[k] = 0; return k ? k : 1; }
static char *putU(char *e, uint32_t v) { char t[12]; int n = 0; do t[n++] = (char) ('0' + v % 10); while (v /= 10); while (n) *e++ = t[--n]; *e = 0; return e; }
static void ncopy(char *d, const char *s, int cap) { int k = 0; for (; s[k] && k < cap - 1; k++) d[k] = s[k]; for (; k < cap; k++) d[k] = 0; }

// ---- the clock: seconds since 2000 with real month lengths (a timer may run past a month's end)
static uint32_t tS; static int tMs;
static uint32_t epochOf(int y, int mo, int d, int h, int m, int s)     // y full, mo 1..12
{
    static const uint16_t cum[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    int yy = y - 2000; if (yy < 0) yy = 0; if (mo < 1) mo = 1; if (mo > 12) mo = 12;
    uint32_t days = (uint32_t) (yy * 365 + (yy + 3) / 4 + cum[mo - 1] + d - 1 + (mo > 2 && (yy % 4) == 0));
    return days * 86400u + (uint32_t) (h * 3600 + m * 60 + s);
}

// ---- the time store (kept over a restart, checked like the notes)
#define TT_MAGIC 0x54543338u
typedef struct { char name[8]; uint32_t len, end, left; uint8_t st, pad[3]; } TTimer;   // st 0 ready, 1 running, 2 paused
typedef struct { uint8_t h, m, days, on; char label[8]; } TAlarm;
typedef struct
{
    uint32_t magic, sum;
    uint8_t fresh, tSel, aSel, swOn;                     // fresh: never set (Pulse sends its own then)
    uint32_t swS, swMs, swAcc, lapAt, lapN, lap[3];
    uint32_t snoozeAt, lastAlMin; int32_t snoozeIdx;
    TTimer t[3]; TAlarm a[4];
} TimeStore;
NOINIT2 TimeStore tt;
static void ttSeal(void) { tt.magic = TT_MAGIC; tt.sum = fnv1(&tt.fresh, (int) sizeof tt - 8, 2166136261u); }
static void ttDefaults(void)
{
    uint8_t *p = (uint8_t *) &tt;
    for (unsigned i = 0; i < sizeof tt; i++) p[i] = 0;
    static const uint16_t L[3] = { 300, 600, 1800 };
    for (int i = 0; i < 3; i++) { ncopy(tt.t[i].name, "TIMER", 8); tt.t[i].len = tt.t[i].left = L[i]; }
    for (int i = 0; i < 4; i++) { tt.a[i].h = 7; tt.a[i].days = 0x1F; }
    tt.fresh = 1; tt.snoozeIdx = -1;
    ttSeal();
}
static void ttCheck(void)
{
    if (tt.magic != TT_MAGIC || tt.sum != fnv1(&tt.fresh, (int) sizeof tt - 8, 2166136261u)) { ttDefaults(); return; }
    if (tt.tSel > 2) tt.tSel = 0;
    if (tt.aSel > 3) tt.aSel = 0;
    for (int i = 0; i < 3; i++) { tt.t[i].name[7] = 0; if (tt.t[i].st > 2) tt.t[i].st = 0; }
    for (int i = 0; i < 4; i++) { tt.a[i].label[7] = 0; if (tt.a[i].h > 23) tt.a[i].h = 0; if (tt.a[i].m > 59) tt.a[i].m = 0; }
    if (tt.snoozeIdx > 3) tt.snoozeIdx = -1;
    ttSeal();
}
static uint32_t ttCfgSum(void)                          // what Pulse compares: names, lengths, alarms
{
    if (tt.fresh) return 0;
    uint32_t h = 2166136261u;
    for (int i = 0; i < 3; i++)
    {
        uint8_t l[4] = { (uint8_t) tt.t[i].len, (uint8_t) (tt.t[i].len >> 8), (uint8_t) (tt.t[i].len >> 16), (uint8_t) (tt.t[i].len >> 24) };
        h = fnv1(tt.t[i].name, 8, h); h = fnv1(l, 4, h);
    }
    for (int i = 0; i < 4; i++) h = fnv1(&tt.a[i], 12, h);
    return (h & 0x7FFFFFFFu) | 1u;
}

// ---- stopwatch
#define SW_MAX 359999990u                                // 99:59:59.99
static uint32_t splitUntil, splitVal;
static uint32_t swElapsed(void)
{
    uint32_t e = tt.swAcc;
    if (tt.swOn) { int32_t d = (int32_t) (tS - tt.swS) * 1000 + tMs - (int32_t) tt.swMs; if (d > 0) e += (uint32_t) d; }
    return e > SW_MAX ? SW_MAX : e;
}
static void swToggle(void)
{
    if (tt.swOn) { tt.swAcc = swElapsed(); tt.swOn = 0; splitUntil = 0; }
    else if (tt.swAcc < SW_MAX) { tt.swS = tS; tt.swMs = (uint32_t) tMs; tt.swOn = 1; }
    ttSeal();
}
static void swLap(void)
{
    if (tt.swOn)
    {
        uint32_t e = swElapsed();
        tt.lap[2] = tt.lap[1]; tt.lap[1] = tt.lap[0]; tt.lap[0] = e - tt.lapAt; tt.lapAt = e; tt.lapN++;
        splitUntil = tS + 5; splitVal = e;
    }
    else { tt.swAcc = 0; tt.lapAt = 0; tt.lapN = 0; tt.lap[0] = tt.lap[1] = tt.lap[2] = 0; splitUntil = 0; }
    ttSeal();
}

// ---- timers
static uint32_t tmLeft(int i)
{
    TTimer *T = &tt.t[i];
    if (T->st == 1) return T->end > tS ? T->end - tS : 0;
    return T->st == 2 ? T->left : T->len;
}
static void tmToggle(int i)
{
    TTimer *T = &tt.t[i];
    if (T->st == 1) { T->left = tmLeft(i); T->st = 2; }
    else if (T->st == 2) { if (T->left) { T->end = tS + T->left; T->st = 1; } }
    else if (T->len) { T->end = tS + T->len; T->st = 1; }
    ttSeal();
}
static void tmReset(int i) { tt.t[i].st = 0; tt.t[i].left = tt.t[i].len; ttSeal(); }

// ---- going off
static int alKind, alIdx; static uint32_t alAt;
static int blinkCol = 7;
static int editOn;
static void alertStart(int kind, int i)
{
    alKind = kind; alIdx = i; alAt = tS;
    scr = S_ALERT; scrIdle = 0; noteOn = 0; editOn = 0; uiDirty = 1;
    livelyT = TIC_LIVELY_S; livelySec = 0;
    char e[8] = { '!', 'T', '|', kind == 1 ? 't' : 'a', '|', (char) ('0' + i), 0, 0 };
    if (link_ == 2) ev(e);                               // Pulse can ring the phone (only now: never hours later)
}
static int ttDue(int h, int m, int wd)                  // once a second; 1 = the screen changed
{
    int r = 0;
    for (int i = 0; i < 3; i++)
        if (tt.t[i].st == 1 && tS >= tt.t[i].end) { tt.t[i].st = 0; tt.t[i].left = tt.t[i].len; ttSeal(); alertStart(1, i); r = 1; }
    if (tt.snoozeIdx >= 0 && tS >= tt.snoozeAt) { int i = (int) tt.snoozeIdx; tt.snoozeIdx = -1; ttSeal(); alertStart(2, i); r = 1; }
    uint32_t mn = tS / 60u;
    if (mn != tt.lastAlMin)                              // a new minute: this minute's alarms
    {
        tt.lastAlMin = mn;
        int bit = wd == 0 ? 6 : wd - 1;
        for (int i = 0; i < 4; i++)
        {
            TAlarm *A = &tt.a[i];
            if (A->on && A->h == h && A->m == m && (!A->days || (A->days >> bit & 1)))
            {
                if (!A->days) A->on = 0;                 // once: done
                alertStart(2, i); r = 1;
                break;
            }
        }
        ttSeal();
    }
    if (scr == S_ALERT)
    {
        uint32_t el = tS - alAt;
        if (el >= 60) { scr = S_NONE; r = 1; }           // a minute: enough
        else if (el % 4 == 0) { blinkReq = 1400; blinkCol = alKind == 1 ? GR : YL; }
    }
    return r;
}
static void drawAlert(void)
{
    if (alKind == 1)
    {
        win(RD);
        char nm[9]; cut(nm, tt.t[alIdx].name, 8);
        textC(65, 5, nm, WH, 2);
        textC(65, 23, "DONE", WH, 3);
        uint32_t L = tt.t[alIdx].len; char b[12], *p = b;
        if (L >= 3600) { p = itoa_(p, (int) (L / 3600)); *p++ = ':'; num2(p, (int) (L / 60 % 60)); p += 2; *p++ = ':'; num2(p, (int) (L % 60)); }
        else mmss(b, (int) L);
        cut(b + slen(b), " TIMER", 7); textC(65, 49, b, YL, 1);
        hintL("+1 MIN", K, WH); hintR("STOP", WH, RD);
    }
    else
    {
        win(K);
        static const char *const BELL[8] = { "....#....", "..#####..", ".#######.", ".#######.", ".#######.", ".#######.", "#########", "...###..." };
        bmp(3, 3, BELL, 8, YL); tx(15, 4, "ALARM", YL);
        TAlarm *A = &tt.a[alIdx];
        int hr = hour12(A->h);
        if (hr >= 10 || h24) digit7(26, 16, 14, 26, 3, hr / 10, WH, -1);
        digit7(44, 16, 14, 26, 3, hr % 10, WH, -1);
        fill(62, 23, 3, 3, WH); fill(62, 34, 3, 3, WH);
        digit7(68, 16, 14, 26, 3, A->m / 10, WH, -1);
        digit7(86, 16, 14, 26, 3, A->m % 10, WH, -1);
        if (!h24) tx(105, 35, A->h >= 12 ? "PM" : "AM", WH);
        char lb[9]; cut(lb, A->label, 8);
        textC(65, 48, lb[0] ? lb : "WAKE UP", YL, 1);
        hintL("SNOOZE", WH, K); hintR("STOP", RD, WH);
    }
}
static void alertButton(int b)                           // MODE: again in a while; anything else: stop
{
    if (b == 1)
    {
        if (alKind == 1) { TTimer *T = &tt.t[alIdx]; T->end = tS + 60; T->st = 1; cut(uToast, "1 MORE MINUTE", 20); }
        else { tt.snoozeIdx = alIdx; tt.snoozeAt = tS + 300; cut(uToast, "SNOOZE 5 MIN", 20); }
        toastMsg = uToast; toastT = 6;
        ttSeal();
    }
    scr = S_NONE;
}

// ---- drawing the F-91W style faces
static void dash7(int x, int y, int w, int h, int t) { f91Bar(x + 1, y + h / 2 - t / 2, w - 2, t, 1); }
static void bigPair(int x, int v, int show)              // two big digits at x (the F-91W's 16 x 34)
{
    if (show) { digit7(x, 30, 16, 34, 4, v / 10, K, -1); digit7(x + 18, 30, 16, 34, 4, v % 10, K, -1); }
    else { dash7(x, 30, 16, 34, 4); dash7(x + 18, 30, 16, 34, 4); }
}
static void bigTime(int a, int b, int showB, int leadA)  // a:b in the big digits, colon between
{
    if (a >= 10 || leadA) digit7(8, 30, 16, 34, 4, a / 10, K, -1);
    digit7(26, 30, 16, 34, 4, a % 10, K, -1);
    fill(47, 38, 3, 3, K); fill(46, 53, 3, 3, K);
    if (showB) bigPair(54, b, 1); else bigPair(54, 0, 0);
}
static void smallPair(int v) { digit7(96, 39, 12, 25, 3, v / 10, K, -1); digit7(110, 39, 12, 25, 3, v % 10, K, -1); }
static void modeLetters(char a, char b)
{
    f91Letter(45, 8, 10, 14, 2, a);
    f91Letter(58, 8, 10, 14, 2, b);
}
static void topNum(int v) { if (v >= 10) digit7(97, 8, 11, 14, 2, v / 10 % 10, K, -1); digit7(111, 8, 11, 14, 2, v % 10, K, -1); }
static void faceStop(void)
{
    fitNative = 2;
    clear(WH);
    modeLetters('S', 'T');
    if (tt.lapN) { topNum((int) (tt.lapN > 99 ? 99 : tt.lapN)); text(76, 12, "LAP", K, 1); }
    f91Slant(40, 8, 90, 14, 2);
    int split = tS < splitUntil && tt.swOn;
    uint32_t e = split ? splitVal : swElapsed();
    if (tt.swOn) text(5, 18, split ? "SPL" : "RUN", K, 1);
    int hs = (int) (e / 3600000u), mn = (int) (e / 60000u % 60), sc = (int) (e / 1000u % 60), cs = (int) (e / 10u % 100);
    int still = !tt.swOn || split, live = still || secOn();
    if (hs) { bigTime(hs, mn, 1, 0); if (live) smallPair(sc); }
    else { bigTime(mn, sc, live, 1); if (still) smallPair(cs); }
    f91Slant(6, 30, 120, 34, 3);
}
static int editF, editV[3];
static void underline(int f)                             // the field being set
{
    static const int X[3][2] = { { 8, 34 }, { 54, 34 }, { 96, 26 } };
    fill(X[f][0], 66, X[f][1], 3, RD);
}
static void faceTimer(void)
{
    fitNative = 2;
    clear(WH);
    TTimer *T = &tt.t[tt.tSel];
    modeLetters('T', 'R');
    topNum(tt.tSel + 1);
    if (editOn) text(76, 12, "SET", RD, 1);
    else if (T->st == 1) text(76, 12, "RUN", K, 1);
    else if (T->st == 2) text(76, 12, "PAUSE", K, 1);
    f91Slant(40, 8, 90, 14, 2);
    char nm[7]; cut(nm, T->name, 6); text(5, 18, nm, K, 1);
    uint32_t L = editOn ? (uint32_t) (editV[0] * 3600 + editV[1] * 60 + editV[2]) : tmLeft(tt.tSel);
    int hs = (int) (L / 3600), mn = (int) (L / 60 % 60), sc = (int) (L % 60);
    int live = T->st != 1 || secOn() || L < 60 || editOn;
    if (hs || editOn) { bigTime(hs, mn, 1, 1); if (live) smallPair(sc); }
    else bigTime(mn, sc, live, 1);
    f91Slant(6, 30, 120, 34, 3);
    if (editOn) underline(editF);
    else if (T->len)                                     // what's left, as 10 segments
    {
        int k = (int) ((L * 10 + T->len - 1) / T->len); if (k > 10) k = 10;
        for (int i = 0; i < 10; i++) fill(96 + i * 3, 67, 2, 3, i < k ? K : CY);
    }
}
static const uint8_t DAYP[4] = { 0x7F, 0x1F, 0x60, 0 };
static const char *const DAYN[4] = { "DAILY", "MO-FR", "SA-SU", "ONCE" };
static void faceAlarm(void)
{
    fitNative = 2;
    clear(WH);
    TAlarm *A = &tt.a[tt.aSel];
    f91Letter(45, 8, 10, 14, 2, 'A'); f91Letter(58, 8, 10, 14, 2, 'L');
    topNum(tt.aSel + 1);
    int h = editOn ? editV[0] : A->h, m = editOn ? editV[1] : A->m;
    if (editOn) text(76, 12, "SET", RD, 1);
    else if (!h24) text(76, 12, h >= 12 ? "PM" : "AM", K, 1);
    f91Slant(40, 8, 90, 14, 2);
    text(5, 18, editOn ? "" : A->on ? "ON" : "OFF", K, 1);
    if (!editOn && tt.snoozeIdx == tt.aSel) text(24, 18, "SNZ", K, 1);
    int hr = editOn ? h : hour12(h);
    bigTime(hr, m, 1, h24 || editOn);
    f91Slant(6, 30, 120, 34, 3);
    char lb[7]; cut(lb, A->label, 6); text(93, 34, lb, K, 1);
    int days = editOn ? (editV[2] >= 0 ? DAYP[editV[2]] : A->days) : A->days;
    if (!days) text(93, 52, "ONCE", K, 1);
    else { const char *D = "MTWTFSS"; for (int i = 0; i < 7; i++) { char s[2] = { D[i], 0 }; text(89 + i * 6, 52, s, days >> i & 1 ? K : CY, 1); } }
    if (editOn) { if (editF < 2) underline(editF); else fill(89, 61, 42, 3, RD); }
}

// ---- setting a timer or an alarm on the watch (hold MODE 3 s on its face)
EXPORT(w_faceSet) int w_faceSet(void)
{
    if (scr || noteOn) return 0;
    if (face == F_TIMER)
    {
        uint32_t L = tt.t[tt.tSel].len;
        editV[0] = (int) (L / 3600); editV[1] = (int) (L / 60 % 60); editV[2] = (int) (L % 60);
    }
    else if (face == F_ALARM)
    {
        TAlarm *A = &tt.a[tt.aSel];
        editV[0] = A->h; editV[1] = A->m; editV[2] = -1;
        for (int i = 0; i < 4; i++) if (DAYP[i] == A->days) editV[2] = i;
    }
    else return 0;
    editOn = 1; editF = 0; uiDirty = 1;
    return 1;
}
EXPORT(w_editing) int w_editing(void) { return editOn; }
EXPORT(w_editBump) void w_editBump(int d)
{
    if (!editOn) return;
    int top = editF == 0 ? 24 : 60;
    if (face == F_ALARM && editF == 2) { editV[2] = editV[2] < 0 ? (d > 0 ? 0 : 3) : (editV[2] + d + 4) % 4; }
    else editV[editF] = (editV[editF] + d + top) % top;
    uiDirty = 1;
}
EXPORT(w_editDone) void w_editDone(void)
{
    if (!editOn) return;
    editOn = 0; uiDirty = 1;
    if (face == F_TIMER)
    {
        TTimer *T = &tt.t[tt.tSel];
        uint32_t L = (uint32_t) (editV[0] * 3600 + editV[1] * 60 + editV[2]);
        T->len = L ? L : 60;
        if (T->st == 0 || T->st == 2) { T->st = 0; T->left = T->len; }
    }
    else if (face == F_ALARM)
    {
        TAlarm *A = &tt.a[tt.aSel];
        A->h = (uint8_t) editV[0]; A->m = (uint8_t) editV[1];
        if (editV[2] >= 0) A->days = DAYP[editV[2]];
        A->on = 1;
        if (tt.snoozeIdx == tt.aSel) tt.snoozeIdx = -1;
    }
    tt.fresh = 0;
    ttSeal();
    cut(uToast, "SAVED", 20); toastMsg = uToast; toastT = 5;
}
EXPORT(w_editNext) void w_editNext(void) { if (editOn && ++editF >= 3) w_editDone(); else uiDirty = 1; }

// ---- the tab on other faces: a running timer and its minutes left
static int tmTab(int *mins)
{
    int best = -1; uint32_t bl = 0;
    if (face == F_TIMER) return -1;
    for (int i = 0; i < 3; i++) if (tt.t[i].st == 1) { uint32_t l = tmLeft(i); if (best < 0 || l < bl) { best = i; bl = l; } }
    if (best >= 0) *mins = (int) ((bl + 59) / 60);
    return best;
}
static const char *tmName(int i) { return tt.t[i].name; }

// ======================================================================== cards, Card Time style
// A card is drawn upright into cfScratch, then turned into the window (nearest pixel), so it costs
// only when a game screen is drawn: after a press, or once a minute.
static const char *const RK[13][10] = {
 {"...#...","..###..","..#.#..",".##.##.",".#...#.",".#####.","##...##","#.....#","#.....#","###.###"},
 {".#####.","##...##","#.....#","......#",".....##","...###.",".##....","##.....","#.....#","#######"},
 {".#####.","##...##",".....##","....##.","..###..","....##.",".....##","#.....#","##...##",".#####."},
 {"....##.","...###.","..#.##.",".#..##.","#...##.","#######","....##.","....##.","....##.","...####"},
 {"#######","#......","#......","######.",".....##","......#","......#","#.....#","##...##",".#####."},
 {"..####.",".##....","##.....","#......","######.","##...##","#.....#","#.....#","##...##",".#####."},
 {"#######","#....##",".....#.","....##.","....#..","...##..","...#...","..##...","..##...","..##..."},
 {".#####.","##...##","#.....#","##...##",".#####.","##...##","#.....#","#.....#","##...##",".#####."},
 {".#####.","##...##","#.....#","#.....#","##...##",".######","......#",".....##","....##.",".####.."},
 {".#..####.","##.##..##",".#.#....#",".#.#....#",".#.#....#",".#.#....#",".#.#....#",".#.#....#",".#.##..##","###.####."},
 {"..#####","....##.","....##.","....##.","....##.","....##.","....##.","#...##.","##.##..",".###..."},
 {".#####.","##...##","#.....#","#.....#","#.....#","#.....#","#...#.#","##...#.",".####.#","......#"},
 {"###.###",".#...#.",".#..#..",".#.#...",".##....",".#.#...",".#..#..",".#...#.",".#....#","###.###"},
};
static const char *const SPIP[4][7] = {
 {"...#...","..###..",".#####.","#######","#######",".#.#.#.","..###.."},
 {".##.##.","#######","#######",".#####.","..###..","...#...","......."},
 {"...#...","..###..",".#####.","#######",".#####.","..###..","...#..."},
 {"..###..","..###..","##.#.##","#######","##.#.##","...#...","..###.."},
};
#define CTR 0xFF
static int cbw, cbh;
static void cpx(int x, int y, int c) { if ((unsigned) x < (unsigned) cbw && (unsigned) y < (unsigned) cbh) cfScratch[y * cbw + x] = (uint8_t) c; }
static int scol(int s) { return s == 1 || s == 2 ? RD : K; }
static int pipIn(int dx, int dy, int s, int suit)        // in 1/16 px; s = the pip's height
{
    if (suit == 2) return iabs(dx) * 50 + iabs(dy) * 38 <= s * 19;
    if (suit == 3)
    {
        int rr = s * 21 / 100, a = dy + s * 22 / 100, b2 = dy + s * 2 / 100, o = s * 22 / 100;
        if (dx * dx + a * a <= rr * rr) return 1;
        if ((dx - o) * (dx - o) + b2 * b2 <= rr * rr || (dx + o) * (dx + o) + b2 * b2 <= rr * rr) return 1;
        return dy > 0 && dy < s / 2 && iabs(dx) * 100 < dy * 45 + 960;
    }
    int r = s * 10 / 42;
    if (suit == 0 && dy > s * 12 / 100) return dy < s / 2 && iabs(dx) * 10 < (dy - s * 12 / 100) * 7 + 128;
    int yy = suit == 0 ? -dy + s / 10 : dy, c = yy + s * 18 / 100;
    if ((dx - r) * (dx - r) + c * c <= r * r * 11 / 10 || (dx + r) * (dx + r) + c * c <= r * r * 11 / 10) return 1;
    int top = -s / 5, bot = s * 42 / 100;
    return yy >= top && yy <= bot && iabs(dx) * (bot - top) <= (bot - yy) * (2 * r + 5);
}
static void pip(int cx, int cy, int s, int suit, int flip)   // centre and size in 1/16 px
{
    for (int y = (cy - s) >> 4; y <= (cy + s) >> 4; y++)
        for (int x = (cx - s) >> 4; x <= (cx + s) >> 4; x++)
        {
            int dx = x * 16 + 8 - cx, dy = y * 16 + 8 - cy;
            if (flip) dy = -dy;
            if (pipIn(dx, dy, s, suit)) cpx(x, y, scol(suit));
        }
}
static void cglyph(const char *const *g, int n, int x, int y, int c, int flip)
{
    for (int j = 0; j < n; j++) for (int i = 0; g[j][i]; i++) if (g[j][i] == '#') { if (flip) cpx(cbw - 1 - (x + i), cbh - 1 - (y + j), c); else cpx(x + i, y + j, c); }
}
static int rkw(int r) { int n = 0; while (RK[r][0][n]) n++; return n; }
static void cardMake(int w, int h, int code)              // code = suit * 13 + rank (rank 0 = ace), 255 = its back
{
    cbw = w; cbh = h;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++)
    {
        int cx = x < 3 ? 3 - x : x > w - 4 ? x - (w - 4) : 0, cy = y < 3 ? 3 - y : y > h - 4 ? y - (h - 4) : 0, d = cx * cx + cy * cy;
        cfScratch[y * w + x] = d > 10 ? CTR : (d > 4 || x == 0 || y == 0 || x == w - 1 || y == h - 1) ? K : WH;
    }
    if (code == 255)
    {
        for (int y = 3; y < h - 3; y++) for (int x = 3; x < w - 3; x++) if ((x + y) % 4 == 0 || (x - y + 400) % 4 == 0) cfScratch[y * w + x] = RD;
        for (int y = 2; y < h - 2; y++) { cfScratch[y * w + 2] = K; cfScratch[y * w + w - 3] = K; }
        for (int x = 2; x < w - 2; x++) { cfScratch[2 * w + x] = K; cfScratch[(h - 3) * w + x] = K; }
        return;
    }
    int r = code % 13, s = code / 13, c = scol(s), gw = rkw(r);
    for (int f = 0; f < (h >= 44 ? 2 : 1); f++) { cglyph(RK[r], 10, 3, 3, c, f); cglyph(SPIP[s], 7, 3 + (gw - 7) / 2, 15, c, f); }
    if (h < 44) return;
    if (r == 0) { pip(w * 8, h * 8, w * 16 * 52 / 100, s, 0); return; }
    if (r >= 10)                                          // a court card: a framed panel, a crown, its letter, the suit
    {
        int fx = 11, fy = 8, fw = w - 22, fh = h - 16, lx = fx + fw / 2;
        for (int x = fx; x < fx + fw; x++) { cpx(x, fy, c); cpx(x, fy + fh - 1, c); }
        for (int y = fy; y < fy + fh; y++) { cpx(fx, y, c); cpx(fx + fw - 1, y, c); }
        for (int y = fy + 2; y < fy + fh - 2; y++) for (int x = fx + 2; x < fx + fw - 2; x++) if ((x + y) % 3 == 0 && (y < fy + 6 || y > fy + fh - 7)) cpx(x, y, c);
        static const char *const CR[4] = { "#..#..#", "##.#.##", "#######", "#######" };
        for (int j = 0; j < 4; j++) for (int i = 0; i < 7; i++) if (CR[j][i] == '#') for (int a = 0; a < 4; a++) cpx(lx - 7 + i * 2 + (a & 1), fy + 8 + j * 2 + (a >> 1), c);
        for (int j = 0; j < 10; j++) for (int i = 0; RK[r][j][i]; i++) if (RK[r][j][i] == '#') for (int a = 0; a < 4; a++) cpx(lx - gw + i * 2 + (a & 1), fy + 18 + j * 2 + (a >> 1), K);
        pip(lx * 16 + 8, (fy + fh - 12) * 16 + 8, 9 * 16, s, 0);
        return;
    }
    static const uint8_t L[10][10][2] = {               // where the pips go: column (0 left, 1 middle, 2 right), height %
        {{0}},
        {{1,20},{1,80}},
        {{1,20},{1,50},{1,80}},
        {{0,20},{2,20},{0,80},{2,80}},
        {{0,20},{2,20},{1,50},{0,80},{2,80}},
        {{0,20},{2,20},{0,50},{2,50},{0,80},{2,80}},
        {{0,20},{2,20},{1,35},{0,50},{2,50},{0,80},{2,80}},
        {{0,20},{2,20},{1,35},{0,50},{2,50},{1,65},{0,80},{2,80}},
        {{0,20},{2,20},{0,40},{2,40},{1,50},{0,60},{2,60},{0,80},{2,80}},
        {{0,20},{2,20},{1,30},{0,40},{2,40},{0,60},{2,60},{1,70},{0,80},{2,80}},
    };
    for (int i = 0; i <= r; i++)
    {
        int px_ = L[r][i][0] == 1 ? w * 8 : w * 16 * (L[r][i][0] ? 66 : 34) / 100;
        pip(px_, h * 16 * L[r][i][1] / 100, w * 16 / 5, s, L[r][i][1] > 50);
    }
}
static void cardBlit(int cx2, int cy2, int a)             // centre in half pixels; a: 256 = a turn
{
    int ca = cfCos(a), sa = cfSin(a), R = (cbw + cbh) / 2 + 2;
    int x0 = cx2 / 2 - R, x1 = cx2 / 2 + R, y0 = cy2 / 2 - R, y1 = cy2 / 2 + R;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > 130) x1 = 130;
    if (y1 > 70) y1 = 70;
    for (int y = y0; y <= y1; y++)
    {
        int dy2 = 2 * y + 1 - cy2;
        for (int x = x0; x <= x1; x++)
        {
            int dx2 = 2 * x + 1 - cx2;
            int sx = dx2 * ca + dy2 * sa + cbw * 1024, sy = -dx2 * sa + dy2 * ca + cbh * 1024;
            if (sx < 0 || sy < 0) continue;
            int ix = sx >> 11, iy = sy >> 11;
            if (ix >= cbw || iy >= cbh) continue;
            uint8_t v = cfScratch[iy * cbw + ix];
            if (v != CTR) fb[y * W + x] = v;
        }
    }
}
static int ang(int deg) { return deg * 256 / 360; }
static void card(int cx2, int cy2, int deg, int w, int h, int code) { cardMake(w, h, code); cardBlit(cx2, cy2, ang(deg)); }
static void ctNum(int x0, int y0, int v, int c)          // Card Time's own tab digits
{
    char b[8]; int n = 0; do b[n++] = (char) (v % 10); while (v /= 10);
    for (int k = 0; k < n; k++)
    {
        const uint16_t *g = CT_DIG[(int) b[n - 1 - k]];
        for (int y = 0; y < 15; y++) for (int x = 0; x < 12; x++) if (g[y] >> (11 - x) & 1) px(x0 + k * 12 + x, y0 + y, c);
    }
}
static int ctNumW(int v) { int n = 0; do n++; while (v /= 10); return n * 12; }
static void tabNum(int y, int v) { if (v < 0) v = 0; int w = ctNumW(v) + 5; fill(131 - w, y, w, 16, K); ctNum(131 - w + 2, y + 1, v, WH); }
static void tabT(int x, int y, const char *s, int bg, int fg) { int w = textw(s, 1) + 6; fill(x, y, w, 11, bg); tx(x + 3, y + 2, s, fg); }
static void tabBL(const char *s) { tabT(0, 60, s, K, WH); }
static void tabBR(const char *s) { tabT(131 - textw(s, 1) - 6, 60, s, K, WH); }
static void markDown(int x, int y, int c) { for (int i = 0; i < 4; i++) fill(x - 3 + i, y + i, 7 - 2 * i, 1, c); }

// ======================================================================== games
#define GS_MAGIC 0x47533338u
typedef struct { uint32_t magic, sum; int32_t pokCr, pokBest, bjCh, bjBest, hlBest, golfBest; uint32_t sel; } GameStore;
NOINIT2 GameStore gs;
static void gsSeal(void) { gs.magic = GS_MAGIC; gs.sum = fnv1(&gs.pokCr, (int) sizeof gs - 8, 2166136261u); }
static void gsCheck(void)
{
    if (gs.magic != GS_MAGIC || gs.sum != fnv1(&gs.pokCr, (int) sizeof gs - 8, 2166136261u))
    { gs.pokCr = 100; gs.pokBest = 100; gs.bjCh = 100; gs.bjBest = 100; gs.hlBest = 0; gs.golfBest = 99; gs.sel = 0; }
    if (gs.sel > 4) gs.sel = 0;
    gsSeal();
}
static const char *const GNAME[5] = { "VIDEO POKER", "BLACKJACK", "HI-LO", "GOLF", "CHESS" };
static uint32_t rng = 0x9E3779B9u;
static int rnd(int n) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (int) (rng % (uint32_t) n); }
static uint8_t deck[52]; static int deckN;
static void shuffle(void)
{
    rng ^= hash32(tS * 1000u + (uint32_t) tMs + (uint32_t) livelySec * 7u); if (!rng) rng = 1;
    for (int i = 0; i < 52; i++) deck[i] = (uint8_t) i;
    for (int i = 51; i > 0; i--) { int j = rnd(i + 1); uint8_t t = deck[i]; deck[i] = deck[j]; deck[j] = t; }
    deckN = 52;
}
static uint8_t drawCard(void) { if (!deckN) shuffle(); return deck[--deckN]; }
static int game = -1, phase;                             // game open (S_GAME); phase 0 not dealt, 1 playing, 2 over

// -- video poker (jacks or better, 5 credits a hand)
static uint8_t pk[5], pkHeld[5], pkWin[5]; static int pkCur, pkRes, pkPay;
static const char *const PKN[10] = { "NO WIN", "JACKS+", "TWO PAIR", "3 OF A KIND", "STRAIGHT", "FLUSH", "FULL HOUSE", "FOUR KIND", "STR FLUSH", "ROYAL FLUSH" };
static const uint16_t PKPAY[10] = { 0, 1, 2, 3, 4, 6, 9, 25, 50, 250 };
static int pkEval(void)
{
    int cnt[13] = { 0 }, fl = 1, mask = 0;
    for (int i = 0; i < 5; i++) { cnt[pk[i] % 13]++; mask |= 1 << (pk[i] % 13); if (pk[i] / 13 != pk[0] / 13) fl = 0; }
    int pairs = 0, three = 0, four = 0, hiPair = 0;
    for (int r = 0; r < 13; r++) { if (cnt[r] == 2) { pairs++; if (r == 0 || r >= 10) hiPair = 1; } if (cnt[r] == 3) three = 1; if (cnt[r] == 4) four = 1; }
    int st = 0, royal = mask == (1 | 1 << 9 | 1 << 10 | 1 << 11 | 1 << 12);
    if (royal) st = 1;
    for (int lo = 0; lo <= 8 && !st; lo++) if (((mask >> lo) & 31) == 31) st = 1;
    for (int i = 0; i < 5; i++) pkWin[i] = 0;
    int res = 0;
    if (st && fl) res = royal ? 9 : 8;
    else if (four) res = 7;
    else if (three && pairs) res = 6;
    else if (fl) res = 5;
    else if (st) res = 4;
    else if (three) res = 3;
    else if (pairs == 2) res = 2;
    else if (pairs == 1 && hiPair) res = 1;
    for (int i = 0; i < 5; i++)
    {
        int c = cnt[pk[i] % 13], hi = pk[i] % 13 == 0 || pk[i] % 13 >= 10;
        pkWin[i] = (uint8_t) (res == 9 || res == 8 || res == 6 || res == 5 || res == 4 ? 1 : res == 7 ? c == 4 : res == 3 ? c == 3 : res == 2 ? c == 2 : res == 1 ? c == 2 && hi : 0);
    }
    return res;
}
static void pkButton(int b)
{
    if (phase == 1)
    {
        if (b == 0) pkCur = (pkCur + 1) % 5;
        else if (b == 1) pkHeld[pkCur] ^= 1;
        else
        {
            for (int i = 0; i < 5; i++) if (!pkHeld[i]) pk[i] = drawCard();
            pkRes = pkEval(); pkPay = PKPAY[pkRes] * 5; gs.pokCr += pkPay;
            if (gs.pokCr > gs.pokBest) gs.pokBest = gs.pokCr;
            gsSeal(); phase = 2;
        }
        return;
    }
    if (b != 2) return;
    if (gs.pokCr < 5) { gs.pokCr = 100; cut(uToast, "A NEW 100", 20); toastMsg = uToast; toastT = 5; }
    gs.pokCr -= 5; gsSeal();
    shuffle();
    for (int i = 0; i < 5; i++) { pk[i] = drawCard(); pkHeld[i] = 0; pkWin[i] = 0; }
    pkCur = 0; phase = 1;
}
static void pkDraw(void)
{
    static const int8_t A[5] = { -10, -5, 0, 5, 10 }, LIFT[5] = { 5, 2, 0, 2, 5 };
    for (int i = 0; i < 5; i++)
    {
        int cy = 50 + LIFT[i] - ((phase == 1 && pkHeld[i]) || (phase == 2 && pkWin[i]) ? 8 : 0);
        card(38 + i * 47, cy * 2, A[i], 38, 54, phase ? pk[i] : 255);
    }
    if (phase == 1)
    {
        markDown((38 + pkCur * 47) / 2, 17 + LIFT[pkCur] - (pkHeld[pkCur] ? 8 : 0), RD);
        tabT(0, 0, "JACKS+", K, WH); tabBL("HOLD"); tabBR("DRAW");
    }
    else if (phase == 2)
    {
        char b[20]; cut(b, PKN[pkRes], 12);
        if (pkPay) { char *p = b + slen(b); *p++ = ' '; *p++ = '+'; itoa_(p, pkPay); }
        tabT(0, 0, b, pkRes ? GR : K, WH); tabBR("DEAL");
    }
    else { tabT(0, 0, "5 A HAND", K, WH); tabBR("DEAL"); }
    tabNum(0, gs.pokCr);
}

// -- blackjack (10 a hand, blackjack pays 3:2, the dealer stands on 17)
static uint8_t bjP[8], bjD[8]; static int bjPn, bjDn, bjRes, bjWon;
static int bjVal(const uint8_t *h, int n)
{
    int v = 0, aces = 0;
    for (int i = 0; i < n; i++) { int r = h[i] % 13; if (!r) { aces++; v += 11; } else v += r >= 9 ? 10 : r + 1; }
    while (v > 21 && aces) { v -= 10; aces--; }
    return v;
}
static void bjEnd(int res, int won) { bjRes = res; bjWon = won; gs.bjCh += won; if (gs.bjCh > gs.bjBest) gs.bjBest = gs.bjCh; gsSeal(); phase = 2; }
static void bjDealer(void)
{
    while (bjVal(bjD, bjDn) < 17 && bjDn < 8) bjD[bjDn++] = drawCard();
    int p = bjVal(bjP, bjPn), d = bjVal(bjD, bjDn);
    if (d > 21) bjEnd(3, 10); else if (p > d) bjEnd(1, 10); else if (p == d) bjEnd(4, 0); else bjEnd(5, -10);
}
static void bjButton(int b)
{
    if (phase == 1)
    {
        if (b == 2) { bjP[bjPn++] = drawCard(); int v = bjVal(bjP, bjPn); if (v > 21) bjEnd(6, -10); else if (v == 21 || bjPn == 8) bjDealer(); }
        else if (b == 1) bjDealer();
        return;
    }
    if (b != 2) return;
    if (gs.bjCh < 10) { gs.bjCh = 100; cut(uToast, "A NEW 100", 20); toastMsg = uToast; toastT = 5; gsSeal(); }
    shuffle();
    bjPn = bjDn = 0;
    bjP[bjPn++] = drawCard(); bjD[bjDn++] = drawCard(); bjP[bjPn++] = drawCard(); bjD[bjDn++] = drawCard();
    phase = 1;
    int p = bjVal(bjP, 2), d = bjVal(bjD, 2);
    if (p == 21) { if (d == 21) bjEnd(4, 0); else bjEnd(2, 15); }
}
static void bjDraw(void)
{
    if (!phase) { card(40, 40, -7, 32, 46, 255); card(80, 44, 5, 32, 46, 255); card(176, 100, 0, 38, 54, 255); tabT(0, 45, "CHIPS", K, WH); tabNum(0, gs.bjCh); tabBR("DEAL"); return; }
    int dn = bjDn, step = dn > 3 ? 12 : 20;
    for (int i = 0; i < dn; i++) card(40 + i * step * 2, 40 + (i & 1) * 4, i & 1 ? 5 : -7, 32, 46, phase == 1 && i == 1 ? 255 : bjD[i]);
    int pn = bjPn, ps = pn > 3 ? 44 / (pn - 1) : 22, x0 = 176 - (pn - 1) * ps;
    for (int i = 0; i < pn; i++) { int a = pn > 1 ? -8 + 16 * i / (pn - 1) : 0; card(x0 + i * ps * 2, 100 + (i == 0 || i == pn - 1 ? 4 : 0), a, 38, 54, bjP[i]); }
    char b[16];
    if (phase == 1)
    {
        char *p = b; cut(p, "DLR ", 5); itoa_(p + 4, bjVal(bjD, 1));
        tabT(0, 45, b, K, WH); tabNum(0, bjVal(bjP, bjPn)); tabBL("STAND"); tabBR("HIT");
    }
    else
    {
        static const char *const R[7] = { "", "WIN +10", "BLACKJACK +15", "DLR BUST +10", "PUSH", "LOSE -10", "BUST -10" };
        cut(b, "DLR ", 5); itoa_(b + 4, bjVal(bjD, bjDn));
        tabT(0, 45, b, K, WH);
        tabT(0, 0, R[bjRes], bjWon > 0 ? GR : bjWon < 0 ? RD : K, WH);
        tabNum(0, gs.bjCh); tabBR("DEAL");
    }
}

// -- hi-lo: is the next card higher or lower? (the same rank: no change)
static uint8_t hlCur, hlNext; static int hlStreak;
static void hlButton(int b)
{
    if (phase != 1) { if (b == 2) { shuffle(); hlCur = drawCard(); hlNext = drawCard(); hlStreak = 0; phase = 1; } return; }
    if (b == 0) return;
    int a = hlCur % 13, n = hlNext % 13;
    if (a == n || (b == 2 && n > a) || (b == 1 && n < a)) { if (a != n) hlStreak++; hlCur = hlNext; hlNext = drawCard(); if (hlStreak > gs.hlBest) { gs.hlBest = hlStreak; gsSeal(); } }
    else phase = 2;
}
static void hlDraw(void)
{
    card(208, 96, 8, 44, 62, phase == 2 ? hlNext : 255);
    card(104, 92, -7, 62, 88, phase ? hlCur : 255);
    if (phase == 1) { tabT(72, 0, "STREAK", K, WH); tabNum(0, hlStreak); tabBL("LOWER"); tabBR("HIGHER"); }
    else if (phase == 2) { tabT(0, 0, "MISSED", RD, WH); tabT(72, 0, "BEST", K, WH); tabNum(0, gs.hlBest); tabBR("AGAIN"); }
    else { tabT(72, 0, "BEST", K, WH); tabNum(0, gs.hlBest); tabBR("DEAL"); }
}

// -- golf solitaire: 7 columns of 5; take a card one higher or lower than the pile
static uint8_t gfCol[7][5], gfN[7], gfStock[17], gfStockN, gfWaste; static int gfCur;
static int gfLeft(void) { int n = 0; for (int c = 0; c < 7; c++) n += gfN[c]; return n; }
static int gfCan(int c) { if (!gfN[c]) return 0; int d = gfCol[c][gfN[c] - 1] % 13 - gfWaste % 13; return d == 1 || d == -1; }
static void gfCheckEnd(void)
{
    int any = 0; for (int c = 0; c < 7; c++) any |= gfCan(c);
    if (!gfLeft() || (!gfStockN && !any))
    {
        phase = 2;
        if (gfLeft() < gs.golfBest) { gs.golfBest = gfLeft(); gsSeal(); }
    }
}
static void gfMove(void) { for (int k = 1; k <= 7; k++) { int c = (gfCur + k) % 7; if (gfN[c]) { gfCur = c; return; } } }
static void gfButton(int b)
{
    if (phase != 1)
    {
        if (b != 2) return;
        shuffle();
        for (int c = 0; c < 7; c++) { gfN[c] = 5; for (int i = 0; i < 5; i++) gfCol[c][i] = drawCard(); }
        gfStockN = 16; for (int i = 0; i < 16; i++) gfStock[i] = drawCard();
        gfWaste = drawCard(); gfCur = 0; phase = 1;
        return;
    }
    if (b == 0) gfMove();
    else if (b == 1) { if (gfCan(gfCur)) { gfWaste = gfCol[gfCur][--gfN[gfCur]]; if (!gfN[gfCur]) gfMove(); } }
    else if (gfStockN) gfWaste = gfStock[--gfStockN];
    gfCheckEnd();
}
static void gfDraw(void)
{
    if (!phase) { for (int c = 0; c < 7; c++) card(20 + c * 37, 34, 0, 17, 24, 255); card(124, 116, 3, 36, 50, 255); tabT(0, 45, "BEST", K, WH); tabNum(44, gs.golfBest > 52 ? 0 : gs.golfBest); tabBR("DEAL"); return; }
    for (int c = 0; c < 7; c++)
    {
        int n = gfN[c], cx2 = 20 + c * 37;
        for (int i = 0; i + 1 < n; i++) card(cx2, 24 + i * 6, 0, 17, 24, 255);
        if (n) card(cx2, 24 + (n - 1) * 6, 0, 17, 24, gfCol[c][n - 1]);
        if (c == gfCur && phase == 1 && n) fill(cx2 / 2 - 8, 12 + (n - 1) * 3 + 14, 17, 2, gfCan(c) ? GR : RD);
    }
    if (gfStockN) card(52, 124, -6, 34, 48, 255);
    card(124, 116, 3, 36, 50, gfWaste);
    if (phase == 1) { tabNum(44, gfStockN); tabBL("TAKE"); tabBR(gfStockN ? "DRAW" : "-"); }
    else { char b[12] = "LEFT "; itoa_(b + 5, gfLeft()); tabT(0, 45, gfLeft() ? b : "CLEARED", gfLeft() ? K : GR, WH); tabNum(44, gs.golfBest); tabBR("AGAIN"); }
}

static void gameOpen(void)
{
    if (game != (int) gs.sel) { game = (int) gs.sel; phase = 0; }
    scr = S_GAME; scrIdle = 0; gameAt = uSec; uiDirty = 1;
}
static void gameButton(int b)
{
    gameAt = uSec;
    switch (game) { case 0: pkButton(b); break; case 1: bjButton(b); break; case 2: hlButton(b); break; default: gfButton(b); }
}
static void drawGame(void)
{
    fitNative = 2;
    clear(K);
    switch (game) { case 0: pkDraw(); break; case 1: bjDraw(); break; case 2: hlDraw(); break; default: gfDraw(); }
}
static uint32_t gmKey;
static void faceGames(void)                              // the fan: one card set per game, like Card Time
{
    fitNative = 2;
    // it only changes with the game picked, a score or a game going on: kept in snap (like Card
    // Time's resting cards), so the once-a-minute redraw is a copy, not three turned cards
    typedef uint32_t __attribute__((may_alias)) u32g;
    uint32_t key = gs.sum ^ (game == (int) gs.sel && phase == 1 ? 0x80000000u : 0u);
    if (snapGames && key == gmKey) { for (int i = 0; i < W * H / 4; i++) ((u32g *) fb)[i] = ((const u32g *) snap)[i]; return; }
    if (gs.sel == 4) { chessGamesCard(); return; }        // 3.9: CHESS, the 3D game (chess39.c)
    clear(K);
    static const uint8_t FAN[4][3] = { { 1 * 13 + 12, 3 * 13, 0 }, { 255, 1 * 13 + 12, 0 }, { 255, 255, 1 * 13 + 6 }, { 3 * 13 + 2, 2 * 13 + 3, 4 } };
    static const int8_t FA[3] = { -14, -4, 9 };
    for (int i = 0; i < 3; i++) card(60 + i * 66, i == 1 ? 80 : 92, FA[i], 50, 70, FAN[gs.sel][i]);
    char nm[16]; cut(nm, GNAME[gs.sel], 12); cut(nm + slen(nm), " >", 3);
    tabT(0, 0, nm, K, WH);
    int best = gs.sel == 0 ? gs.pokBest : gs.sel == 1 ? gs.bjBest : gs.sel == 2 ? gs.hlBest : (gs.golfBest > 52 ? 0 : gs.golfBest);
    tabNum(0, best);
    tabBR(game == (int) gs.sel && phase == 1 ? "GO ON" : "PLAY");
    if (animKind == AN_NONE) { for (int i = 0; i < W * H / 4; i++) ((u32g *) snap)[i] = ((const u32g *) fb)[i]; snapGames = 1; ctCacheSc = -1; csSnapOk = 0; gmKey = key; }
}

// ======================================================================== data bank
#define DB_N 40
#define DB_MAGIC 0x44423338u
typedef struct { char title[17], value[17], l1[22], l2[22], tag[6]; } DbEntry;   // 84 bytes
typedef struct { uint32_t magic, sum, n; DbEntry e[DB_N]; } DbStore;
NOINIT2 DbStore db;
static int dbCur;
static uint32_t dbSumOf(void) { return fnv1(&db.n, 4 + (int) (db.n * sizeof(DbEntry)), 2166136261u); }
static void dbSeal(void) { db.magic = DB_MAGIC; db.sum = dbSumOf(); }
static void dbCheck(void) { if (db.magic != DB_MAGIC || db.n > DB_N || db.sum != dbSumOf()) { db.n = 0; dbSeal(); } }
static void faceData(void)
{
    fitNative = 2;
    clear(WH);
    fill(0, 0, 131, 12, YL);
    static const char *const BOOK[8] = { "####.####", "#..#.#..#", "#.##.##.#", "#..#.#..#", "#.##.##.#", "#..#.#..#", "####.####", "....#...." };
    bmp(3, 2, BOOK, 8, K); tx(15, 3, "DATA BANK", K);
    { char t[8]; int h = hour12(hh); char *p = itoa_(t, h); *p++ = ':'; num2(p, mm); textR(127, 3, t, K, 1); }
    if (!db.n) { textC(65, 26, "NO ENTRIES", K, 1); textC(65, 36, "ADD THEM IN PULSE", BL, 1); return; }
    if (dbCur >= (int) db.n) dbCur = 0;
    DbEntry *E = &db.e[dbCur];
    { char t[17]; cut(t, E->title, E->tag[0] ? (int) (118 - textw(E->tag, 1)) / 6 - 1 : 16); tx(4, 16, t, K); }
    if (E->tag[0]) { int w = textw(E->tag, 1) + 5; chip(127 - w, 15, E->tag, BL, WH); }
    if (textw(E->value, 2) <= 123) text(4, 27, E->value, K, 2); else tx(4, 30, E->value, K);
    tx(4, 45, E->l1, BL);
    tx(4, 53, E->l2, K);
    char b[10]; char *p = itoa_(b, dbCur + 1); *p++ = '/'; itoa_(p, (int) db.n); tx(3, 63, b, BL);
    hintR("NEXT", YL, K);
}
static void dbLetter(void)
{
    if (!db.n) return;
    char c0 = db.e[dbCur].title[0];
    for (int k = 1; k <= (int) db.n; k++) { int i = (dbCur + k) % (int) db.n; if (db.e[i].title[0] != c0 || i == 0) { dbCur = i; return; } }
}

// ======================================================================== buttons on these faces
static int toolButton(int b)                             // 0 LIGHT (a tap), 2 24HR; 1 = used
{
    switch (face)
    {
    case F_STOP: if (b == 2) swToggle(); else if (b == 0) swLap(); else return 0; return 1;
    case F_TIMER:
        if (b == 2) tmToggle(tt.tSel);
        else if (b == 0) { if (tt.t[tt.tSel].st == 2) tmReset(tt.tSel); else { tt.tSel = (uint8_t) ((tt.tSel + 1) % 3); ttSeal(); } }
        else return 0;
        return 1;
    case F_ALARM:
        if (b == 2) { TAlarm *A = &tt.a[tt.aSel]; A->on ^= 1; if (!A->on && tt.snoozeIdx == tt.aSel) tt.snoozeIdx = -1; tt.fresh = 0; }
        else if (b == 0) tt.aSel = (uint8_t) ((tt.aSel + 1) % 4);
        else return 0;
        ttSeal();
        return 1;
    case F_GAMES:
        if (b == 2) { if (gs.sel == 4) chessOpen(); else gameOpen(); } else if (b == 0) { gs.sel = (gs.sel + 1) % 5; gsSeal(); } else return 0;   // 3.9: CHESS is the fifth
        return 1;
    case F_DATA:
        if (b == 2) { if (db.n) dbCur = (dbCur + 1) % (int) db.n; } else if (b == 0) dbLetter(); else return 0;
        return 1;
    }
    return 0;
}
static int toolsReady;
static void toolsInit(void) { if (!toolsReady) { toolsReady = 1; ttCheck(); gsCheck(); dbCheck(); csCheck(); } }
EXPORT(w_toolsCheck) void w_toolsCheck(void) { toolsReady = 0; toolsInit(); }
// LIGHT let go (not held for the QR wallet): the faces' own LIGHT action; 1 = something changed
EXPORT(w_lightTap) int w_lightTap(void) { toolsInit(); if (scr || noteOn || editOn) return 0; livelyT = TIC_LIVELY_S; livelySec = 0; return toolButton(0); }
EXPORT(w_blinkCol) int w_blinkCol(void) { int c = blinkCol; blinkCol = 7; return c; }
EXPORT(w_own0) int w_own0(void) { return CF_ID0; }
// the time with ms, just before a press is handled (stopwatch precision); msInMin from the RTC
EXPORT(w_clockMs) void w_clockMs(int y, int mo, int d, int h, int m, int s, int msInMin)
{
    int sec = msInMin / 1000;
    tS = epochOf(y, mo, d, h, m, 0) + (uint32_t) sec + (sec + 1 < s ? 60u : 0u);   // the minute rolled over in between
    tMs = msInMin % 1000;
}
// once a second from the firmware's own wake: 1 = draw again now
EXPORT(w_second) int w_second(int h, int m, int s, int wd, int d, int mo, int y)
{
    toolsInit();
    tS = epochOf(y, mo, d, h, m, s); tMs = 0;
    int r = ttDue(h, m, wd);
    // 3.9: the app screens' and the notification's seconds go by here, without drawing (w_tick counts them too,
    // but only once for the same second: uSec)
    uint32_t now = (((uint32_t) (y - 2000) * 12u + (uint32_t) (mo - 1)) * 31u + (uint32_t) d) * 86400u + (uint32_t) (h * 3600 + m * 60 + s);
    if (uLastSec < 0) { uSec = now; uLastSec = s; }
    else if (now != uSec) { uSec = now; uiSecond(); uLastSec = s; }
    return r || uiDirty;
}

// ======================================================================== commands from the phone
static int toolsCmd(const uint8_t *b, int n, char *r)
{
    toolsInit();
    char *e;
    if (b[0] == 'J' && n >= 3)
    {
        int i = b[2];
        if (b[1] == 't' && i < 3 && n >= 6)
        {
            TTimer *T = &tt.t[i];
            uint32_t L = (uint32_t) (b[3] * 3600 + b[4] * 60 + b[5]);
            if (L > 86399) L = 86399;
            char nm[9]; scopy(nm, b + 6, n - 6, 9); ncopy(T->name, nm, 8);
            T->len = L ? L : 60;
            if (T->st == 0) T->left = T->len;
        }
        else if (b[1] == 'a' && i < 4 && n >= 7)
        {
            TAlarm *A = &tt.a[i];
            A->h = b[3] > 23 ? 0 : b[3]; A->m = b[4] > 59 ? 0 : b[4]; A->days = b[5] & 0x7F; A->on = b[6] ? 1 : 0;
            char lb[9]; scopy(lb, b + 7, n - 7, 9); ncopy(A->label, lb, 8);
            if (!A->on && tt.snoozeIdx == i) tt.snoozeIdx = -1;
        }
        else return put_(r, "ERR J");
        tt.fresh = 0; ttSeal(); uiDirty = 1;
        e = r + put_(r, "OK J "); putU(e, ttCfgSum());
        return 1;
    }
    if (b[0] == 'j' && n >= 3)
    {
        int i = b[2];
        if (b[1] == 't' && i < 3) { e = r + put_(r, "j|t|"); e = putU(e, (uint32_t) i); *e++ = '|'; e = putU(e, tt.t[i].len); *e++ = '|'; ncopy(e, tt.t[i].name, 9); return 1; }
        if (b[1] == 'a' && i < 4)
        {
            TAlarm *A = &tt.a[i];
            e = r + put_(r, "j|a|"); e = putU(e, (uint32_t) i); *e++ = '|'; e = putU(e, A->h); *e++ = '|'; e = putU(e, A->m); *e++ = '|';
            e = putU(e, A->days); *e++ = '|'; e = putU(e, A->on); *e++ = '|'; ncopy(e, A->label, 9);
            return 1;
        }
        return put_(r, "ERR j");
    }
    if (b[0] == 'Y' && n >= 2)
    {
        int total = b[1];
        if (total == 0) { db.n = 0; dbCur = 0; dbSeal(); uiDirty = 1; return put_(r, "OK Y 0"); }
        if (n < 3 || b[2] >= total || b[2] >= DB_N) return put_(r, "ERR Y");
        int i = b[2];
        const uint8_t *p[5]; int l[5];
        int k = split(b + 3, n - 3, p, l, 5);
        DbEntry *E = &db.e[i];
        scopy(E->title, p[0], l[0], 17);
        scopy(E->value, k > 1 ? p[1] : p[0], k > 1 ? l[1] : 0, 17);
        scopy(E->l1, k > 2 ? p[2] : p[0], k > 2 ? l[2] : 0, 22);
        scopy(E->l2, k > 3 ? p[3] : p[0], k > 3 ? l[3] : 0, 22);
        scopy(E->tag, k > 4 ? p[4] : p[0], k > 4 ? l[4] : 0, 6);
        db.n = (uint32_t) (total > DB_N ? DB_N : total);
        if (dbCur >= (int) db.n) dbCur = 0;
        dbSeal(); uiDirty = 1;
        e = r + put_(r, "OK Y "); putU(e, (uint32_t) i);
        return 1;
    }
    return 0;
}
EXPORT(w_timeSum) int w_timeSum(void) { toolsInit(); return (int) ttCfgSum(); }
EXPORT(w_dataSum) int w_dataSum(void) { toolsInit(); return (int) (db.sum & 0x7FFFFFFFu); }
