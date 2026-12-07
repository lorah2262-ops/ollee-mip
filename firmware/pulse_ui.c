// ---------------------------------------------------------------- Pulse on the watch (v3.0)
// The screens Pulse (the phone app) drives over Bluetooth. Included by faces.c, so the firmware and
// the browser emulator run the same code. Everything here is laid out for the case window itself
// (native: x 0..130, y 0..70; fitNative = 2, only moved into place).
//
//   PULSE face (the last face, 11th): time, date, the link, unread messages, now playing, battery.
//     MODE = next face (like every face), 24HR = the menu, LIGHT = light.
//   Menu (a dial): INBOX, MUSIC, MACROS, ASK AI, CAMERA, MAPS, QR PAY, FACES. LIGHT turns it, 24HR
//     opens, MODE goes back.
//   On every app screen: hold MODE = back. Each closes by itself after a while without a press.
//
// Phone -> watch commands (ui_cmd; main.c keeps T B S L F H Z X):
//   N h m flags app 1F title 1F body [1F group]     notification (flags bit0 silent, bits 4-6 colour)
//   M state pos16 dur16 app 1F title 1F artist      now playing (state 0 none, 1 paused, 2 playing)
//   G kind dist24 next etaH etaM rem16 street       navigation (rem in 100 m; next 255 = none)
//   g                                               navigation ended
//   K names (1F between)    C names                 macros / camera presets
//   Q text   A text                                 Ask AI: the question heard / the answer
//   W text                                          a short message on the watch (toast)
// Watch -> phone events (sent on NUS TX, start with '!'):
//   !M|p !M|n !M|b !M|?   play/pause, next, previous, send now playing
//   !K|n !K|?  !C|n !C|?  run macro n / send the list; snap with camera preset n / send the list
//   !A|v                  ask by voice (the phone listens)
//   !G|?                  send the navigation state

#define PULSE_FACE F_PULSE
enum { S_NONE, S_MENU, S_MUSIC, S_MACROS, S_AI, S_CAM, S_NAV, S_RESERVED7, S_QR, S_GAME, S_ALERT, S_CHESS };   // 3.8: a game, a timer or alarm going off (tools38.c); 3.9: CHESS (chess39.c)
static uint32_t gameAt;
static void drawGame(void); static void drawAlert(void); static void gameButton(int b); static void alertButton(int b);
static int toolsCmd(const uint8_t *b, int n, char *r);
static void chessOpen(void); static void chessButton(int b); static void drawChess(void); static void csStep(void); static int chessAnimating(void); static void csCheck(void); static void chessGamesCard(void); static int chessIntroFrames(void);
static int link_;                       // 0 Bluetooth off, 1 on (no phone yet), 2 the phone is connected
static int scr, scrIdle;                // the app screen over the face, seconds without a press
static uint32_t uSec;                   // a running count of seconds, from the watch's clock (w_tick)
static int uLastSec = -1, blinkReq, uiDirty;
static char uToast[24];

// ---- what goes back to the phone
static char evq[6][12];
static int evN;
static void ev(const char *s)
{
    if (link_ != 2) return;
    if (evN == 6) { for (int i = 1; i < 6; i++) for (int k = 0; k < 12; k++) evq[i - 1][k] = evq[i][k]; evN = 5; }
    int k = 0;
    for (; s[k] && k < 11; k++) evq[evN][k] = s[k];
    evq[evN][k] = 0;
    evN++;
}
static void evNum(char c, int n) { char s[8] = { '!', c, '|', 0, 0, 0, 0, 0 }; if (n >= 10) { s[3] = (char) ('0' + n / 10); s[4] = (char) ('0' + n % 10); } else s[3] = (char) ('0' + n); ev(s); }

// ---- drawing helpers (native window coordinates)
static void tx(int x, int y, const char *s, int c) { text(x, y, s, c, 1); }
static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static void cut(char *d, const char *s, int n) { int k = 0; for (; s[k] && k < n; k++) d[k] = s[k]; d[k] = 0; }
static void bmp(int x, int y, const char *const *rows, int n, int c) { for (int j = 0; j < n; j++) for (int i = 0; rows[j][i]; i++) if (rows[j][i] == '#') px(x + i, y + j, c); }
static void bmp2(int x, int y, const char *const *rows, int n, int c) { for (int j = 0; j < n; j++) for (int i = 0; rows[j][i]; i++) if (rows[j][i] == '#') fill(x + 2 * i, y + 2 * j, 2, 2, c); }
static void hintL(const char *s, int bg, int fg) { int w = textw(s, 1) + 8; fill(0, 61, w, 10, bg); for (int i = 0; i < 4; i++) fill(w + i, 61 + i, 1, 10 - i, bg); tx(3, 63, s, fg); }
static void hintR(const char *s, int bg, int fg) { int w = textw(s, 1) + 8; fill(131 - w, 61, w, 10, bg); for (int i = 0; i < 4; i++) fill(131 - w - 1 - i, 61 + i, 1, 10 - i, bg); textR(127, 63, s, fg, 1); }
static void win(int c) { fill(0, 0, W, H, c); }
static char *itoa_(char *p, int v) { char t[8]; int n = 0; if (v < 0) { *p++ = '-'; v = -v; } do t[n++] = (char) ('0' + v % 10); while (v /= 10); while (n) *p++ = t[--n]; *p = 0; return p; }
static void mmss(char *b, int s) { if (s < 0) s = 0; char *p = itoa_(b, s / 60); *p++ = ':'; num2(p, s % 60); }
// a little heartbeat: a flat line while waiting for the phone, a beat once it is linked
static void beat(int x, int y, int c, int live)
{
    static const int8_t ys[9] = { 0, 0, 0, -4, 3, 0, 0, 0, 0 };
    for (int i = 0; i < 8; i++) line(x + i, y + (live ? ys[i] : 0), x + i + 1, y + (live ? ys[i + 1] : 0), c, 1);
}
// word wrap: the length of the line starting at s at most `width` characters; *next = where the next starts
static int wrapw(const char *s, int width, int *next)
{
    int n = 0, sp = -1;
    while (s[n] && s[n] != '\n' && n < width) { if (s[n] == ' ') sp = n; n++; }
    if (s[n] == '\n') { *next = n + 1; return n; }
    if (!s[n]) { *next = n; return n; }
    if (s[n] == ' ') { *next = n + 1; return n; }
    if (sp > 0) { *next = sp + 1; return sp; }
    *next = n; return n;
}
static int linesOf(const char *s, int width) { int c = 0, nx; while (*s) { wrapw(s, width, &nx); s += nx; c++; } return c; }
// draws `rows` wrapped lines of s from line `first`; returns 1 if more text follows
static int wrapDraw(int x, int y, int dy, const char *s, int width, int first, int rows, int c)
{
    int nx, line = 0;
    while (*s && line < first) { wrapw(s, width, &nx); s += nx; line++; }
    for (int r = 0; r < rows && *s; r++)
    {
        char ln[24]; int n = wrapw(s, width, &nx);
        if (n > 23) n = 23;
        for (int k = 0; k < n; k++) ln[k] = s[k];
        ln[n] = 0;
        tx(x, y + r * dy, ln, c);
        s += nx;
    }
    return *s != 0;
}

// 9 x 9 icons
static const char *const IC_NOTE[9] = { "...####", "...#..#", "...#..#", "...#..#", "...#..#", ".###.###", "####.###", ".##...#.", "........" };
static const char *const IC_BOLT[9] = { "....###", "...###.", "..###..", ".######", "...###.", "..###..", ".##....", "##.....", "#......" };
static const char *const IC_STAR[9] = { "....#....", "....#....", "...###...", "#########", "...###...", "..##.##..", ".##...##.", "#.......#", "........." };
static const char *const IC_CAM[9] = { "..###....", "#########", "#...#...#", "#..###..#", "#.#####.#", "#..###..#", "#...#...#", "#########", "........." };
static const char *const IC_PIN[9] = { "..####...", ".######..", "##.##.##.", "##....##.", ".######..", "..####...", "...##....", "...##....", "........." };
static const char *const IC_FACE[9] = { ".#######.", "#.......#", "#..#.#..#", "#.......#", "#.#...#.#", "#..###..#", "#.......#", ".#######.", "........." };
static const char *const IC_MAIL[9] = { ".........", "#########", "##.....##", "#.#...#.#", "#..#.#..#", "#...#...#", "#.......#", "#########", "........." };
static const char *const IC_ENV[7] = { "#########", "##.....##", "#.#...#.#", "#..#.#..#", "#...#...#", "#.......#", "#########" };
static const char *const IC_BT[9] = { "..#..", "..##.", "#.#.#", ".###.", "..#..", ".###.", "#.#.#", "..##.", "..#.." };
static const char *const IC_BAT[5] = { "#########.", "#.......##", "#.......##", "#.......##", "#########." };

// ---------------------------------------------------------------- state from the phone
static int muSt, muPos, muDur; static uint32_t muAt;
static char muApp[12], muTitle[40], muArtist[28];
static int muNow(void) { int p = muPos + (muSt == 2 ? (int) (uSec - muAt) : 0); return muDur && p > muDur ? muDur : p; }

enum { NV_STRAIGHT, NV_RIGHT, NV_LEFT, NV_SLIGHT_R, NV_SLIGHT_L, NV_SHARP_R, NV_SHARP_L, NV_UTURN, NV_ROUND, NV_ARRIVE };
static int nvOn, nvKind, nvDist, nvNext = 255, nvEtaH, nvEtaM, nvRem, nvStart, nvHidden, nvNear;
static uint32_t nvAt;
static char nvStreet[32];

#define LST_MAX 12
static char mcName[LST_MAX][16], cmName[LST_MAX][16];
static int mcN = -1, mcSel, cmN = -1, cmSel;
static uint32_t mcRanAt; static int mcRan = -1;

enum { AI_LISTEN = 1, AI_THINK, AI_ANS };
static int aiSt, aiPage;
static char aiQ[40], aiA[480];


static int mnSel;
#define MN_N 8
static const char *const IC_QR[9] = { "###.#.###", "#.#...#.#", "###.#.###", "....#....", "#.##.##.#", "....#.#..", "###..#.#.", "#.#.#..##", "###.#.#.#" };
static const char *const MN_NAME[MN_N] = { "INBOX", "MUSIC", "MACROS", "ASK AI", "CAMERA", "MAPS", "QR PAY", "FACES" };
static const char *const MN_SUB[MN_N] = { "", "NOW PLAYING", "RUN A MACRO", "ASK BY VOICE", "SNAP AND ASK", "TURN BY TURN", "SHOW TO PAY", "BACK TO CASIO" };
static const char *const *const MN_IC[MN_N] = { IC_MAIL, IC_NOTE, IC_BOLT, IC_STAR, IC_CAM, IC_PIN, IC_QR, IC_FACE };
static const uint8_t MN_COL[MN_N] = { RD, GR, YL, MG, BL, RD, BL, K };

// ---------------------------------------------------------------- 3.7 QR wallet: your own payment QR codes (GCash, GoTyme...)
// Pulse reads the code from your QR image, makes it again as a plain QR (its modules, 1 pixel each)
// and sends it with 'U'. Kept in .noinit with a checksum like the notifications. Shown on a white
// screen: the code on the left, its name and your label on the right. MODE: the next code; hold
// MODE: back; LIGHT lights it. Opened from the menu (QR PAY) or by holding LIGHT on any face.
#define QR_N 4
#define QR_MAX 69                                         // version 13: 69 modules, the window's height minus a quiet line
typedef struct { uint8_t n, col, used, pad; char name[12]; char label[20]; uint8_t bits[(QR_MAX * QR_MAX + 7) / 8]; } QrCode;
typedef struct { uint32_t magic, sum; QrCode q[QR_N]; } QrStore;
NOINIT QrStore qr;
static int qrSel;
static uint32_t qrSumOf(void)
{
    const uint8_t *p = (const uint8_t *) qr.q;
    uint32_t h = 2166136261u;
    for (unsigned i = 0; i < sizeof qr.q; i++) h = (h ^ p[i]) * 16777619u;
    return h & 0x7FFFFFFFu;
}
static void qrCheck(void)
{
    if (qr.magic != 0x51524331u || qr.sum != qrSumOf())
    {
        uint8_t *p = (uint8_t *) &qr;
        for (unsigned i = 0; i < sizeof qr; i++) p[i] = 0;
        qr.magic = 0x51524331u; qr.sum = qrSumOf();
    }
}
static int qrCount(void) { int c = 0; for (int i = 0; i < QR_N; i++) c += qr.q[i].used; return c; }
static int qrNext(int from) { for (int k = 1; k <= QR_N; k++) { int i = (from + k) % QR_N; if (qr.q[i].used) return i; } return -1; }
static int qrCmd(const uint8_t *b, int n, char *r)        // 'U' slot 0 = delete; 'U' slot n col nameLen name labelLen label bits
{
    if (n < 3 || b[1] >= QR_N) { cut(r, "ERR U", 8); return 1; }
    QrCode *q = &qr.q[b[1]];
    if (b[2] == 0) { uint8_t *p = (uint8_t *) q; for (unsigned i = 0; i < sizeof *q; i++) p[i] = 0; qr.sum = qrSumOf(); cut(r, "OK U", 8); return 1; }
    int m = b[2], i;
    if (m < 21 || m > QR_MAX || n < 5) { cut(r, "ERR U", 8); return 1; }
    int col = b[3], ln = b[4]; i = 5;
    if (i + ln >= n) { cut(r, "ERR U", 8); return 1; }
    char name[12]; scopy(name, b + i, ln, 12); i += ln;
    int ll = b[i++];
    if (i + ll > n) { cut(r, "ERR U", 8); return 1; }
    char label[20]; scopy(label, b + i, ll, 20); i += ll;
    int need = (m * m + 7) / 8;
    if (n - i < need) { cut(r, "ERR U", 8); return 1; }
    q->n = (uint8_t) m; q->col = (uint8_t) (col & 7); q->used = 1;
    for (int k = 0; k < 12; k++) q->name[k] = name[k];
    for (int k = 0; k < 20; k++) q->label[k] = label[k];
    for (int k = 0; k < (int) sizeof q->bits; k++) q->bits[k] = k < need ? b[i + k] : 0;
    qr.sum = qrSumOf();
    cut(r, "OK U", 8);
    return 1;
}
static void drawQr(void)
{
    win(WH);
    if (qrSel < 0 || !qr.q[qrSel].used) qrSel = qrNext(QR_N - 1);
    if (qrSel < 0)
    {
        bmp2(56, 8, IC_QR, 9, BL);
        textC(65, 32, "NO QR CODES YET", K, 1);
        textC(65, 42, "ADD THEM IN PULSE", BL, 1);
        textC(65, 51, "WATCH > FACES", BL, 1);
        hintL("BACK", K, WH);
        return;
    }
    const QrCode *q = &qr.q[qrSel];
    int m = q->n, x0 = (71 - m) / 2, y0 = (71 - m) / 2;
    for (int y = 0; y < m; y++)                           // 1 pixel a module, black on white
        for (int x = 0; x < m; x++)
        {
            int k = y * m + x;
            if (q->bits[k >> 3] >> (7 - (k & 7)) & 1) fill(x0 + x, y0 + y, 1, 1, K);
        }
    int c = q->col ? q->col : BL, rx = 74;
    rrect(rx, 3, 54, 14, c);
    char t[12]; cut(t, q->name, 9); textC(rx + 27, 7, t, c == YL || c == CY ? K : WH, 1);
    char lb[20]; cut(lb, q->label, 19);                    // your label on up to two lines of 9
    char a[10]; int L = slen(lb);
    cut(a, lb, 9); textC(rx + 27, 22, a, K, 1);
    if (L > 9) { cut(a, lb + 9, 9); textC(rx + 27, 31, a, K, 1); }
    int cnt = qrCount();
    if (cnt > 1)
    {
        int k = 0, w = cnt * 6 - 2, sx = rx + 27 - w / 2;
        for (int i = 0; i < QR_N; i++) if (qr.q[i].used) { fill(sx + k * 6, 45, i == qrSel ? 4 : 2, 2, i == qrSel ? c : CY); k++; }
        tx(rx + 2, 62, "MODE NEXT", BL);
    }
}
EXPORT(w_qrOpen) void w_qrOpen(void) { scr = S_QR; scrIdle = 0; qrSel = qrNext(QR_N - 1); uiDirty = 1; }
EXPORT(w_qrSum) int w_qrSum(void) { return (int) qr.sum; }
EXPORT(w_qrCheck) void w_qrCheck(void) { qrCheck(); }

// ---------------------------------------------------------------- shared pieces
static void noPhone(int y)              // the phone isn't there: say how to get it
{
    textC(65, y, link_ == 0 ? "BLUETOOTH IS OFF" : "WAITING FOR PHONE", K, 1);
    textC(65, y + 10, link_ == 0 ? "HOLD 24HR TO TURN ON" : "OPEN PULSE ON IT", BL, 1);
}
static void record(int cx, int cy, int r, int spin)   // the vinyl: grooves, label, a glint that turns while playing
{
    circle(cx, cy, r, K, 1);
    for (int k = r * 1 / 3; k < r; k += 3) circle(cx, cy, k, BL, 0);
    circle(cx, cy, r / 3 + 1, MG, 1); circle(cx, cy, 1, WH, 1);
    int dx, dy; dirv(spin, &dx, &dy);
    line(cx, cy, cx + dx * (r - 4) / 1024, cy + dy * (r - 4) / 1024, WH, 1);
    line(cx + 1, cy, cx + 1 + dx * (r - 4) / 1024, cy + dy * (r - 4) / 1024, CY, 1);
}
static int appColour(const char *a, int flags)
{
    int c = (flags >> 4) & 7;
    if (c) return c;
    char u[12]; int n = 0;
    for (; a[n] && n < 11; n++) u[n] = (char) (a[n] >= 'a' && a[n] <= 'z' ? a[n] - 32 : a[n]);
    u[n] = 0;
    struct { const char *k; uint8_t c; } T[] = { { "MESSENGER", BL }, { "WHATSAPP", GR }, { "MESSAGES", GR }, { "SMS", GR }, { "TELEGRAM", CY },
                                                 { "VIBER", MG }, { "GMAIL", RD }, { "MAIL", RD }, { "INSTAGRAM", MG }, { "DISCORD", BL },
                                                 { "FACEBOOK", BL }, { "YOUTUBE", RD }, { "CLASSROOM", GR }, { "CALENDAR", BL } };
    for (unsigned i = 0; i < sizeof T / sizeof T[0]; i++)
    {
        const char *k = T[i].k; int kl = slen(k);
        for (int s = 0; s + kl <= n; s++) { int ok = 1; for (int j = 0; j < kl && ok; j++) ok = u[s + j] == k[j]; if (ok) return T[i].c; }
    }
    return K;
}

// ---------------------------------------------------------------- the PULSE face
static void facePulse(void)
{
    fitNative = 2;
    win(WH);
    // the time, big, and the date
    char b[8]; int h = hour12(hh);
    if (h >= 10 || h24) { num2(b, h); text(3, 4, b, K, 3); } else { b[0] = (char) ('0' + h); b[1] = 0; text(21, 4, b, K, 3); }
    fill(40, 10, 3, 3, K); fill(40, 18, 3, 3, K);
    num2(b, mm); text(46, 4, b, K, 3);
    tx(93, 4, DOW3[dow], BL);
    { char d[8]; const char *m = MON[mon]; d[0] = m[0]; d[1] = m[1]; d[2] = m[2]; d[3] = ' '; itoa_(d + 4, day); tx(93, 13, d, K); }
    // the link: a heartbeat when the phone is there, a flat line while waiting, nothing when off
    if (link_) { beat(93, 28, link_ == 2 ? RD : CY, link_ == 2); fill(101, 28, 10, 1, CY); bmp(116, 23, IC_BT, 9, link_ == 2 ? BL : CY); }
    else tx(93, 25, "BT OFF", CY);
    // unread: the cards peek up from behind, one edge per message
    int n = (int) notes.count;
    if (n)
    {
        for (int i = (n > 3 ? 2 : n - 1); i >= 0; i--) { int x = 3 + i * 3, y = 34 - i * 2; rrect(x, y, 52, 21, i == 0 ? WH : (i == 1 ? CY : BL)); rframe(x, y, 52, 21, i == 0 ? K : (i == 1 ? CY : BL)); }
        bmp(7, 37, IC_ENV, 7, RD);
        char c[10]; char *p = itoa_(c, n); p[0] = ' '; p[1] = 'N'; p[2] = 'E'; p[3] = 'W'; p[4] = 0;
        tx(19, 38, c, RD);
        char t[9]; cut(t, notes.n[n - 1].title[0] ? notes.n[n - 1].title : notes.n[n - 1].app, 7); tx(7, 47, t, K);
    }
    else { rframe(3, 34, 52, 21, CY); bmp(7, 37, IC_ENV, 7, CY); tx(19, 38, "0 NEW", BL); tx(7, 47, "ALL READ", BL); }
    // now playing: a little record that turns while it plays
    record(70, 43, 9, muSt == 2 ? (int) (uSec % 8) * 450 : 300);
    if (muSt) { char t[8]; cut(t, muArtist, 6); tx(84, 37, t, BL); cut(t, muTitle, 7); tx(84, 46, t, K); }
    else { tx(84, 37, "NO", CY); tx(84, 46, "MUSIC", CY); }
    hintL("FACES", K, WH);
    hintR("MENU", MG, WH);
    bmp(49, 63, IC_BAT, 5, K); fill(50, 64, 6 * battery / 100 + 1, 3, battery <= 20 ? RD : GR);
    { char c[6]; char *p = itoa_(c, battery); p[0] = '%'; p[1] = 0; tx(62, 63, c, K); }
}

// ---------------------------------------------------------------- menu: a dial of apps
static void drawMenu(void)
{
    win(WH);
    for (int k = -2; k <= 2; k++)
    {
        int i = (mnSel + k + MN_N) % MN_N, x = 65 + k * 26, big = k == 0, s = big ? 30 : 18, y = 22 - s / 2 + (k < 0 ? -k : k) * 2;
        if (big) rrect(x - s / 2 + 2, y + 2, s, s, K);
        rrect(x - s / 2, y, s, s, MN_COL[i]);
        if (big) bmp2(x - 9, y + 6, MN_IC[i], 9, WH);
        else bmp(x - 4, y + 4, MN_IC[i], 9, MN_COL[i] == YL || MN_COL[i] == CY ? K : WH);
    }
    textC(65, 41, MN_NAME[mnSel], K, 1);
    if (mnSel == 0) { char b[12]; int n = (int) notes.count; if (n) { char *p = itoa_(b, n); cut(p, " NEW", 8); } else cut(b, "ALL READ", 10); textC(65, 50, b, n ? RD : BL, 1); }
    else textC(65, 50, MN_SUB[mnSel], BL, 1);
    for (int i = 0; i < MN_N; i++) fill(41 + i * 6, 59, i == mnSel ? 4 : 2, 2, i == mnSel ? K : CY);
    hintL("BACK", K, WH); hintR("OPEN", MN_COL[mnSel] == YL || MN_COL[mnSel] == CY ? BL : MN_COL[mnSel], WH); tx(3, 2, "LIGHT >", BL);
}

// ---------------------------------------------------------------- now playing
static void drawMusic(void)
{
    win(WH);
    record(19, 22, 18, muSt == 2 ? (int) (uSec % 8) * 450 : 300);
    if (link_ != 2 && !muSt) { noPhone(28); return; }
    if (!muSt) { tx(42, 4, "NOTHING", K); tx(42, 13, "PLAYING", BL); }
    else
    {
        // a long title slides along, one letter a second
        int tl = slen(muTitle), off = 0;
        if (tl > 14) { off = (int) (uSec % (unsigned) (tl - 14 + 5)) - 2; off = off < 0 ? 0 : off > tl - 14 ? tl - 14 : off; }
        char t[16]; cut(t, muTitle + off, 14); tx(42, 4, t, K);
        cut(t, muArtist, 14); tx(42, 13, t, BL);
        if (muApp[0]) { char a[12]; cut(a, muApp, 10); int w = textw(a, 1) + 6; rrect(42, 22, w, 9, GR); tx(45, 23, a, WH); }
        // the waveform is the progress bar: played part dark, the rest light, a red playhead
        uint32_t seed = 7; for (int i = 0; muTitle[i]; i++) seed = seed * 31u + (uint8_t) muTitle[i];
        int pos = muNow(), played = muDur ? 40 * pos / muDur : 0;
        for (int i = 0; i < 40; i++) { int hgt = 2 + (int) (hash32(seed + (uint32_t) i) % 9u); fill(42 + i * 2, 46 - hgt / 2, 1, hgt, i < played ? K : CY); }
        if (muDur) fill(42 + played * 2, 38, 1, 16, RD);
        char a[8]; mmss(a, pos); tx(42, 54, a, K);
        if (muDur) { mmss(a, muDur); textR(121, 54, a, BL, 1); }
    }
    tx(3, 44, "LIGHT", BL); tx(3, 52, "PREV", K);
    hintL(muSt == 2 ? "PAUSE" : "PLAY", K, WH); hintR("NEXT", BL, WH);
}

// ---------------------------------------------------------------- lists: macros and camera presets
static void drawList(int cam)
{
    win(WH);
    int n = cam ? cmN : mcN, sel = cam ? cmSel : mcSel;
    fill(0, 0, 131, 12, cam ? BL : YL);
    bmp(3, 2, cam ? IC_CAM : IC_BOLT, 9, cam ? WH : K);
    tx(15, 3, cam ? "CAMERA" : "MACROS", cam ? WH : K);
    if (n > 0) { char c[4]; itoa_(c, n); textR(127, 3, c, cam ? WH : K, 1); }
    if (link_ != 2 && n <= 0) { noPhone(26); return; }
    if (n < 0) { textC(65, 30, "LOADING...", BL, 1); return; }
    if (n == 0) { textC(65, 26, cam ? "NO PRESETS" : "NO MACROS", K, 1); textC(65, 36, "ADD THEM IN PULSE", BL, 1); return; }
    int top = sel < 2 ? 0 : sel - 1;
    if (top > n - 4) top = n - 4 < 0 ? 0 : n - 4;
    for (int r = 0; r < 4 && top + r < n; r++)
    {
        int i = top + r, y = 16 + r * 11;
        const char *nm = cam ? cmName[i] : mcName[i];
        char t[17]; cut(t, nm, 15);
        if (i == sel)
        {
            int ran = !cam && mcRan == i && uSec - mcRanAt < 3;
            rrect(2, y - 2, 124, 11, ran ? GR : K); tx(16, y, t, WH);
            rrect(110, y - 1, 13, 9, ran ? WH : (cam ? CY : YL)); tx(113, y, ran ? "*" : ">", K);
            circle(9, y + 3, 3, ran ? WH : RD, 1);
        }
        else { tx(16, y, t, K); circle(9, y + 3, 2, CY, 0); }
    }
    hintL(cam ? "SNAP" : "RUN", K, WH); hintR("DOWN", cam ? BL : YL, cam ? WH : K);
}

// ---------------------------------------------------------------- Ask AI
static void drawAI(void)
{
    win(WH);
    bmp(3, 3, IC_STAR, 9, MG); tx(15, 4, "AI", MG);
    if (aiQ[0])                                           // the question: a small bubble, top right
    {
        char q[12]; cut(q, aiQ, 8);
        int w = textw(q, 1) + 8, x = 128 - w;
        rrect(x, 2, w, 11, MG); tx(x + 4, 4, q, WH);
        for (int i = 0; i < 4; i++) fill(118 - i, 13 + i, 5 - i, 1, MG);
    }
    if (aiSt == AI_LISTEN || aiSt == AI_THINK)
    {
        if (link_ != 2) { noPhone(28); hintL("DONE", K, WH); return; }
        if (aiSt == AI_LISTEN)
        {
            for (int i = 0; i < 9; i++) { int hgt = 4 + (int) (hash32(uSec * 9u + (uint32_t) i) % 16u); fill(38 + i * 6, 30 - hgt / 2, 3, hgt, i == 4 ? MG : BL); }
            textC(65, 42, "SPEAK NOW", K, 1);
            textC(65, 51, "YOUR PHONE LISTENS", BL, 1);
        }
        else
        {
            textC(65, 28, "THINKING", K, 2);
            for (int i = 0; i < 3; i++) circle(54 + i * 11, 50, 3, (int) (uSec % 3) == i ? MG : CY, 1);
        }
        hintL("DONE", K, WH);
        return;
    }
    fill(3, 18, 2, 38, MG);
    int pages = (linesOf(aiA, 18) + 3) / 4;
    if (pages < 1) pages = 1;
    if (!aiA[0]) textC(65, 30, "NO ANSWER", K, 1);
    wrapDraw(9, 18, 9, aiA, 18, aiPage * 4, 4, K);
    for (int i = 0; i < pages && i < 4; i++) fill(124, 18 + i * 10, 3, 8, i == (aiPage < 4 ? aiPage : 3) ? MG : CY);
    hintL("DONE", K, WH);
    if (aiPage + 1 < pages) { char m[12] = "MORE "; char *p = itoa_(m + 5, aiPage + 1); *p++ = '/'; itoa_(p, pages); hintR(m, MG, WH); }
    else hintR("ASK AGAIN", MG, WH);
}

// ---------------------------------------------------------------- turn by turn: the street ahead
static int nvMir;                                          // left turns: the scene mirrored
static void sP(int x, int y, int c) { if (x >= 0 && x < 64 && y >= 0 && y < 71) px(nvMir ? 63 - x : x, y, c); }
static void sF(int x, int y, int w, int h, int c) { for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) sP(i, j, c); }
static int halfAt(int y) { return 2 + (y - 20) * 30 / 50; }
static void navScene(void)
{
    const int HZ = 20, CX = 30;
    int k = nvKind, turn = k == NV_RIGHT || k == NV_LEFT || k == NV_SLIGHT_R || k == NV_SLIGHT_L || k == NV_SHARP_R || k == NV_SHARP_L;
    nvMir = k == NV_LEFT || k == NV_SLIGHT_L || k == NV_SHARP_L;
    // haze and a skyline with lit windows
    for (int y = 16; y < HZ; y++) for (int x = 0; x < 64; x++) if (((x + y) & 1) == 0) sP(x, y, CY);
    static const uint8_t bh[9] = { 7, 11, 5, 9, 13, 6, 10, 8, 12 };
    for (int i = 0; i < 9; i++)
    {
        int x0 = i * 7, top = HZ - bh[i];
        sF(x0, top, 6, bh[i], BL);
        for (int y = top + 2; y < HZ - 1; y += 3) for (int x = x0 + 1; x < x0 + 5; x += 2) if ((x + y + i) % 3) sP(x, y, YL);
    }
    for (int y = HZ; y < 71; y++) for (int x = 0; x < 64; x++) if (((x + y) & 1) == 0) sP(x, y, GR);   // grass
    if (turn || k == NV_ROUND)                                  // the cross street
    {
        sF(CX, 24, 34, 13, K); sF(CX + 2, 23, 32, 1, CY); sF(CX + 6, 37, 28, 1, CY);
        for (int x = CX + 12; x < 64; x += 6) sF(x, 29, 3, 1, WH);
    }
    for (int y = HZ; y < 71; y++)                               // the road ahead
    {
        int hw = halfAt(y);
        sF(CX - hw, y, 2 * hw, 1, K); sP(CX - hw, y, CY); sP(CX - hw + 1, y, WH); sP(CX + hw - 2, y, WH); sP(CX + hw - 1, y, CY);
    }
    if (turn || k == NV_ROUND) for (int y = 24; y < 37; y++) sF(CX + halfAt(y) - 2, y, 2, 1, K);
    if (turn)
    {
        sF(48, 40, 16, 14, BL); sF(48, 39, 16, 1, CY);          // the corner building
        for (int y = 42; y < 52; y += 4) for (int x = 50; x < 63; x += 4) sF(x, y, 2, 2, YL);
    }
    // a tree
    for (int y = -5; y <= 5; y++) for (int x = -5; x <= 5; x++) if (x * x + y * y <= 25) sP(6 + x, 34 + y, GR);
    sF(6, 39, 1, 4, K);
    // the route: a green ribbon up the lane, then into the turn
    int top = turn ? 33 : k == NV_ROUND ? 34 : k == NV_ARRIVE ? 30 : 22;
    for (int y = top; y < 71; y++) { int hw = 1 + (y - HZ) * 9 / 50; sF(CX - hw, y, 2 * hw, 1, GR); }
    if (turn)
    {
        sF(CX - 2, 31, 27, 4, GR); sF(CX - 3, 32, 3, 6, GR);
        for (int i = 0; i < 6; i++) sF(CX + 25 + i, 28 + i, 1, 10 - 2 * i, GR);
    }
    else if (k == NV_ROUND)
    {
        for (int y = -7; y <= 7; y++) for (int x = -9; x <= 9; x++) { int d = x * x * 49 / 81 + y * y; if (d <= 49 && d > 9) sP(CX + x, 30 + y, K); else if (d <= 9) sP(CX + x, 30 + y, GR); }
        sF(CX - 2, 35, 4, 2, GR); sF(CX + 2, 33, 8, 3, GR); sF(CX + 9, 31, 25, 3, GR);
        for (int i = 0; i < 5; i++) sF(CX + 34 - 4 + i, 28 + i, 1, 9 - 2 * i, GR);
    }
    else if (k == NV_UTURN)
    {
        sF(CX - 1, 22, 9, 3, GR); sF(CX + 6, 22, 3, 14, GR);
        for (int i = 0; i < 5; i++) sF(CX + 2 + i, 36 + i, 9 - 2 * i, 1, GR);
    }
    else if (k == NV_ARRIVE)
    {
        for (int y = -5; y <= 5; y++) for (int x = -5; x <= 5; x++) if (x * x + y * y <= 25) sP(CX + x, 24 + y, RD);
        sF(CX - 1, 23, 3, 3, WH); sF(CX, 29, 1, 5, RD);
    }
    else for (int i = 0; i < 4; i++) sF(CX - 3 + i, 18 - i, 7 - 2 * i, 1, GR);   // straight on
    // painted chevrons on the ribbon; they roll towards you while you move
    int roll = (int) (uSec % 3) * 3;
    for (int c = 0; c < 3; c++)
    {
        int y = 42 + c * 10 + roll;
        if (y < top + 4 || y > 68) continue;
        int w = 1 + (y - HZ) / 12;
        for (int i = 0; i <= w; i++) { sP(CX - i, y + i, WH); sP(CX - 1 + i, y + i, WH); }
    }
}
static void turnIcon(int x, int y, int kind, int c)      // 9 x 9 arrow for "then ..."
{
    int m = kind == NV_LEFT || kind == NV_SLIGHT_L || kind == NV_SHARP_L;
    #define IP(a, b) px(m ? x + 8 - (a) : x + (a), y + (b), c)
    if (kind == NV_STRAIGHT || kind == NV_ARRIVE || kind == NV_ROUND || kind == NV_UTURN) { for (int j = 2; j < 9; j++) { IP(4, j); IP(5, j); } for (int i = 0; i < 4; i++) for (int a = 4 - i; a <= 5 + i; a++) IP(a, i); }
    else { for (int j = 4; j < 9; j++) { IP(1, j); IP(2, j); } for (int i = 1; i < 6; i++) { IP(i, 3); IP(i, 4); } for (int i = 0; i < 4; i++) for (int b = 3 - (3 - i); b <= 4 + (3 - i); b++) IP(5 + i, b); }
    #undef IP
}
static int bigNum(int x, int y, const char *s, int c)    // scale-3 digits with a narrow point
{
    for (; *s; s++)
    {
        if (*s == '.') { fill(x, y + 18, 3, 3, c); x += 6; continue; }
        char d[2] = { *s, 0 }; text(x, y, d, c, 3); x += 18;
    }
    return x;
}
static void drawNav(void)
{
    win(WH);
    if (!nvOn)
    {
        bmp2(56, 8, IC_PIN, 9, RD);
        textC(65, 32, "NO ROUTE", K, 2);
        if (link_ == 2) textC(65, 50, "START IT IN MAPS", BL, 1); else noPhone(48);
        return;
    }
    navScene();
    fill(64, 0, 67, 71, WH); fill(64, 0, 1, 71, K);
    // the street sign (a long name slides along)
    {
        int l = slen(nvStreet), off = 0;
        if (l > 9) { off = (int) (uSec % (unsigned) (l - 9 + 5)) - 2; off = off < 0 ? 0 : off > l - 9 ? l - 9 : off; }
        char t[12]; cut(t, nvStreet + off, 9);
        if (!t[0]) cut(t, nvKind == NV_ARRIVE ? "ARRIVING" : "AHEAD", 9);
        int w = textw(t, 1) + 8; rrect(67, 2, w, 11, GR); tx(71, 4, t, WH);
    }
    int now = nvDist <= 50 && nvKind != NV_STRAIGHT;
    char d[8];
    if (nvDist < 1000) { itoa_(d, nvDist); int x = bigNum(68, 16, d, now ? RD : K); tx(x + 1, 30, "M", now ? RD : BL); }
    else { int t10 = (nvDist + 50) / 100; char *p = itoa_(d, t10 / 10); if (t10 < 100) { *p++ = '.'; *p++ = (char) ('0' + t10 % 10); *p = 0; } int x = bigNum(68, 16, d, K); tx(x + 1, 30, "KM", BL); }
    if (now) tx(68, 42, nvKind == NV_ARRIVE ? "ARRIVING" : "TURN NOW", K);
    else if (nvNext != 255) { tx(68, 42, "THEN", BL); turnIcon(96, 41, nvNext, BL); }
    else if (nvRem) { char r[12]; char *p = itoa_(r, nvRem / 10); *p++ = '.'; *p++ = (char) ('0' + nvRem % 10); *p++ = ' '; *p++ = 'K'; *p++ = 'M'; *p = 0; tx(68, 42, r, BL); }
    int lit = nvStart ? (5 * nvDist + nvStart - 1) / nvStart : 5;
    if (lit > 5) lit = 5;
    for (int i = 0; i < 5; i++) fill(68 + i * 12, 53, 10, 3, now ? RD : i < lit ? GR : CY);
    if (nvEtaH < 24) { char e[12] = "ETA "; int h = hour12(nvEtaH); num2(e + 4, h); e[6] = ':'; num2(e + 7, nvEtaM); tx(68, 60, e, K); }
}

// ---------------------------------------------------------------- notifications, drawn for the window
static void noteDraw2(void)
{
    const Note *e = &notes.n[noteCur];
    int y0 = noteSlide < 3 ? -60 + noteSlide * 20 : 0;      // drops in over three frames
    win(WH);
    int col = appColour(e->app, e->flags);
    fill(0, y0, 131, 12, col);
    char a[2] = { e->app[0] ? (char) (e->app[0] >= 'a' && e->app[0] <= 'z' ? e->app[0] - 32 : e->app[0]) : '?', 0 };
    rrect(2, y0 + 1, 10, 10, WH); tx(4, y0 + 3, a, col);
    char an[13]; cut(an, e->app, 11); for (int i = 0; an[i]; i++) if (an[i] >= 'a' && an[i] <= 'z') an[i] -= 32;
    tx(15, y0 + 3, an, WH);
    char t[6]; num2(t, hour12(e->h)); t[2] = ':'; num2(t + 3, e->m); textR(127, y0 + 3, t, col == CY ? K : CY, 1);
    // who, and in which group
    int x = 4;
    if (e->title[0]) { char s[22]; cut(s, e->title, e->group[0] ? 11 : 20); x = text(4, y0 + 15, s, BL, 1) + 6; }
    if (e->group[0] && x < 120) { char g[22]; cut(g, e->group, (126 - x) / 6); tx(x, y0 + 15, g, K); }
    // the message in a speech bubble, more cards waiting on the right
    rrect(4, y0 + 25, 118, 33, CY); rrect(5, y0 + 26, 116, 31, WH);
    for (int i = 0; i < 5; i++) fill(5 + i, y0 + 56 + i, 6 - i, 1, CY);
    int more = wrapDraw(9, y0 + 29, 9, e->body, 18, notePage * 3, 3, K);
    int others = (int) notes.count - 1;
    for (int i = 0; i < others && i < 2; i++) fill(124 + i * 3, y0 + 25 + i * 2, 2, 33 - i * 4, i ? MG : BL);
    hintL("DONE", K, WH);
    if (more) { int pages = (linesOf(e->body, 18) + 2) / 3; char m[12] = "MORE "; char *p = itoa_(m + 5, notePage + 1); *p++ = '/'; itoa_(p, pages); hintR(m, col == K ? BL : col, WH); }
    else if (others) { char m[12] = "NEXT "; char *p = itoa_(m + 5, noteCur + 1); *p++ = '/'; itoa_(p, (int) notes.count); hintR(m, BL, WH); }
    else hintR("OK", BL, WH);
}

// ---------------------------------------------------------------- the tab on the other faces
// Drawn after the face is fitted, straight into the window: unread messages and the link.
static int tabTop(void) { return face == F_F91 || face == F_STOP || face == F_TIMER || face == F_ALARM; }   // the time is at the bottom: the tab goes top left
static int tabDark(void)                                       // the face (fitted, without the tab) is dark where the tab goes
{
    int dy = tabTop() ? -58 : 0, k = 0;
    for (int y = 62 + dy; y < 70 + dy; y++)
        for (int x = 3; x < 30; x++) if ((unsigned) y < VH && fitPx(fitPrevSrc, x, y) == K) k++;
    return k > 27 * 8 / 2;
}
static int tmTab(int *mins);                                   // tools38.c: a running timer (its number) and the minutes left
static const char *tmName(int i);
static void tabOverlay(void)
{
    int n = (int) notes.count, mins = 0, ti = tmTab(&mins);
    if (!n && !link_ && ti < 0) return;
    int dy = tabTop() ? -58 : 0;                          // F-91W style faces: their bottom is the time, so the tab goes top left
    int dark = tabDark();                                  // the face is dark where the tab goes: invert it
    int bg = dark ? WH : K, fg = dark ? K : WH;
    int w = (n ? 21 : 0) + (link_ ? 11 : 0) + 4, x0 = 2;
    if (n || link_)
    {
        if (n > 1) rrect(5, 59 + dy, w, 14, CY);
        rrect(2, 61 + dy, w, 13, bg);
        int x = 5;
        if (n) { bmp(x, 63 + dy, IC_ENV, 7, RD); char c[3]; if (n > 9) { c[0] = '9'; c[1] = 0; } else { c[0] = (char) ('0' + n); c[1] = 0; } tx(x + 12, 63 + dy, c, fg); x += 21; }
        if (link_) beat(x, 67 + dy, link_ == 2 ? (dark ? BL : CY) : (dark ? CY : BL), link_ == 2);
        x0 = 2 + w + 3;
    }
    if (ti >= 0)                                           // 3.8: a running timer, its minutes left (drawn again once a minute)
    {
        static const char *const HG[7] = { "#####", "#...#", ".#.#.", "..#..", ".#.#.", "#.#.#", "#####" };
        char m[6]; itoa_(m, mins > 999 ? 999 : mins);
        int mw = textw(m, 1);
        if (dy)                                            // top left: only the hourglass and the minutes, if they fit
        {
            int ww = 3 + 5 + 3 + mw + 3;
            if (x0 + ww > 43) return;
            rrect(x0, 61 + dy, ww, 13, bg); bmp(x0 + 3, 63 + dy, HG, 7, RD); tx(x0 + 11, 63 + dy, m, fg);
            return;
        }
        char nm[7]; cut(nm, tmName(ti), 6);
        int nw = textw(nm, 1), ww = 3 + 5 + 3 + nw + 3;
        rrect(x0, 61, ww + mw + 6, 13, bg);
        bmp(x0 + 3, 63, HG, 7, RD); tx(x0 + 11, 63, nm, fg);
        rrect(x0 + ww, 61, mw + 6, 13, fg); tx(x0 + ww + 3, 63, m, bg);
    }
}

// ---------------------------------------------------------------- opening, buttons, timing
void w_setFace(int f);
static void uiOpen(int s)
{
    scr = s; scrIdle = 0;
    if (s == S_MUSIC) ev("!M|?");
    else if (s == S_MACROS) { if (link_ == 2) { if (mcN < 0) mcN = -1; ev("!K|?"); } }
    else if (s == S_CAM) { if (link_ == 2) ev("!C|?"); }
    else if (s == S_AI) { aiSt = AI_LISTEN; aiQ[0] = 0; aiA[0] = 0; aiPage = 0; ev("!A|v"); }
    else if (s == S_NAV) { nvHidden = 0; ev("!G|?"); }
    else if (s == S_QR) qrSel = qrNext(QR_N - 1);
}
static void menuOpen(int i)
{
    static const uint8_t TO[MN_N] = { S_NONE, S_MUSIC, S_MACROS, S_AI, S_CAM, S_NAV, S_QR, S_NONE };
    if (i == 0)                                            // INBOX: the messages, newest first
    {
        scr = S_NONE;
        if (notes.count) { noteShow((int) notes.count - 1); noteSlide = 3; }
        else { cut(uToast, "NO MESSAGES", 20); toastMsg = uToast; toastT = 6; }
        return;
    }
    if (i == MN_N - 1) { scr = S_NONE; w_setFace(0); return; }   // FACES: back to the first face
    uiOpen(TO[i]);
}
static int uiButton(int b)              // 0 LIGHT, 1 MODE, 2 24HR; 1 = used
{
    if (!scr)
    {
        if (face == PULSE_FACE && b == 2) { mnSel = notes.count ? 0 : 1; uiOpen(S_MENU); return 1; }   // 24HR: the menu
        if (b == 2 && !notes.count && nvOn && nvHidden) { uiOpen(S_NAV); return 1; }
        return 0;                                          // MODE: on to the next face, as everywhere
    }
    scrIdle = 0;
    switch (scr)
    {
    case S_MENU:
        if (b == 0) mnSel = (mnSel + 1) % MN_N;
        else if (b == 1) scr = S_NONE;
        else menuOpen(mnSel);
        return 1;
    case S_MUSIC:
        if (b == 1) { ev("!M|p"); if (muSt) { muPos = muNow(); muAt = uSec; muSt = muSt == 2 ? 1 : 2; } }
        else if (b == 2) ev("!M|n");
        else ev("!M|b");
        return 1;
    case S_MACROS: case S_CAM:
    {
        int cam = scr == S_CAM, n = cam ? cmN : mcN, *sel = cam ? &cmSel : &mcSel;
        if (n <= 0) { if (b == 1) scr = S_NONE; return 1; }
        if (b == 2) *sel = (*sel + 1) % n;
        else if (b == 0) *sel = (*sel + n - 1) % n;
        else if (!cam) { evNum('K', *sel); mcRan = *sel; mcRanAt = uSec; }
        else { evNum('C', *sel); cut(aiQ, cmName[*sel], 12); aiSt = AI_THINK; aiA[0] = 0; aiPage = 0; scr = S_AI; }
        return 1;
    }
    case S_AI:
        if (b == 1) scr = S_NONE;
        else if (b == 0) { if (aiPage > 0) aiPage--; }
        else if (aiSt == AI_ANS && (aiPage + 1) * 4 < linesOf(aiA, 18)) aiPage++;
        else if (aiSt == AI_ANS || link_ == 2) { aiSt = AI_LISTEN; aiQ[0] = 0; aiA[0] = 0; aiPage = 0; ev("!A|v"); }
        return 1;
    case S_NAV:
        if (b == 1) { nvHidden = 1; scr = S_NONE; }
        return 1;
    case S_QR:
        if (b == 1 || b == 2) { int nx = qrNext(qrSel); if (nx >= 0) qrSel = nx; }   // MODE / 24HR: the next code (hold MODE: back)
        return 1;
    case S_GAME: gameButton(b); return 1;
    case S_CHESS: chessButton(b); return 1;
    case S_ALERT: alertButton(b); return 1;
    }
    return 0;
}
static void uiSecond(void)              // once a second (uSec is set from the clock by w_tick, or by w_second)
{
    if (noteOn && noteSecs > 0 && --noteSecs <= 0) uiDirty = 1;   // 3.9: the notification goes away after 20 s (drawn then)
    int was = scr;
    if (!scr) return;
    scrIdle++;
    int limit = scr == S_MENU ? 20 : scr == S_AI ? (aiSt == AI_ANS ? 60 : 90) : scr == S_QR ? 120 : scr == S_NAV ? 0 : scr == S_ALERT ? 90 : 30;
    if (scr == S_NAV) { if (!nvOn ? scrIdle > 10 : uSec - nvAt > 120) scr = S_NONE; }
    else if (scr == S_GAME || scr == S_CHESS) { if (uSec - gameAt > 180) scr = S_NONE; }   // drawn only on a press: count real seconds (the game is kept)
    else if (scrIdle > limit) scr = S_NONE;
    if (scr != was) uiDirty = 1;                                  // 3.9: a screen timed out: draw the face now
}
static void uiDraw(void)
{
    switch (scr)
    {
    case S_MENU: drawMenu(); break;
    case S_MUSIC: drawMusic(); break;
    case S_MACROS: drawList(0); break;
    case S_CAM: drawList(1); break;
    case S_AI: drawAI(); break;
    case S_NAV: drawNav(); break;
    case S_QR: drawQr(); break;
    case S_GAME: drawGame(); break;
    case S_ALERT: drawAlert(); break;
    case S_CHESS: drawChess(); csStep(); break;   // csStep after: the first frame of a move is drawn as it was
    }
}

// ---------------------------------------------------------------- commands from the phone
// splits data at 0x1F into up to `max` parts; returns how many
static int split(const uint8_t *d, int n, const uint8_t **part, int *len, int max)
{
    int k = 0; part[0] = d; len[0] = n;
    for (int i = 0; i < n && k < max - 1; i++)
        if (d[i] == 0x1F) { len[k] = (int) (d + i - part[k]); k++; part[k] = d + i + 1; len[k] = (int) (d + n - part[k]); }
    return k + 1;
}
static void parseList(char dst[][16], int *count, const uint8_t *d, int n)
{
    const uint8_t *p[LST_MAX]; int l[LST_MAX];
    int k = n ? split(d, n, p, l, LST_MAX) : 0;
    for (int i = 0; i < k; i++) scopy(dst[i], p[i], l[i], 16);
    *count = k;
}
static int cfCmd(const uint8_t *b, int n, char *r);      // custom.c: your own faces
static int ui_cmd(const uint8_t *b, int n, char *r)     // 1 = handled (r = the answer)
{
    if (b[0] == 'P' || b[0] == 'p' || b[0] == 'R' || b[0] == 'V') return cfCmd(b, n, r);
    if (b[0] == 'U') { uiDirty = 1; return qrCmd(b, n, r); }
    if (b[0] == 'J' || b[0] == 'j' || b[0] == 'Y') return toolsCmd(b, n, r);   // 3.8: timers, alarms, the data bank
    const uint8_t *p[4]; int l[4];
    uiDirty = 1;                                          // the screen shows it straight away
    switch (b[0])
    {
    case 'N':
    {
        if (n < 5) return 0;
        notePush(b[1], b[2], b[3], b + 4, n - 4);
        if (!(b[3] & 1)) blinkReq = 900;
        char *e = r; e[0] = 'O'; e[1] = 'K'; e[2] = ' '; e[3] = 'N'; e[4] = ' '; itoa_(e + 5, (int) notes.count);
        return 1;
    }
    case 'M':
        if (n < 6) return 0;
        muSt = b[1] > 2 ? 2 : b[1]; muPos = b[2] << 8 | b[3]; muDur = b[4] << 8 | b[5]; muAt = uSec;
        { int k = split(b + 6, n - 6, p, l, 3); scopy(muApp, p[0], l[0], 12); scopy(muTitle, k > 1 ? p[1] : p[0], k > 1 ? l[1] : 0, 40); scopy(muArtist, k > 2 ? p[2] : p[0], k > 2 ? l[2] : 0, 28); }
        cut(r, "OK M", 8); return 1;
    case 'G':
    {
        if (n < 10) return 0;
        int k = b[1], d = b[2] << 16 | b[3] << 8 | b[4];
        char st[32]; scopy(st, b + 10, n - 10, 32);
        int same = 1; for (int i = 0; i < 32 && same; i++) { same = st[i] == nvStreet[i]; if (!st[i]) break; }
        int fresh = !nvOn || k != nvKind || !same;
        nvOn = 1; nvKind = k > NV_ARRIVE ? NV_STRAIGHT : k; nvNext = b[5]; nvEtaH = b[6]; nvEtaM = b[7]; nvRem = b[8] << 8 | b[9];
        cut(nvStreet, st, 31); nvAt = uSec;
        if (fresh) { nvStart = d < 100 ? 100 : d > 2000 ? 2000 : d; nvNear = 0; nvHidden = 0; }
        if (d > nvStart) nvStart = d > 2000 ? 2000 : d;
        nvDist = d;
        int pop = !scr && !noteOn && (fresh ? d <= 1000 : 0);
        if (!nvNear && d <= 200 && nvKind != NV_STRAIGHT) { nvNear = 1; if (!scr && !noteOn) pop = 1; blinkReq = 600; }
        if (pop) { scr = S_NAV; scrIdle = 0; nvHidden = 0; }
        cut(r, "OK G", 8); return 1;
    }
    case 'g':
        nvOn = 0; if (scr == S_NAV) scr = S_NONE;
        cut(r, "OK g", 8); return 1;
    case 'K': case 'C':
    {
        int cam = b[0] == 'C';
        parseList(cam ? cmName : mcName, cam ? &cmN : &mcN, b + 1, n - 1);
        if (cam) { if (cmSel >= cmN) cmSel = 0; } else if (mcSel >= mcN) mcSel = 0;
        r[0] = 'O'; r[1] = 'K'; r[2] = ' '; r[3] = (char) b[0]; r[4] = ' '; itoa_(r + 5, cam ? cmN : mcN);
        return 1;
    }
    case 'Q':
        scopy(aiQ, b + 1, n - 1, 40); aiSt = AI_THINK; aiA[0] = 0; aiPage = 0;
        if (scr != S_AI) { scr = S_AI; }
        scrIdle = 0;
        cut(r, "OK Q", 8); return 1;
    case 'A':
        scopy(aiA, b + 1, n - 1, 480); aiSt = AI_ANS; aiPage = 0; scr = S_AI; scrIdle = 0; blinkReq = 300;
        cut(r, "OK A", 8); return 1;
    case 'W':
        scopy(uToast, b + 1, n - 1, 22); toastMsg = uToast; toastT = 10;
        cut(r, "OK W", 8); return 1;
    }
    return 0;
}
