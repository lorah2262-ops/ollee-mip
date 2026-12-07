// ---------------------------------------------------------------- 3.9: CHESS, the game
// You play white against the watch, in 3D like the CHESS face: a perspective board drawn a pixel at a
// time (a ray to the board for each pixel, fixed point) and the pieces as sprites rendered on the PC
// from 3 heights and, for the knight and bishop, 8 sides (art39/chess_sprites.py), scaled to their
// distance, far to near, Doom-style. The camera moves with the game: over the shoulder of the piece
// you pick, a low side shot as it hops, round to the watch's side while it thinks, close on a check.
// Power: nothing is drawn while you decide; a press plays a short camera move (about a second at 20
// frames, like Card Time's deal), the watch's reply is thought out in a fraction of a second (a node
// budget, not a clock), then the screen rests again. No LED, no radio.
//   24HR = go on / pick / play, LIGHT = the next piece / square, MODE = a step back, hold MODE = leave.
// The game is kept over a restart (.noinit4, after the 3.9 MODE order).

// ======================================================================== the rules
enum { CP_P = 1, CP_N, CP_B, CP_R, CP_Q, CP_K };   // white > 0 (you), black < 0 (the watch); square = rank * 8 + file
#define CS_MAGIC 0x43483339u
#ifdef OLLEE_FW
#define NOINIT4 __attribute__((section(".noinit4")))
#else
#define NOINIT4
#endif
typedef struct { uint32_t magic, sum; int8_t b[64]; int8_t side, ep; uint8_t castle, level, state, result, lastFrom, lastTo, half, cam; uint16_t moveNo; } ChessStore;
NOINIT4 ChessStore cg;                              // state 0 none, 1 playing, 2 over; result 1 you won, 2 the watch, 3 draw;
                                                    // cam: camera moves 0 short (the default), 1 full, 2 off
static uint32_t cgSum(void) { return fnv1(cg.b, (int) sizeof cg - 8, 2166136261u); }
static void cgSeal(void) { cg.magic = CS_MAGIC; cg.sum = cgSum(); }
typedef struct { int8_t b[64]; int8_t side, ep; uint8_t castle; } CPos;
static const int8_t CS_ND[8] = { 17, 15, 10, 6, -6, -10, -15, -17 }, CS_NF[8] = { 1, -1, 2, -2, 2, -2, 1, -1 };
static const int8_t CS_KD[8] = { 1, -1, 8, -8, 9, 7, -7, -9 }, CS_KF[8] = { 1, -1, 0, 0, 1, -1, 1, -1 };
static int csAttacked(const int8_t *b, int sq, int by)        // is square sq attacked by side `by` (1 / -1)?
{
    int f = sq & 7, r = sq >> 3;
    int pr = r - by;                                          // a pawn of `by` one rank behind, a file to the side
    if (pr >= 0 && pr < 8) { if (f > 0 && b[pr * 8 + f - 1] == by * CP_P) return 1; if (f < 7 && b[pr * 8 + f + 1] == by * CP_P) return 1; }
    for (int i = 0; i < 8; i++)
    {
        int ff = f + CS_NF[i], t = sq + CS_ND[i];
        if (ff >= 0 && ff < 8 && t >= 0 && t < 64 && b[t] == by * CP_N) return 1;
        ff = f + CS_KF[i]; t = sq + CS_KD[i];
        if (ff >= 0 && ff < 8 && t >= 0 && t < 64 && b[t] == by * CP_K) return 1;
    }
    for (int i = 0; i < 8; i++)                               // sliders along the 8 lines
    {
        int df = CS_KF[i], d = CS_KD[i], diag = i >= 4, t = sq, ff = f;
        for (;;)
        {
            ff += df; t += d;
            if (ff < 0 || ff > 7 || t < 0 || t > 63) break;
            int p = b[t];
            if (!p) continue;
            if (p == by * CP_Q || p == by * (diag ? CP_B : CP_R)) return 1;
            break;
        }
    }
    return 0;
}
static int csKingSq(const int8_t *b, int side) { for (int i = 0; i < 64; i++) if (b[i] == side * CP_K) return i; return -1; }
static int csInCheck(const CPos *p, int side) { int k = csKingSq(p->b, side); return k >= 0 && csAttacked(p->b, k, -side); }
// a move: from | to << 6 | kind << 12 (0 plain, 1 promotion to a queen, 2 en passant, 3 castling)
#define CM(f, t, k) ((uint16_t) ((f) | (t) << 6 | (k) << 12))
static int csGen(const CPos *p, uint16_t *mv, int capsOnly)  // pseudo-legal moves of the side to move
{
    const int8_t *b = p->b; int s = p->side, n = 0;
    for (int sq = 0; sq < 64; sq++)
    {
        int pc = b[sq] * s;
        if (pc <= 0) continue;
        int f = sq & 7, r = sq >> 3;
        if (pc == CP_P)
        {
            int t = sq + 8 * s, last = s > 0 ? 7 : 0, start = s > 0 ? 1 : 6;
            if (t >= 0 && t < 64 && !b[t] && (!capsOnly || (t >> 3) == last))
            {
                mv[n++] = CM(sq, t, (t >> 3) == last ? 1 : 0);
                if (r == start && !b[t + 8 * s] && !capsOnly) mv[n++] = CM(sq, t + 8 * s, 0);
            }
            for (int df = -1; df <= 1; df += 2)
            {
                if (f + df < 0 || f + df > 7) continue;
                int c = t + df;
                if (c < 0 || c > 63) continue;
                if (b[c] * s < 0) mv[n++] = CM(sq, c, (c >> 3) == last ? 1 : 0);
                else if (c == p->ep && !b[c]) mv[n++] = CM(sq, c, 2);
            }
        }
        else if (pc == CP_N || pc == CP_K)
        {
            for (int i = 0; i < 8; i++)
            {
                int ff = f + (pc == CP_N ? CS_NF[i] : CS_KF[i]), t = sq + (pc == CP_N ? CS_ND[i] : CS_KD[i]);
                if (ff < 0 || ff > 7 || t < 0 || t > 63 || b[t] * s > 0) continue;
                if (capsOnly && !b[t]) continue;
                mv[n++] = CM(sq, t, 0);
            }
            if (pc == CP_K && !capsOnly)                         // castling: the rook home, the way empty and not attacked
            {
                int base = s > 0 ? 0 : 56, ks = s > 0 ? 1 : 4, qs = s > 0 ? 2 : 8;
                if (sq == base + 4 && (p->castle & ks) && b[base + 7] == s * CP_R && !b[base + 5] && !b[base + 6]
                    && !csAttacked(b, base + 4, -s) && !csAttacked(b, base + 5, -s) && !csAttacked(b, base + 6, -s)) mv[n++] = CM(sq, base + 6, 3);
                if (sq == base + 4 && (p->castle & qs) && b[base] == s * CP_R && !b[base + 1] && !b[base + 2] && !b[base + 3]
                    && !csAttacked(b, base + 4, -s) && !csAttacked(b, base + 3, -s) && !csAttacked(b, base + 2, -s)) mv[n++] = CM(sq, base + 2, 3);
            }
        }
        else
        {
            int i0 = pc == CP_R ? 0 : 4, i1 = pc == CP_B ? 8 : pc == CP_R ? 4 : 8;
            if (pc == CP_Q) i0 = 0;
            for (int i = i0; i < i1; i++)
            {
                int ff = f, t = sq;
                for (;;)
                {
                    ff += CS_KF[i]; t += CS_KD[i];
                    if (ff < 0 || ff > 7 || t < 0 || t > 63) break;
                    if (b[t] * s > 0) break;
                    if (!capsOnly || b[t]) mv[n++] = CM(sq, t, 0);
                    if (b[t]) break;
                }
            }
        }
    }
    return n;
}
typedef struct { int8_t cap, ep; uint8_t castle; } CUndo;
static void csMake(CPos *p, uint16_t m, CUndo *u)
{
    int fr = m & 63, to = m >> 6 & 63, k = m >> 12, s = p->side;
    int8_t *b = p->b;
    u->cap = b[to]; u->ep = p->ep; u->castle = p->castle;
    if (k == 2) { u->cap = b[to - 8 * s]; b[to - 8 * s] = 0; }
    b[to] = k == 1 ? (int8_t) (s * CP_Q) : b[fr]; b[fr] = 0;
    if (k == 3) { int base = fr & 56; if ((to & 7) == 6) { b[base + 5] = b[base + 7]; b[base + 7] = 0; } else { b[base + 3] = b[base]; b[base] = 0; } }
    if (b[to] == s * CP_K) p->castle &= (uint8_t) (s > 0 ? ~3 : ~12);
    if (fr == 0 || to == 0) p->castle &= (uint8_t) ~2;
    if (fr == 7 || to == 7) p->castle &= (uint8_t) ~1;
    if (fr == 56 || to == 56) p->castle &= (uint8_t) ~8;
    if (fr == 63 || to == 63) p->castle &= (uint8_t) ~4;
    p->ep = (int8_t) (b[to] == s * CP_P && (to - fr == 16 || fr - to == 16) ? (fr + to) / 2 : -1);
    p->side = (int8_t) -s;
}
static void csUnmake(CPos *p, uint16_t m, const CUndo *u)
{
    int fr = m & 63, to = m >> 6 & 63, k = m >> 12;
    p->side = (int8_t) -p->side;
    int s = p->side;
    int8_t *b = p->b;
    b[fr] = k == 1 ? (int8_t) (s * CP_P) : b[to];
    b[to] = k == 2 ? 0 : u->cap;
    if (k == 2) b[to - 8 * s] = u->cap;
    if (k == 3) { int base = fr & 56; if ((to & 7) == 6) { b[base + 7] = b[base + 5]; b[base + 5] = 0; } else { b[base] = b[base + 3]; b[base + 3] = 0; } }
    p->ep = u->ep; p->castle = u->castle;
}
static int csLegal(CPos *p, uint16_t *mv)                     // the legal moves
{
    int n = csGen(p, mv, 0), k = 0;
    for (int i = 0; i < n; i++)
    {
        CUndo u; csMake(p, mv[i], &u);
        if (!csInCheck(p, -p->side)) mv[k++] = mv[i];
        csUnmake(p, mv[i], &u);
    }
    return k;
}

// ======================================================================== the watch's player
static const int16_t CS_VAL[7] = { 0, 100, 320, 330, 500, 900, 0 };
static int csEval(const CPos *p)                              // from the side to move
{
    int sc = 0, minor = 0;
    for (int sq = 0; sq < 64; sq++)
    {
        int pc = p->b[sq]; if (!pc) continue;
        int s = pc > 0 ? 1 : -1, k = pc * s, f = sq & 7, r = s > 0 ? sq >> 3 : 7 - (sq >> 3);
        int cf = f < 4 ? f : 7 - f, cr = r < 4 ? r : 7 - r, centre = cf < cr ? cf : cr;   // 0 at the edge .. 3 in the middle
        int v = CS_VAL[k];
        switch (k)
        {
        case CP_P: v += r * 6 + ((f == 3 || f == 4) && r >= 2 ? 10 : 0); break;
        case CP_N: v += centre * 10 - (r == 0 ? 8 : 0); minor++; break;
        case CP_B: v += centre * 5 - (r == 0 ? 8 : 0); minor++; break;
        case CP_R: v += r == 6 ? 15 : 0; break;
        case CP_Q: v += centre * 2; break;
        case CP_K: v += r == 0 && (f <= 2 || f >= 6) ? 20 : r > 1 ? -20 : 0; break;
        }
        sc += s * v;
    }
    (void) minor;
    return p->side > 0 ? sc : -sc;
}
static int csNodes, csBudget, csStop, csNoise;
static uint32_t csSeed = 12345;
static int csRand(void) { csSeed = csSeed * 1103515245u + 12345u; return (int) (csSeed >> 16 & 0x7FFF); }
static void csOrder(const CPos *p, uint16_t *mv, int n, uint16_t first)    // captures first, best victim by the cheapest piece
{
    int16_t key[96];
    for (int i = 0; i < n; i++)
    {
        int to = mv[i] >> 6 & 63, fr = mv[i] & 63, v = p->b[to] ? CS_VAL[p->b[to] < 0 ? -p->b[to] : p->b[to]] * 8 - CS_VAL[p->b[fr] < 0 ? -p->b[fr] : p->b[fr]] / 10 : 0;
        if ((mv[i] >> 12) == 1) v += 800;
        if (mv[i] == first) v = 30000;
        key[i] = (int16_t) v;
    }
    for (int i = 1; i < n; i++)
    {
        uint16_t m = mv[i]; int16_t k = key[i]; int j = i - 1;
        while (j >= 0 && key[j] < k) { mv[j + 1] = mv[j]; key[j + 1] = key[j]; j--; }
        mv[j + 1] = m; key[j + 1] = k;
    }
}
static int csQuiet(CPos *p, int alpha, int beta, int qd)
{
    csNodes++;
    int stand = csEval(p);
    if (stand >= beta) return stand;
    if (stand > alpha) alpha = stand;
    if (qd <= 0 || csNodes > csBudget) return alpha;
    uint16_t mv[96]; int n = csGen(p, mv, 1);
    csOrder(p, mv, n, 0);
    for (int i = 0; i < n; i++)
    {
        CUndo u; csMake(p, mv[i], &u);
        if (csInCheck(p, -p->side)) { csUnmake(p, mv[i], &u); continue; }
        int v = -csQuiet(p, -beta, -alpha, qd - 1);
        csUnmake(p, mv[i], &u);
        if (v >= beta) return v;
        if (v > alpha) alpha = v;
    }
    return alpha;
}
static int csSearch(CPos *p, int depth, int alpha, int beta, int ply)
{
    if (depth <= 0) return csQuiet(p, alpha, beta, 4);
    if (++csNodes > csBudget) { csStop = 1; return 0; }
#ifdef OLLEE_FW
    if (!(csNodes & 511)) feed();                              // the watchdog (5 s) stays fed through a long think
#endif
    uint16_t mv[96]; int n = csGen(p, mv, 0), legal = 0;
    csOrder(p, mv, n, 0);
    for (int i = 0; i < n; i++)
    {
        CUndo u; csMake(p, mv[i], &u);
        if (csInCheck(p, -p->side)) { csUnmake(p, mv[i], &u); continue; }
        legal++;
        int v = -csSearch(p, depth - 1, -beta, -alpha, ply + 1);
        csUnmake(p, mv[i], &u);
        if (csStop) return 0;
        if (v >= beta) return v;
        if (v > alpha) alpha = v;
    }
    if (!legal) return csInCheck(p, p->side) ? -30000 + ply : 0;   // mated, or stalemate
    return alpha;
}
static uint16_t csThink(CPos *p, int level)                   // level 0 easy, 1 normal, 2 hard
{
    static const int BUD[3] = { 500, 3500, 9000 }, MAXD[3] = { 2, 4, 6 };   // nodes: about 0.1, 0.8, 2 s on the watch (16 MHz)
    uint16_t mv[96]; int n = csLegal(p, mv);
    if (!n) return 0;
    uint16_t best = mv[0];
    csNoise = level == 0 ? 60 : level == 1 ? 8 : 0;
    csNodes = 0; csBudget = BUD[level]; csStop = 0;
    for (int d = 1; d <= MAXD[level]; d++)
    {
        csOrder(p, mv, n, best);
        int alpha = -32000, bi = -1;
        for (int i = 0; i < n; i++)
        {
            CUndo u; csMake(p, mv[i], &u);
            int lo = alpha - 2 * csNoise; if (lo < -32000) lo = -32000;   // a window wide enough for the noise to stay honest
            int v = -csSearch(p, d - 1, -32000, -lo, 1);
            csUnmake(p, mv[i], &u);
            if (csStop) break;
            if (csNoise && v > -29000 && v < 29000) v += csRand() % (csNoise * 2 + 1) - csNoise;   // an easier watch makes mistakes
            if (v > alpha) { alpha = v; bi = i; }
        }
        if (csStop) { if (bi >= 0 && d > 1) best = mv[bi]; break; }   // a search cut short still trusts a move that beat the last best
        if (bi >= 0) best = mv[bi];
        if (alpha > 29000 || alpha < -29000) break;            // a mate found
    }
    return best;
}

// ======================================================================== the game's state
static CPos csPos;
static void csLoad(void) { for (int i = 0; i < 64; i++) csPos.b[i] = cg.b[i]; csPos.side = cg.side; csPos.ep = cg.ep; csPos.castle = cg.castle; }
static void csSave(void) { for (int i = 0; i < 64; i++) cg.b[i] = csPos.b[i]; cg.side = csPos.side; cg.ep = csPos.ep; cg.castle = csPos.castle; cgSeal(); }
static void csNew(void)
{
    static const int8_t BACK[8] = { CP_R, CP_N, CP_B, CP_Q, CP_K, CP_B, CP_N, CP_R };
    for (int i = 0; i < 64; i++) cg.b[i] = 0;
    for (int f = 0; f < 8; f++) { cg.b[f] = BACK[f]; cg.b[8 + f] = CP_P; cg.b[48 + f] = -CP_P; cg.b[56 + f] = (int8_t) -BACK[f]; }
    cg.side = 1; cg.ep = -1; cg.castle = 15; cg.state = 1; cg.result = 0; cg.lastFrom = cg.lastTo = 255; cg.half = 0; cg.moveNo = 1;
    cgSeal();
}
static void csCheck(void)                                    // at start-up: a game kept only if intact
{
    if (cg.magic != CS_MAGIC || cg.sum != cgSum() || cg.level > 2 || cg.state > 2 || cg.cam > 2)
    {
        int ok = cg.magic == CS_MAGIC;
        uint8_t lv = ok && cg.level <= 2 ? cg.level : 1, cm = ok && cg.cam <= 2 ? cg.cam : 0;
        csNew(); cg.state = 0; cg.level = lv; cg.cam = cm; cgSeal();
    }
}
static int csOutcome(void)                                   // after a move: 0 goes on, 1 white won, 2 black won, 3 draw
{
    uint16_t mv[96];
    if (!csLegal(&csPos, mv)) return csInCheck(&csPos, csPos.side) ? (csPos.side > 0 ? 2 : 1) : 3;
    int others = 0, minors = 0;
    for (int i = 0; i < 64; i++) { int k = csPos.b[i] < 0 ? -csPos.b[i] : csPos.b[i]; if (k && k != CP_K) { others++; if (k == CP_N || k == CP_B) minors++; } }
    if (others == 0 || (others == 1 && minors == 1)) return 3;   // not enough to mate
    if (cg.half >= 100 || cg.moveNo > 250) return 3;              // fifty moves without a pawn or a capture
    return 0;
}
static void csPlay(uint16_t m)                               // a move into the kept game
{
    int fr = m & 63, to = m >> 6 & 63;
    int pawn = csPos.b[fr] == CP_P || csPos.b[fr] == -CP_P, cap = csPos.b[to] != 0 || (m >> 12) == 2;
    CUndo u; csMake(&csPos, m, &u);
    cg.half = (uint8_t) (pawn || cap ? 0 : cg.half + 1);
    if (csPos.side > 0) cg.moveNo++;
    cg.lastFrom = (uint8_t) fr; cg.lastTo = (uint8_t) to;
    csSave();
}

#ifndef CHESS_RULES_ONLY
// ======================================================================== the 3D view
// world: 1 square = 256, the board's middle at 0, white's side towards -z; a camera's basis x 4096
typedef struct { int32_t ex, ey, ez, fx, fy, fz, rx, rz, ux, uy, uz, f; } CCam;
static uint32_t isqrt32(uint32_t v) { uint32_t r = 0, b = 1u << 30; while (b > v) b >>= 2; while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; } return r; }
static void camMake(CCam *c, int ex, int ey, int ez, int tx, int ty, int tz, int f100)
{
    int dx = tx - ex, dy = ty - ey, dz = tz - ez;
    int l = (int) isqrt32((uint32_t) (dx * dx + dy * dy + dz * dz)); if (!l) l = 1;
    c->ex = ex; c->ey = ey; c->ez = ez;
    c->fx = dx * 4096 / l; c->fy = dy * 4096 / l; c->fz = dz * 4096 / l;
    int lr = (int) isqrt32((uint32_t) (c->fx * c->fx + c->fz * c->fz)); if (!lr) lr = 1;
    c->rx = c->fz * 4096 / lr; c->rz = -c->fx * 4096 / lr;
    c->ux = c->fy * c->rz / 4096; c->uy = (c->fz * c->rx - c->fx * c->rz) / 4096; c->uz = -c->fy * c->rx / 4096;
    c->f = f100 * 71 / 100;
}
// a camera position for blending: eye and target (1/256 square) and focal length x 100
typedef struct { int16_t e[3], t[3], f; } CShot;
static int32_t iatan2(int32_t y, int32_t x)                    // 256 a turn, 0 along +x, towards +y
{
    if (!x && !y) return 0;
    int32_t ax = x < 0 ? -x : x, ay = y < 0 ? -y : y, a, t;
    if (ax >= ay) { t = ay * 1024 / ax; a = (t * 32 + t * (1024 - t) / 1024 * 11) / 1024; }   // atan t ~ pi/4 t + 0.27 t (1 - t)
    else { t = ax * 1024 / ay; a = 64 - (t * 32 + t * (1024 - t) / 1024 * 11) / 1024; }
    if (x < 0) a = 128 - a;
    if (y < 0) a = -a;
    return a & 255;
}
static int csEase(int t) { return t * t * (768 - 2 * t) / 65536; }   // 0..256 -> 0..256, smooth both ends
static void shotBlend(CCam *c, const CShot *a, const CShot *b, int t256)
{
    // swing round the board (angle, distance and height separately), so the camera never cuts through a piece
    int t = csEase(t256);
    int a0 = iatan2(a->e[0], a->e[2]), a1 = iatan2(b->e[0], b->e[2]);
    int da = ((a1 - a0 + 128) & 255) - 128;
    int ra = (int) isqrt32((uint32_t) (a->e[0] * a->e[0] + a->e[2] * a->e[2])), rb = (int) isqrt32((uint32_t) (b->e[0] * b->e[0] + b->e[2] * b->e[2]));
    int ang = a0 + da * t / 256, rad = ra + (rb - ra) * t / 256;
    int lift = (da > 25 || da < -25) ? cfSin(t256 / 2) * 205 / 1024 : 0;   // up and over when it goes round
    int ex = cfSin(ang) * rad / 1024, ez = cfCos(ang) * rad / 1024;
    // iatan2(x, z) measured from +z towards +x: x = sin, z = cos
    int ey = a->e[1] + (b->e[1] - a->e[1]) * t / 256 + lift;
    camMake(c, ex, ey, ez, a->t[0] + (b->t[0] - a->t[0]) * t / 256, a->t[1] + (b->t[1] - a->t[1]) * t / 256, a->t[2] + (b->t[2] - a->t[2]) * t / 256,
            a->f + (b->f - a->f) * t / 256);
}
// the pieces to draw: x, z (1/256 square), lift, kind (+ white / - black), fade (64 = solid)
typedef struct { int16_t x, z, y; int8_t k; uint8_t fade; } CPiece;
#define CS_LOOSE 254                                          // fade value: solid, its shadow drawn from the list (not a square)
#define CS_MAXP 36
static CPiece csP[CS_MAXP]; static int csPN;
static uint8_t csHi[64];                                       // 1 = a yellow frame, 2 = yellow dots
static uint8_t csOcc[64];                                      // 1 + index into csP of the piece standing on a square (shadows)
static uint8_t csLine[96];
static const uint8_t BAY64[64] = { 0, 32, 8, 40, 2, 34, 10, 42, 48, 16, 56, 24, 50, 18, 58, 26, 12, 44, 4, 36, 14, 46, 6, 38, 60, 28, 52, 20, 62, 30, 54, 22,
    3, 35, 11, 43, 1, 33, 9, 41, 51, 19, 59, 27, 49, 17, 57, 25, 15, 47, 7, 39, 13, 45, 5, 37, 63, 31, 55, 23, 61, 29, 53, 21 };
#define B64(x, y) BAY64[((y) & 7) * 8 + ((x) & 7)]
#define PW 133                                                 // the piece map has a 1 pixel border all round: no edge tests
static void csSpan(int V, int dV, int *xa, int *xb)            // narrow [xa, xb] to the pixels where -1024 < V + x dV < 1024 (x 65536)
{
    const int lo = -1024 * 65536, hi = 1024 * 65536;
    if (dV == 0) { if (V <= lo || V >= hi) { *xa = 1; *xb = 0; } return; }
    int a, b;                                                   // V + x dV inside for a <= x <= b
    if (dV > 0) { a = V > lo ? 0 : (lo - V) / dV + 1; b = V < hi ? 130 : -1; if (V < hi) { int m = (hi - 1 - V) / dV; if (m < b) b = m; } }
    else { a = V < hi ? 0 : (V - hi) / -dV + 1; b = V > lo ? 130 : -1; if (V > lo) { int m = (V - lo - 1) / -dV; if (m < b) b = m; } }
    if (a > *xa) *xa = a;
    if (b < *xb) *xb = b;
}
static void csDraw(const CCam *c)
{
    fitNative = 2;
    uint8_t *pid = cfScratch;                                  // which piece is on each pixel (0 none), for the outlines
    for (int i = 0; i < PW * 73; i++) pid[i] = 0;
    // the light comes with the camera (from its upper left): the shadows fall away from it
    int lx = (-c->rx * 128 - c->fx * 115) / 4096, lz = (-c->rz * 128 - c->fz * 115) / 4096;   // -(0.5 r) - (0.45 fw), x 256
    int offx = -lx * 4 / 10, offz = -lz * 4 / 10;
    int two_f = 2 * c->f;
    int nLoose = 0; uint8_t loose[8];
    for (int k = 0; k < csPN && nLoose < 8; k++) if (csP[k].fade == CS_LOOSE) loose[nLoose++] = (uint8_t) k;
    for (int y = 0; y < 71; y++)
    {
        uint8_t *row = fb + y * W;
        int dy2 = 2 * y + 1 - 71;
        int by = two_f * c->fy - dy2 * c->uy;                  // the camera doesn't roll: one height per row
        if (by >= -4096) { for (int x = 0; x < 131; x++) row[x] = K; continue; }
        int bx = two_f * c->fx - dy2 * c->ux, bz = two_f * c->fz - dy2 * c->uz;
        int s = (int) (((uint32_t) c->ey << 20) / (uint32_t) -by);   // how far along the ray the board is (x 2^20): the same all along a row
        int depth = (int) (((int64_t) two_f * s) >> 8);       // distance in 1/256 square (along the view)
        int fog = 384 - depth / 13; if (fog > 256) fog = 256;
        if (fog <= 0) { for (int x = 0; x < 131; x++) row[x] = K; continue; }   // past 19 squares: the dark
        // where the row's pixels land on the board, x 65536 (1/256 square x 256): one add a pixel
        int dX = (int) (((int64_t) (2 * c->rx) * s) >> 4), dZ = (int) (((int64_t) (2 * c->rz) * s) >> 4);
        int X = (c->ex << 16) + (int) (((int64_t) (bx - 130 * c->rx) * s) >> 4), Z = (c->ez << 16) + (int) (((int64_t) (bz - 130 * c->rz) * s) >> 4);
        // the part of the row over the board (the rest is the dark table)
        int xa = 0, xb = 130;
        csSpan(X, dX, &xa, &xb); csSpan(Z, dZ, &xa, &xb);
        for (int x = 0; x < xa && x < 131; x++) row[x] = K;
        for (int x = xb + 1 < 0 ? 0 : xb + 1; x < 131; x++) row[x] = K;
        X += xa * dX; Z += xa * dZ;
        for (int x = xa; x <= xb; x++, X += dX, Z += dZ)
        {
            int xi = X >> 16, zi = Z >> 16;
            uint8_t col = K;
            if (xi > -1024 && xi < 1024 && zi > -1024 && zi < 1024)
            {
                int fx_ = (xi + 1024) >> 8, fz_ = (zi + 1024) >> 8, sq = fz_ * 8 + fx_;
                int shade = 256;
                // blob shadows (half a square wide: a piece's shadow stays on the square under its shifted middle)
                int sxq = xi - offx, szq = zi - offz;
                if (sxq > -1024 && sxq < 1024 && szq > -1024 && szq < 1024)
                {
                    int o = csOcc[((szq + 1024) >> 8) * 8 + ((sxq + 1024) >> 8)];
                    if (o)
                    {
                        const CPiece *q = &csP[o - 1];
                        int ddx = sxq - q->x, ddz = szq - q->z;
                        int e2 = (ddx * ddx >> 6) + ((ddz * ddz * 31) >> 10);   // (dx/0.5)^2 + (dz/0.36)^2, x 256
                        if (e2 < 256) shade = 90 + (166 * e2 >> 8);
                    }
                }
                for (int k = 0; k < nLoose; k++)
                {
                    const CPiece *q = &csP[loose[k]];
                    int ddx = sxq - q->x, ddz = szq - q->z;
                    if (ddx > 200 || ddx < -200 || ddz > 200 || ddz < -200) continue;
                    int e2 = (ddx * ddx >> 6) + ((ddz * ddz * 31) >> 10);
                    if (e2 < 256) { int sh = 90 + (166 * e2 >> 8); if (sh < shade) shade = sh; }
                }
                int lv = (fog * shade >> 8) * 42 >> 11; if (lv > 3) lv = 3;   // x 4.2 / 256 (a touch over: 42/2048)
                int B = B64(x, y);
                int on = lv >= 3 || (lv == 2 && ((x + y) & 1) == 0) || (lv == 1 && B < 16);
                if (on) col = ((fx_ + fz_) & 1) ? WH : GR;
                if (csHi[sq])
                {
                    if (csHi[sq] & 1)                            // the frame: yellow round the square's edge
                    {
                        int cx = xi - ((fx_ << 8) - 1024 + 128), cz = zi - ((fz_ << 8) - 1024 + 128);
                        if (cx > 97 || cx < -97 || cz > 97 || cz < -97) col = YL;
                    }
                    if ((csHi[sq] & 2) && B < (lv >= 2 ? 32 : 16)) col = YL;
                }
            }
            row[x] = col;
        }
    }
    // the pieces, far to near
    uint8_t ord[CS_MAXP]; int32_t zs[CS_MAXP]; int no = 0;
    for (int k = 0; k < csPN; k++)
    {
        int dx = csP[k].x - c->ex, dy = csP[k].y - c->ey, dz = csP[k].z - c->ez;
        int z = (dx * c->fx + dy * c->fy + dz * c->fz) >> 12;
        if (z <= 256) continue;                                   // never a piece the camera is in
        int i = no++;
        while (i > 0 && zs[i - 1] < z) { zs[i] = zs[i - 1]; ord[i] = ord[i - 1]; i--; }
        zs[i] = z; ord[i] = (uint8_t) k;
    }
    for (int n = 0; n < no; n++)
    {
        const CPiece *q = &csP[ord[n]];
        int dx = q->x - c->ex, dy = q->y - c->ey, dz = q->z - c->ez, z = zs[n];
        int sx256 = 65 * 256 + 128 + (int) ((int64_t) c->f * 256 * ((dx * c->rx + dz * c->rz) >> 12) / z);
        int sy256 = 35 * 256 + 128 - (int) ((int64_t) c->f * 256 * ((dx * c->ux + dy * c->uy + dz * c->uz) >> 12) / z);
        int kind = q->k < 0 ? -q->k : q->k, black = q->k < 0;
        int yaw = 0;
        if (kind == CP_N || kind == CP_B) yaw = ((iatan2(-dx, dz) + 16) >> 5) & 7;   // which side of it the camera sees
        int hor = (int) isqrt32((uint32_t) (dx * dx + dz * dz)), up = -dy;
        int pitch = up * 1000 < hor * 364 ? 0 : up * 1000 < hor * 810 ? 1 : 2;
        int si = CS_IDX[(((kind - 1) * 2 + black) * 8 + yaw) * 3 + pitch];
        const uint8_t *hd = CS_HEAD[si];
        int w = hd[0], h = hd[1], ax = hd[2], ay = hd[3];
        const uint8_t *rows = CS_SPR + CS_SOFF[si], *body = rows + 2 * h;
        int step = z * CS_PPU / c->f;                             // sprite px per screen px, x 256
        if (step < 16) step = 16;
        int x0 = sx256 - ax * 65536 / step, y0 = sy256 - ay * 65536 / step;   // the sprite's top left on screen, x 256
        int X0 = x0 >> 8, X1 = (x0 + w * 65536 / step) >> 8, Y0 = y0 >> 8, Y1 = (y0 + h * 65536 / step) >> 8;
        int lastRow = -1;
        for (int Y = Y0 < 0 ? 0 : Y0; Y <= Y1 && Y < 71; Y++)
        {
            int sr = ((Y * 256 + 128 - y0) * step) >> 16;
            if (sr < 0 || sr >= h) continue;
            if (sr != lastRow)                                     // unpack this sprite row
            {
                const uint8_t *p = body + (rows[2 * sr] | rows[2 * sr + 1] << 8);
                int i = 0;
                while (i < w) { uint8_t code = (uint8_t) (*p >> 5); int e = i + (*p & 31) + 1; p++; if (e > w) e = w; while (i < e) csLine[i++] = code; }
                lastRow = sr;
            }
            for (int X = X0 < 0 ? 0 : X0; X <= X1 && X < 131; X++)
            {
                int sc = ((X * 256 + 128 - x0) * step) >> 16;
                if (sc < 0 || sc >= w) continue;
                int lv = csLine[sc];
                if (lv == 4) continue;
                if (q->fade < 64 && B64(X, Y) >= q->fade) continue;    // being taken: it fades away
                int on = lv >= 3 || (lv == 2 && ((X + Y) & 1) == 0) || (lv == 1 && B64(X, Y) < 16);
                fb[Y * W + X] = on ? WH : K;
                pid[(Y + 1) * PW + X + 1] = (uint8_t) (n + 1) | (black ? 0x80 : 0);
            }
        }
    }
    // outlines: the board round a piece goes black, a farther piece behind a nearer gets a line,
    // and a black piece against black a dotted grey edge
    for (int y = 0; y < 71; y++)
    {
        const uint8_t *pr = pid + (y + 1) * PW + 1;
        uint8_t *row = fb + y * W;
        for (int x = 0; x < 131; x++)
        {
            int me = pr[x], l = pr[x - 1], r = pr[x + 1], u = pr[x - PW], d = pr[x + PW];
            if (!(me | l | r | u | d)) continue;                     // most of the screen: nothing near
            int mi = me & 0x7F;
            if (!mi) { if (row[x] != K) row[x] = K; continue; }      // the board next to a piece
            if ((l & 0x7F) > mi || (r & 0x7F) > mi || (u & 0x7F) > mi || (d & 0x7F) > mi) { row[x] = K; continue; }   // behind a nearer one
            if ((me & 0x80) && ((x + y) & 1) == 0)
            {
                int dark = (!(l & 0x7F) && x > 0 && row[x - 1] == K) || (!(r & 0x7F) && x < 130 && row[x + 1] == K)
                         || (!(u & 0x7F) && y > 0 && row[x - W] == K) || (!(d & 0x7F) && y < 70 && row[x + W] == K);
                if (dark) row[x] = WH;
            }
        }
    }
}
static void csPiecesFromGame(void)
{
    csPN = 0;
    for (int i = 0; i < 64; i++) csOcc[i] = 0;
    for (int sq = 0; sq < 64; sq++) if (csPos.b[sq])
    {
        CPiece *q = &csP[csPN++];
        q->x = (int16_t) (((sq & 7) << 8) - 1024 + 128); q->z = (int16_t) (((sq >> 3) << 8) - 1024 + 128); q->y = 0; q->k = csPos.b[sq]; q->fade = 64;
        csOcc[sq] = (uint8_t) csPN;
    }
}
static int sqX(int sq) { return ((sq & 7) << 8) - 1024 + 128; }
static int sqZ(int sq) { return ((sq >> 3) << 8) - 1024 + 128; }

// ======================================================================== the camera shots
static void shotOverview(CShot *s, int sq)                     // behind your side, leaning after the piece you're on
{
    int px = sq >= 0 ? sqX(sq) : 0, pz = sq >= 0 ? sqZ(sq) : -512;
    int tx = px / 2 + 102, tz = pz * 4 / 10 - 256 + 51;
    s->t[0] = (int16_t) tx; s->t[1] = 0; s->t[2] = (int16_t) tz;
    s->e[0] = (int16_t) (tx - 640); s->e[1] = 947; s->e[2] = (int16_t) (tz - 1178); s->f = 120;
}
static void shotFollow(CShot *s, int from, int to)             // over the piece's shoulder, looking where it goes
{
    int px = sqX(from), pz = sqZ(from), tx = sqX(to), tz = sqZ(to);
    int dx = tx - px, dz = tz - pz, l = (int) isqrt32((uint32_t) (dx * dx + dz * dz)); if (!l) { dz = 256; l = 256; }
    dx = dx * 256 / l; dz = dz * 256 / l;                      // unit (x 256)
    s->e[0] = (int16_t) (px - dx * 27 / 10 + dz * 6 / 10); s->e[1] = 435; s->e[2] = (int16_t) (pz - dz * 27 / 10 - dx * 6 / 10);
    s->t[0] = (int16_t) ((px + tx) / 2); s->t[1] = 77; s->t[2] = (int16_t) ((pz + tz) / 2); s->f = 115;
}
static void shotSide(CShot *s, int from, int to, int towardsWhite)   // the move from the side, low
{
    int px = sqX(from), pz = sqZ(from), tx = sqX(to), tz = sqZ(to);
    int mx = (px + tx) / 2, mz = (pz + tz) / 2;
    int dx = tx - px, dz = tz - pz, l = (int) isqrt32((uint32_t) (dx * dx + dz * dz)); if (!l) { dz = 256; l = 256; }
    dx = dx * 256 / l; dz = dz * 256 / l;
    int sx = dz, sz = -dx;                                     // the side
    if ((sz > 0) == towardsWhite) { sx = -sx; sz = -sz; }      // the side nearer the camera's player
    s->e[0] = (int16_t) (mx + sx * 3 + dx * 0); s->e[1] = 300; s->e[2] = (int16_t) (mz + sz * 3);
    s->t[0] = (int16_t) mx; s->t[1] = 128; s->t[2] = (int16_t) mz; s->f = 115;
}
static void shotBlack(CShot *s) { s->e[0] = 154; s->e[1] = 666; s->e[2] = 1587; s->t[0] = 77; s->t[1] = 51; s->t[2] = 0; s->f = 115; }
static void shotClose(CShot *s, int sq, int fromWhite)         // low and close on a square (a check, a capture, the end)
{
    int x = sqX(sq), z = sqZ(sq), sd = fromWhite ? -1 : 1;
    int ex = x + 435 * (x < 0 ? 1 : -1), ez = z + sd * 400;
    s->e[0] = (int16_t) ex; s->e[1] = 280; s->e[2] = (int16_t) ez;
    s->t[0] = (int16_t) x; s->t[1] = 100; s->t[2] = (int16_t) z; s->f = 120;
}

// ======================================================================== the screen (S_CHESS)
enum { CS_MENU, CS_PIECE, CS_TARGET, CS_PLAY, CS_THINK, CS_REPLY, CS_BACK, CS_OVER };
static int csPhase, csF, csN, csSel, csTgt, csNT;
static uint16_t csMoves[96]; static int csMN;
static uint16_t csMv;                                          // the move being played
static int8_t csMovedK, csTakenK; static int csTakenSq;
static CShot csFrom, csTo;
static int csAnimOn;                                           // frames are being played (20 a second)
static int chessAnimating(void) { return csAnimOn; }
static int csCheckMark;                                        // 1 check, 2 the end
static int csMine = -1;                                        // where your last move went: the camera comes back to it
static const char *const CS_LEVEL[3] = { "EASY", "NORMAL", "HARD" };
static const char *const CS_PNAME[7] = { "", "PAWN", "KNIGHT", "BISHOP", "ROOK", "QUEEN", "KING" };
static const char CS_PL[7] = { 0, 0, 'N', 'B', 'R', 'Q', 'K' };
static void csSq(char *b, int sq) { b[0] = (char) ('A' + (sq & 7)); b[1] = (char) ('1' + (sq >> 3)); b[2] = 0; }
static void csTab(int x, int y, const char *s, int fg, int right, int scale)
{
    int w = textw(s, scale) + 4;
    if (right) x -= w;
    fill(x < 0 ? 0 : x, y, w, 7 * scale + 3, K);
    text(x + 2, y + 2, s, fg, scale);
}
static void csMoveName(char *b, uint16_t m, int8_t piece, int took)   // "NF3-G5", "NXF7", "O-O", "E8=Q"
{
    int fr = m & 63, to = m >> 6 & 63, k = m >> 12, kind = piece < 0 ? -piece : piece, n = 0;
    if (k == 3) { const char *c = (to & 7) == 6 ? "O-O" : "O-O-O"; while (*c) b[n++] = *c++; b[n] = 0; return; }
    if (CS_PL[kind]) b[n++] = CS_PL[kind];
    else if (took) b[n++] = (char) ('A' + (fr & 7));
    if (took) b[n++] = 'X';
    csSq(b + n, to); n += 2;
    if (k == 1) { b[n++] = '='; b[n++] = 'Q'; }
    b[n] = 0;
}
static int csMovable(int *list)                                // your pieces that have a move, left to right, near to far
{
    int n = 0;
    for (int sq = 0; sq < 64; sq++) if (csPos.b[sq] > 0)
        for (int i = 0; i < csMN; i++) if ((csMoves[i] & 63) == sq) { list[n++] = sq; break; }
    return n;
}
static int csTargets(int from, int *list) { int n = 0; for (int i = 0; i < csMN; i++) if ((csMoves[i] & 63) == from) list[n++] = csMoves[i] >> 6 & 63; return n; }
// camera moves: FULL as designed, SHORT half the frames (the default: half the work), OFF one frame (a cut)
static int csFrames(int n) { int m = cg.cam == 1 ? n : cg.cam == 2 ? 1 : (n + 1) / 2; return m < 1 ? 1 : m; }
static void csAnim(int phase, int frames) { csPhase = phase; csF = 0; csN = csFrames(frames); csAnimOn = 1; }
static void csHumanTurn(int from)                              // back to you: your moves, the camera on the piece you were on
{
    csMN = csLegal(&csPos, csMoves);
    int L[16]; int n = csMovable(L);
    csSel = 0;
    for (int i = 0; i < n; i++) if (L[i] == from) csSel = i;
    if (from < 0) for (int i = 0; i < n; i++) if (L[i] == 12) csSel = i;   // the king's pawn first
}
static int csRow;                                              // the menu's line
static int csMenuRows(int *r)                                  // 0 play / go on, 1 new game, 2 level, 3 camera moves
{
    int n = 0; r[n++] = 0; if (cg.state == 1) r[n++] = 1; r[n++] = 2; r[n++] = 3; return n;
}
static void chessOpen(void)
{
    csRow = 0;
    csLoad();
    csPhase = CS_MENU; csAnimOn = 0;
    scr = S_CHESS; scrIdle = 0; gameAt = uSec; uiDirty = 1;
}
static void chessGamesCard(void)                               // the GAMES face on CHESS: this hour's position
{
    int hc = hh % 12; if (!hc) hc = 12;
    art(A39_CHESS0 + hc - 1);
    tabT(0, 0, "CHESS >", K, WH);
    tabBR(cg.state == 1 ? "GO ON" : "PLAY");
}
static int csSelSq(void) { int L[16]; int n = csMovable(L); return n ? L[csSel % n] : -1; }
static void csStartPlay(int from, int to)
{
    for (int i = 0; i < csMN; i++) if ((csMoves[i] & 63) == from && (csMoves[i] >> 6 & 63) == to) csMv = csMoves[i];
    csMovedK = csPos.b[from];
    csTakenSq = (csMv >> 12) == 2 ? to - 8 : to; csTakenK = csPos.b[csTakenSq];
    shotFollow(&csFrom, from, to);
    if (csTakenK) shotClose(&csTo, to, 1); else shotSide(&csTo, from, to, 1);   // a capture: close on where it lands
    csCheckMark = 0;
    csAnim(CS_PLAY, 14);
}
static void csAfterMove(int mover)                             // a move played: check, the end, or the other side's turn
{
    int out = csOutcome();
    if (out) { cg.state = 2; cg.result = (uint8_t) out; cgSeal(); csCheckMark = 2; }
    else if (csInCheck(&csPos, csPos.side)) csCheckMark = 1;
    (void) mover;
}
static void chessButton(int b)                                 // 0 LIGHT, 1 MODE, 2 24HR
{
    gameAt = uSec;
    if (csAnimOn) return;                                      // a camera move plays out first
    int L[16], n;
    switch (csPhase)
    {
    case CS_MENU:                                              // LIGHT the next line, 24HR does it, MODE leaves
    {
        int rows[4]; int nr = csMenuRows(rows), r = rows[csRow % nr];
        if (b == 0) { csRow = (csRow + 1) % nr; break; }
        if (b == 1) { scr = S_NONE; break; }
        if (r == 2) { cg.level = (uint8_t) ((cg.level + 1) % 3); cgSeal(); break; }
        if (r == 3) { static const uint8_t NEXT[3] = { 2, 0, 1 }; cg.cam = NEXT[cg.cam]; cgSeal(); break; }   // short -> off -> full
        if (r == 1 || cg.state != 1) { csNew(); csLoad(); csMine = -1; csRow = 0; }
        {
            if (csPos.side < 0) { CShot o; shotOverview(&o, -1); csFrom = o; shotBlack(&csTo); csAnim(CS_THINK, 16); break; }
            csHumanTurn(csMine);
            shotOverview(&csFrom, -1); shotOverview(&csTo, csSelSq()); csAnim(CS_PIECE, 8);
        }
        break;
    }
    case CS_PIECE:
        n = csMovable(L);
        if (!n) break;
        if (b == 0) { int old = L[csSel % n]; csSel = (csSel + 1) % n; shotOverview(&csFrom, old); shotOverview(&csTo, L[csSel]); csAnim(CS_PIECE, 6); }
        else if (b == 2) { int f = L[csSel % n], T[28]; int nt = csTargets(f, T); csTgt = 0; csNT = nt; shotOverview(&csFrom, f); shotFollow(&csTo, f, T[0]); csAnim(CS_TARGET, 10); }
        else if (b == 1) csPhase = CS_MENU;
        break;
    case CS_TARGET:
    {
        int f = csSelSq(), T[28]; int nt = csTargets(f, T);
        if (b == 0) { csTgt = (csTgt + 1) % nt; CShot a; shotFollow(&a, f, T[(csTgt + nt - 1) % nt]); csFrom = a; shotFollow(&csTo, f, T[csTgt]); csAnim(CS_TARGET, 5); }
        else if (b == 2) csStartPlay(f, T[csTgt]);
        else if (b == 1) { shotFollow(&csFrom, f, T[csTgt]); shotOverview(&csTo, f); csAnim(CS_PIECE, 8); }
        break;
    }
    case CS_OVER:
        if (b == 2) { csNew(); csLoad(); csHumanTurn(-1); shotOverview(&csFrom, -1); shotOverview(&csTo, csSelSq()); csAnim(CS_PIECE, 8); }
        else if (b == 1) csPhase = CS_MENU;
        break;
    }
    uiDirty = 1;
}
static void csStep(void)                                       // one frame on: what the end of a camera move leads to
{
    if (!csAnimOn) return;
    csF += animStep;
    if (csF < csN) return;
    csF = csN;
    uiDirty = 1;                                               // the resting picture right away (and kept, see drawChess)
    switch (csPhase)
    {
    case CS_PIECE: case CS_TARGET: csAnimOn = 0; break;
    case CS_PLAY:
        csMine = csMv >> 6 & 63;
        csPlay(csMv); csAfterMove(1);
        if (csCheckMark == 2) { csFrom = csTo; shotClose(&csTo, cg.result == 1 ? csKingSq(csPos.b, -1) : csMine, 1); csAnim(CS_OVER, 12); break; }
        csFrom = csTo; shotBlack(&csTo); csAnim(CS_THINK, 16);
        break;
    case CS_THINK:
    {
        int to = csMv >> 6 & 63;
        csMovedK = csPos.b[csMv & 63];
        csTakenSq = (csMv >> 12) == 2 ? to + 8 : to; csTakenK = csPos.b[csTakenSq];
        csFrom = csTo; csAnim(CS_REPLY, 12);
        break;
    }
    case CS_REPLY:
        csPlay(csMv); csAfterMove(-1);
        if (csCheckMark == 2) { csFrom = csTo; shotClose(&csTo, cg.result == 2 ? csKingSq(csPos.b, 1) : csMv >> 6 & 63, 1); csAnim(CS_OVER, 12); break; }
        csHumanTurn(csMine);
        csFrom = csTo;
        if (csCheckMark == 1) shotClose(&csTo, csKingSq(csPos.b, 1), 1); else shotOverview(&csTo, csSelSq());
        csAnim(CS_BACK, 14);
        break;
    case CS_BACK:
        if (csCheckMark == 1) { csCheckMark = 0; csFrom = csTo; shotOverview(&csTo, csSelSq()); csAnim(CS_PIECE, 12); break; }
        csPhase = CS_PIECE; csAnimOn = 0; break;
    case CS_OVER: csAnimOn = 0; break;
    }
}
static uint32_t csSnapKey;
static void drawChessFresh(void);
static void drawChess(void)                                    // a resting screen is kept in snap: the minute's redraw is a copy
{
    typedef uint32_t __attribute__((may_alias)) u32s;
    uint32_t key = cg.sum ^ (uint32_t) csPhase * 0x9E3779B1u ^ (uint32_t) (csSel * 7919 + csTgt * 104729 + csRow * 31) ^ (uint32_t) csCheckMark << 28;
    if (!csAnimOn && csSnapOk && key == csSnapKey) { fitNative = 2; for (int i = 0; i < W * H / 4; i++) ((u32s *) fb)[i] = ((const u32s *) snap)[i]; return; }
    drawChessFresh();
    if (!csAnimOn) { for (int i = 0; i < W * H / 4; i++) ((u32s *) snap)[i] = ((const u32s *) fb)[i]; csSnapOk = 1; csSnapKey = key; ctCacheSc = -1; snapGames = 0; }
}
static void drawChessFresh(void)
{
    CCam c;
    int t256 = csAnimOn && csN > 1 ? csF * 256 / csN : 256;   // a cut (camera moves OFF): straight to where it goes
    // the watch thinks on the first frame of its turn (a node budget: a fraction of a second)
    if (csPhase == CS_THINK && csF == 0 && csAnimOn) { csSeed ^= (uint32_t) uSec * 2654435761u; csMv = csThink(&csPos, cg.level); }
    shotBlend(&c, &csFrom, &csTo, t256);
    csPiecesFromGame();
    for (int i = 0; i < 64; i++) csHi[i] = 0;
    char b[24];
    if (csPhase == CS_MENU)
    {
        CShot s; shotOverview(&s, -1); shotBlend(&c, &s, &s, 256);
        csDraw(&c);
        csTab(0, 0, "CHESS", WH, 0, 1);
        if (cg.state == 1) { char *e = cat(b, "MOVE "); catN(e, cg.moveNo, 1); csTab(131, 0, b, WH, 1, 1); }
        static const char *const CAM[3] = { "SHORT", "FULL", "OFF" };
        int rows[4]; int nr = csMenuRows(rows);
        for (int i = 0; i < nr; i++)
        {
            char *e = cat(b, i == csRow % nr ? "> " : "  ");
            switch (rows[i])
            {
            case 0: cat(e, cg.state == 1 ? "GO ON" : "PLAY"); break;
            case 1: cat(e, "NEW GAME"); break;
            case 2: e = cat(e, "LEVEL "); cat(e, CS_LEVEL[cg.level]); break;
            default: e = cat(e, "CAMERA "); cat(e, CAM[cg.cam]); break;
            }
            csTab(0, 14 + i * 11, b, i == csRow % nr ? YL : WH, 0, 1);
        }
        csTab(131, 61, "LIGHT NEXT 24HR OK", WH, 1, 1);
        return;
    }
    if (csPhase == CS_PIECE || csPhase == CS_TARGET)
    {
        int f = csSelSq();
        if (f >= 0) csHi[f] |= 1;
        if (csPhase == CS_TARGET && (!csAnimOn || csF > csN / 2))
        {
            int T[28]; int nt = csTargets(f, T);
            for (int i = 0; i < nt; i++) csHi[T[i]] |= 2;
            if (!csAnimOn || csF > csN * 3 / 4) { csHi[T[csTgt % nt]] = 1; csHi[f] &= (uint8_t) ~1; }
        }
    }
    if (csPhase == CS_OVER && cg.result != 3 && (!csAnimOn || csF > csN / 2))   // the mated king's square
    {
        int k = csKingSq(csPos.b, cg.result == 1 ? -1 : 1);
        if (k >= 0) csHi[k] = 1;
    }
    int from = csMv & 63, to = csMv >> 6 & 63;
    if ((csPhase == CS_PLAY || csPhase == CS_REPLY) && csAnimOn)
    {
        int t = csEase(t256);
        int mover = csOcc[from] - 1;
        for (int k = 0; k < csPN; k++)
        {
            CPiece *q = &csP[k];
            if (k == mover)                                       // the piece on its way: a knight jumps, the rest glide
            {
                q->x = (int16_t) (sqX(from) + (sqX(to) - sqX(from)) * t / 256); q->z = (int16_t) (sqZ(from) + (sqZ(to) - sqZ(from)) * t / 256);
                int kind = q->k < 0 ? -q->k : q->k;
                q->y = (int16_t) (cfSin(t256 / 2) * (kind == CP_N ? 230 : 40) / 1024);
                q->fade = CS_LOOSE;                               // its shadow travels with it
                csOcc[from] = 0;
            }
        }
        if (csTakenK && csOcc[csTakenSq])
        {
            CPiece *q = &csP[csOcc[csTakenSq] - 1];
            int fade = 64 - t256 * 64 / 200; if (fade < 0) fade = 0;   // the taken piece fades out as the mover lands
            if (t256 > 120) q->fade = (uint8_t) fade;
        }
        if ((csMv >> 12) == 3)                                    // castling: the rook comes along
        {
            int base = from & 56, rf = (to & 7) == 6 ? base + 7 : base, rt = (to & 7) == 6 ? base + 5 : base + 3;
            if (csOcc[rf]) { CPiece *q = &csP[csOcc[rf] - 1]; q->x = (int16_t) (sqX(rf) + (sqX(rt) - sqX(rf)) * t / 256); }
        }
    }
    csDraw(&c);
    // the words
    if (csPhase == CS_PIECE || csPhase == CS_TARGET)
    {
        int f = csSelSq();
        if (csPhase == CS_PIECE)
        {
            csTab(0, 0, "YOUR MOVE", WH, 0, 1);
            if (f >= 0) { char *e = cat(b, CS_PNAME[csPos.b[f]]); e = cat(e, " "); csSq(e, f); csTab(0, 61, b, WH, 0, 1); }
            csTab(131, 61, "LIGHT NEXT", WH, 1, 1);
        }
        else
        {
            int T[28]; int nt = csTargets(f, T);
            b[0] = CS_PL[csPos.b[f]] ? CS_PL[csPos.b[f]] : 'P'; csSq(b + 1, f); csTab(0, 0, b, WH, 0, 1);
            char *e = cat(b, "TO "); csSq(e, T[csTgt % nt]); csTab(0, 61, b, WH, 0, 1);
            csTab(131, 61, "24HR PLAY", WH, 1, 1);
        }
        if (csCheckMark == 1 || csInCheck(&csPos, 1)) csTab(131, 0, "CHECK", YL, 1, 1);
    }
    else if (csPhase == CS_PLAY || csPhase == CS_REPLY)
    {
        csMoveName(b, csMv, csMovedK, csTakenK != 0);
        if (csPhase == CS_REPLY) { char t2[24]; char *e = cat(t2, "..."); cat(e, b); csTab(0, 0, t2, WH, 0, 1); }
        else csTab(0, 0, b, WH, 0, 1);
    }
    else if (csPhase == CS_THINK)
    {
        char *e = cat(b, "THINKING"); int d = csF / 4 % 4; while (d--) *e++ = '.'; *e = 0;
        csTab(0, 0, b, WH, 0, 1);
    }
    else if (csPhase == CS_BACK)
    {
        if (csCheckMark == 1) csTab(131, 0, "CHECK", YL, 1, 2);
        else csTab(0, 0, "YOUR MOVE", WH, 0, 1);
    }
    else if (csPhase == CS_OVER)
    {
        if (!csAnimOn || csF > csN / 2)
        {
            csTab(0, 0, cg.result == 3 ? "DRAW" : "CHECKMATE", YL, 0, 1);
            csTab(131, 61, cg.result == 1 ? "1-0  YOU WIN" : cg.result == 2 ? "0-1  WATCH WINS" : "1/2", WH, 1, 1);
            if (!csAnimOn) csTab(131, 0, "24HR AGAIN", WH, 1, 1);
        }
    }
}

// ---- the CHESS face's entrance: the camera comes down from above the board into this hour's view
static int chessIntroFrames(void) { return cg.magic != CS_MAGIC || cg.cam == 0 ? 11 : cg.cam == 1 ? 22 : 0; }   // follows the camera setting
static void chessIntro(int h, int f)                          // frame f of 16 (then the picture dissolves in)
{
    CShot a = { { 77, 1587, -922 }, { 77, 0, 154 }, 100 }, b = { { -474, 320, -589 }, { 64, 128, 282 }, 125 };
    CCam c;
    int t = f * 256 / 15;
    // swing round a little as it comes down
    int tt = csEase(t), ang = (256 - tt) * 49 / 256;              // 1.2 rad = 49 / 256 turn
    CShot m;
    for (int i = 0; i < 3; i++) { m.e[i] = (int16_t) (a.e[i] + (b.e[i] - a.e[i]) * tt / 256); m.t[i] = (int16_t) (a.t[i] + (b.t[i] - a.t[i]) * tt / 256); }
    m.f = (int16_t) (a.f + (b.f - a.f) * tt / 256);
    int ex = (m.e[0] * cfCos(ang) - m.e[2] * cfSin(ang)) / 1024, ez = (m.e[0] * cfSin(ang) + m.e[2] * cfCos(ang)) / 1024;
    camMake(&c, ex, m.e[1], ez, m.t[0], m.t[1], m.t[2], m.f);
    csPN = 0;
    for (int i = 0; i < 64; i++) { csOcc[i] = 0; csHi[i] = 0; }
    for (int i = 0; i < 6; i++)
    {
        const int16_t *p = CS_SCENE[h - 1][i];
        if (p[0] == 255) break;
        CPiece *q = &csP[csPN++];
        q->k = (int8_t) ((p[0] + 1) * (p[1] ? -1 : 1)); q->x = p[2]; q->z = p[3]; q->y = 0; q->fade = CS_LOOSE;   // off the squares: shadows from the list
    }
    csDraw(&c);
}
#endif
