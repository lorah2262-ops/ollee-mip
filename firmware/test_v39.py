"""v3.9 tests: the 14 art faces (the 90s screens, the painted scenes, CHESS), Card Time's 12 o'clock king,
the longer MODE order, and that the new faces cost no more battery than the old ones and leave Bluetooth
alone. Runs on the mock radio core in emu_v2.py.
Run after build: ./build.sh sim_v2 -DSIM_NOWIN -DFASTSIM"""
import datetime as dt, struct, sys
from emu_v2 import run, save, SYMS

results = []
def check(name, ok, info=''):
    ok = bool(ok); results.append(ok)
    print(f"[{'PASS' if ok else 'FAIL'}] {name}  {info}", flush=True)

T0 = dt.datetime(2026, 12, 7, 8, 15, 10)            # a Monday
M_, L_, A_ = 1, 2, 4
def btn(*presses, bt=False):
    def f(ms):
        v = 4 if bt and 2000 <= ms < 5500 else 0
        for a, b, bits in presses:
            if a <= ms < b: v |= bits
        return v
    return f
def phone(*writes, start=9000, gap=400):
    ph = [(start, 'connect', None)]; t = start + 600
    for w in writes: ph.append((t, 'write', w)); t += gap
    return ph
def onface(f): return {0x40002854: struct.pack('<I', 0xA5000000 | f << 8 | 1)}
def m(st, name, n=4): return st['mem'](SYMS[name], n)
S_QR = 8
NAMES = ['VECTOR', 'CAMCORDER', 'NIGHT DRIVE', 'DISC', 'DESKTOP', 'OFFLINE', 'CRT', 'ATELIER', 'LUCKY', 'MOON', 'NIGHT SKY', 'BLOOM', 'STAMP', 'CHESS']
F0 = 17
def win(p): return [row[2:133] for row in p[1:72]]    # what the case window shows
shots = []

# ---------------- each face draws, and differs from the others
pics = {}
for k, nm in enumerate(NAMES):
    st = run(rtc=T0, ram=onface(F0 + k), max_ms=3500)
    w = win(st['panel']); cols = set(v for row in w for v in row)
    pics[nm] = w
    check('%s (%d): drawn, %d colours' % (nm, F0 + k, len(cols)), m(st, 'face') == F0 + k and len(cols) >= 2 and not st['err'], str(st['err']))
    shots.append(st['panel'])
check('the 14 pictures all differ', len(set(str(v) for v in pics.values())) == 14)

# ---------------- the phone's lines, 12-hour time
BT = btn(bt=True)
V = [b'V\x00227C CLOUDY', b'V\x0110:30 LAB EXAM', b'V\x0376%', b'V\x0460%', b'H\x00']
T1 = dt.datetime(2026, 12, 7, 20, 15, 10)
for f in (F0, F0 + 1, F0 + 4, F0 + 10):
    a = run(rtc=T1, button=BT, phone=phone(*V, b'F' + bytes([f])), max_ms=13500)
    b = run(rtc=T1, button=BT, phone=phone(b'H\x00', b'F' + bytes([f])), max_ms=13500)
    check('%s shows the phone\'s lines (weather, next event, batteries) in 12-hour time' % NAMES[f - F0], m(a, 'face') == f and m(a, 'h24') == 0 and win(a['panel']) != win(b['panel']))
    shots.append(a['panel'])

# ---------------- the hour picks the scene
for f, nm in ((F0 + 8, 'LUCKY'), (F0 + 13, 'CHESS')):
    a = run(rtc=dt.datetime(2026, 12, 7, 8, 15, 10), ram=onface(f), max_ms=3500)
    b = run(rtc=dt.datetime(2026, 12, 7, 20, 15, 10), ram=onface(f), max_ms=3500)
    c = run(rtc=dt.datetime(2026, 12, 7, 12, 15, 10), ram=onface(f), max_ms=3500)
    pa, pb, pc = win(a['panel']), win(b['panel']), win(c['panel'])
    same = sum(pa[y][x] == pb[y][x] for y in range(71) for x in range(70))    # left of the time
    check('%s: 8 and 20 o\'clock are the same scene, 12 another' % nm, same == 71 * 70 and pc != pa)
    if nm == 'CHESS': shots.append(c['panel'])
# MOON: a full moon and a new one
full = run(rtc=dt.datetime(2026, 12, 24, 4, 0, 10), ram=onface(F0 + 9), max_ms=3500)
new = run(rtc=dt.datetime(2026, 12, 9, 10, 0, 10), ram=onface(F0 + 9), max_ms=3500)
lit = lambda st: sum(v == 7 for row in win(st['panel'])[8:69] for v in row[66:127])
check('MOON: 24 Dec 2026 is near full, 9 Dec near new (%d vs %d lit pixels)' % (lit(full), lit(new)), lit(full) > 1500 and lit(new) < 150)
shots.append(full['panel'])

# ---------------- Card Time: 12 o'clock is the king
ct = run(rtc=dt.datetime(2026, 12, 7, 12, 30, 10), ram=onface(5), max_ms=6000)
shots.append(ct['panel'])
check('CARD TIME at 12:30 deals (the king: see v39_screens.png)', m(ct, 'face') == 5 and not ct['err'])

# ---------------- MODE order: 56 ids
ids = list(range(0, 31)) + list(range(32, 40))
st = run(rtc=T0, button=btn(bt=True), phone=phone(b'R' + bytes(ids)), max_ms=11000)
check("'R' with 39 ids (32 was the limit): all kept", b'OK R 39' in st['c2']['notifies'], str(st['c2']['notifies'][-2:]))
order = [29, 30, 3]
st = run(rtc=T0, ram=onface(30), button=btn((12000, 12150, M_), bt=True), phone=phone(b'R' + bytes(list(range(0, 29)) + order)), max_ms=13000)
check("... MODE follows it past the 32nd id (CHESS -> ANALOG)", m(st, 'face') == 3, 'face %d' % m(st, 'face'))
# a 3.8 store's order is kept and the new faces put after it
CF = SYMS['cf']; size = 0x2f1c
b = bytearray(size); b[0:4] = struct.pack('<I', 0x43466333)
no = 24; b[no] = 3; b[no + 4:no + 7] = bytes([0, 5, 10])
h = 2166136261
for x in b[8:]: h = ((h ^ x) * 16777619) & 0xFFFFFFFF
b[4:8] = struct.pack('<I', h)
st = run(rtc=T0, ram={CF: bytes(b), 0x40002854: struct.pack('<I', 0xA5000000 | 10 << 8 | 1)}, button=lambda t: 1 if 4000 <= t < 4150 else 0, max_ms=5000)
mo = st['read'](SYMS['mord'], 0x44)
check('3.8 -> 3.9: the order CASIO, CARD TIME, F-91W is kept, the 14 new faces after it (F-91W -> VECTOR)', m(st, 'face') == F0 and mo[8] == 17 and list(mo[12:16]) == [0, 5, 10, 17], 'face %d order %s' % (m(st, 'face'), list(mo[12:20])))

# ---------------- CHESS: the entrance and the game
def tap(t, bits, n=120): return (t, t + n, bits)
CG = SYMS['cg']
def cgv(st, off, n=1): return st['mem'](CG + off, n)
a = run(rtc=T0, ram=onface(F0 + 12), button=btn(tap(3000, M_)), max_ms=3500, count=True)
mid = a['panel']
a = run(rtc=T0, ram=onface(F0 + 12), button=btn(tap(3000, M_)), max_ms=7000, count=True)
b = run(rtc=T0, ram=onface(F0 + 13), max_ms=7000)
check('CHESS: MODE onto it plays the camera coming in (%d lines), then rests on the painted scene' % a['lines_sent'], m(a, 'face') == F0 + 13 and win(mid) != win(a['panel']) and win(a['panel'])[30:] == win(b['panel'])[30:] and a['lines_sent'] > 600)
shots.append(mid)
st = run(rtc=T0, ram=onface(F0 + 13), button=btn(tap(3000, A_)), max_ms=5000)
check('... 24HR on the CHESS face does nothing (the game is played from GAMES)', m(st, 'scr') == 0 and m(st, 'face') == F0 + 13)
GO = [tap(3000, L_), tap(3500, L_), tap(4000, L_), tap(4500, L_)]          # GAMES: LIGHT to the fifth game, CHESS
def game(*more, cam=None):
    pre = GO + [tap(5500, A_)]                                              # 24HR: the chess menu
    t = 6500
    if cam is not None:                                                     # LIGHT to CAMERA, 24HR until it says so, LIGHT back to PLAY
        pre += [tap(t, L_), tap(t + 500, L_)]; t += 1000
        for _ in range(cam): pre.append(tap(t, A_)); t += 500
        pre.append(tap(t, L_)); t += 500
    pre += [tap(t, A_), tap(t + 2500, A_), tap(t + 4500, A_)]               # PLAY, pick (e2), play (its first square)
    return pre + list(more), t + 4500
pr, tEnd = game()
st = run(rtc=T0, ram=onface(15), button=btn(*pr), max_ms=tEnd + 12000, count=True)
check('GAMES -> CHESS -> PLAY: your pawn moves, the watch answers (move 2, white to play, camera moves SHORT)', m(st, 'scr') == 11 and cgv(st, 82, 2) == 2 and cgv(st, 72) == 1 and cgv(st, 79) >= 32 and cgv(st, 76) == 1 and cgv(st, 81) == 0 and not st['err'] and st['wdog_bite'] is None,
      'move %d side %d last %d-%d cam %d err %s' % (cgv(st, 82, 2), cgv(st, 72), cgv(st, 78), cgv(st, 79), cgv(st, 81), st['err']))
shots.append(st['panel'])
def moveCost(cam):
    pr, tEnd = game(cam=cam)
    a = run(rtc=T0, ram=onface(15), button=btn(*pr[:-1]), max_ms=tEnd - 100, count=True)   # all but the move
    b = run(rtc=T0, ram=onface(15), button=btn(*pr), max_ms=tEnd + 12000, count=True)
    return (b['insns'] - a['insns']) / 1e6, cgv(b, 82, 2), cgv(b, 81)
cs, ms_, c0 = moveCost(None); cf, mf, c1 = moveCost(2); co, mo, c2 = moveCost(1)
check('camera moves: a move and the reply cost %.0fM instructions SHORT, %.0fM FULL, %.0fM OFF' % (cs, cf, co), c0 == 0 and c1 == 1 and c2 == 2 and ms_ == mf == mo == 2 and co < cs < cf and cs < cf * 0.7 and co < cf * 0.25)
pr, tEnd = game()
a = run(rtc=T0, ram=onface(15), button=btn(*pr), max_ms=tEnd + 13000, count=True); b = run(rtc=T0, ram=onface(15), button=btn(*pr), max_ms=tEnd + 73000, count=True)
check('... then the screen rests: %d lines in a minute, %.1fk instr/s' % (b['lines_sent'] - a['lines_sent'], (b['insns'] - a['insns']) / 60e3), b['lines_sent'] - a['lines_sent'] < 80 and (b['insns'] - a['insns']) / 60 < 15000)
st = run(rtc=T0, ram=onface(15), button=btn(tap(6500, L_), tap(7000, L_), tap(7500, L_), tap(8000, L_), tap(9500, A_), tap(10500, A_), tap(13000, A_), tap(15000, A_), bt=True),
         phone=phone(b'S', start=8800) + [(15500, 'write', b'S'), (16500, 'write', b'S'), (18000, 'write', b'S'), (20500, 'write', b'S')], max_ms=27000)
c = st['c2']['notifies']
check('... with Bluetooth on: the phone is answered through a move and the watch thinking (%d answers)' % sum(x.startswith(b'S|3.9') for x in c), sum(x.startswith(b'S|3.9') for x in c) >= 3 and cgv(st, 82, 2) == 2 and st['reset'] is None and st['wdog_bite'] is None, 'move %d' % cgv(st, 82, 2))

# ---------------- battery and Bluetooth
a = run(rtc=T0, ram=onface(0), max_ms=70000, count=True); b = run(rtc=T0, ram=onface(0), max_ms=130000, count=True)
casio = (b['insns'] - a['insns']) / 60
print('   (CASIO at rest for comparison: %.1fk instr/s)' % (casio / 1e3))
for k, nm in enumerate(NAMES):
    a = run(rtc=T0, ram=onface(F0 + k), max_ms=70000, count=True); b = run(rtc=T0, ram=onface(F0 + k), max_ms=130000, count=True)
    r = (b['insns'] - a['insns']) / 60
    check('%s at rest: %.1fk instr/s (less than CASIO), %d lines a minute' % (nm, r / 1e3, b['lines_sent'] - a['lines_sent']), r < casio and b['lines_sent'] - a['lines_sent'] <= 71)
st = run(rtc=T0, button=btn(bt=True), phone=phone(*V, b'F' + bytes([F0 + 13]), b'S'), max_ms=40000)
check('Bluetooth on, linked, on CHESS with the phone\'s lines: sleeps between radio events (%d sleeps), answers S' % st['sleeps'],
      st['sleeps'] > 25 and not st['err'] and st['wdog_bite'] is None and st['reset'] is None and any(x.startswith(b'S|3.9') for x in st['c2']['notifies']), str(st['err']))

# ---------------- 3.9 battery: no LED, static screens drawn on a press only, the clock untouched
def note(h, mi, app, title, body): return b'N' + bytes([h, mi, 0]) + app.encode() + b'\x1f' + title.encode() + b'\x1f' + body.encode()
def cost(start, end, **kw):
    a = run(rtc=T0, max_ms=start, count=True, **kw); b = run(rtc=T0, max_ms=end, count=True, **kw)
    return b['insns'] - a['insns'], b['mem'](SYMS['awakeMs'], 4) - a['mem'](SYMS['awakeMs'], 4), b
def ledOn(st): return [x for x in st['led'] if x[1] >> 16 & 7]
NP = [(9000, 'connect', None), (10000, 'write', note(8, 15, 'Messenger', 'Mika', 'See you at the lab later, bring the slides'))]
i, aw, st = cost(9900, 50000, ram=onface(0), button=btn(bt=True), phone=NP)
check('a notification: shown, gone after its 20 s, no LED; the next 40 s cost %.1fM instructions' % (i / 1e6), m(st, 'noteOn', 1) == 0 and not ledOn(st) and i < 18e6, str(ledOn(st)[:3]))
i, aw, st = cost(2900, 13000, ram=onface(0), button=btn((3000, 3150, L_)))
check('LIGHT pressed on a face: no LED, awake %d ms in the next 10 s' % aw, not ledOn(st) and aw < 120)
i, aw, st = cost(2900, 63000, ram=onface(0), button=btn((3000, 4500, L_)))
check('QR wallet open a minute (drawn once, not every second): %.1fM instructions' % (i / 1e6), m(st, 'scr') == S_QR and i < 6e6)
i, aw, st = cost(2900, 23000, ram=onface(11), button=btn(tap(3000, A_)))
check('PULSE menu open 20 s: %.1fM instructions' % (i / 1e6), m(st, 'scr') == 1 and i < 3e6)
st = run(rtc=T0, ram=onface(11), button=btn(tap(3000, A_)), max_ms=200000)
check('... the menu still closes by itself (timeouts counted once a second)', m(st, 'scr') == 0, 'scr %d' % m(st, 'scr'))

save(shots, 'v39_screens.png')
fails = results.count(False)
print('ALL PASS' if not fails else '%d FAILED' % fails)
sys.exit(1 if fails else 0)
