"""v3.8 tests: the time tools (stopwatch, timers, alarms), the games, the data bank, and that none of it
costs battery at rest or gets in Bluetooth's way. Runs on the mock radio core in emu_v2.py.
Run after build: ./build.sh sim_v2 -DSIM_NOWIN -DFASTSIM"""
import datetime as dt, struct, sys
from emu_v2 import run, save, SYMS

results = []
def check(name, ok, info=''):
    ok = bool(ok); results.append(ok)
    print(f"[{'PASS' if ok else 'FAIL'}] {name}  {info}", flush=True)

T0 = dt.datetime(2026, 12, 6, 8, 15, 10)           # a Sunday
M_, L_, A_ = 1, 2, 4                               # MODE, LIGHT, 24HR
def tap(t, bits, n=150): return (t, t + n, bits)
def btn(*presses, bt=False):
    def f(ms):
        v = 4 if bt and 2000 <= ms < 5500 else 0
        for a, b, bits in presses:
            if a <= ms < b: v |= bits
        return v
    return f
def phone(*writes, start=9000, gap=400):
    ph = [(start, 'connect', None)]; t = start + 600
    for w in writes:
        if isinstance(w, tuple): t = w[0]; w = w[1]
        ph.append((t, 'write', w)); t += gap
    return ph
def onface(f): return {0x40002854: struct.pack('<I', 0xA5000000 | f << 8 | 1)}
def m(st, name, n=4): return st['mem'](SYMS[name], n)
def ms_(st, name, n=1): v = st['mem'](SYMS[name], n); return v - (1 << 8 * n) if v >> (8 * n - 1) else v
TT, GS, DB = SYMS['tt'], SYMS['gs'], SYMS['db']
def tt(st, off, n=4): return st['mem'](TT + off, n)
def tname(st, i): return st['read'](TT + 56 + i * 24, 8).split(b'\0')[0].decode()
def status(st): r = [x for x in st['c2']['notifies'] if x.startswith(b'S|')]; return r[-1].split(b'|') if r else []
def led_colour(st, after):                          # the LED pins (active low) seen on after `after` ms: a set of colours
    pins = [1, 1, 1]; seen = set()
    for t, v in st['led']:
        for p in range(3):
            if v >> p & 1: pins[p] = 1
            if v >> (p + 16) & 1: pins[p] = 0
        if t >= after:
            c = (0 if pins[0] else 4) | (0 if pins[1] else 2) | (0 if pins[2] else 1)
            if c: seen.add(c)
    return seen
S_GAME, S_ALERT, S_QR = 9, 10, 8
F_STOP, F_TIMER, F_ALARM, F_GAMES, F_DATA = 12, 13, 14, 15, 16
shots = {}

# ---------------- stopwatch
st = run(rtc=T0, ram=onface(F_STOP), button=btn(tap(3000, A_), tap(15000, A_)), max_ms=16000)
acc = tt(st, 20)
check('ST: 24HR starts, 24HR stops 12.0 s later (to the ms, from the RTC)', abs(acc - 12000) <= 20 and tt(st, 11, 1) == 0, 'acc=%d ms' % acc)
shots['st_stop'] = st['panel']
st = run(rtc=T0, ram=onface(F_STOP), button=btn(tap(3000, A_), tap(8000, L_), tap(11000, L_)), max_ms=12500)
check('... LIGHT while running = a lap (5.0 s, then 3.0 s), it keeps running, SPL shows', tt(st, 28) == 2 and abs(tt(st, 32) - 3000) <= 20 and abs(tt(st, 36) - 5000) <= 20 and tt(st, 11, 1) == 1, 'laps %d %d %d' % (tt(st, 28), tt(st, 32), tt(st, 36)))
shots['st_split'] = st['panel']
st = run(rtc=T0, ram=onface(F_STOP), button=btn(tap(3000, A_), tap(6000, A_), tap(8000, L_)), max_ms=9000)
check('... stopped, LIGHT resets it', tt(st, 20) == 0 and tt(st, 28) == 0)
st = run(rtc=T0, ram=onface(F_STOP), button=btn(tap(3000, A_), (6000, 7400, L_)), max_ms=8000)
check('... holding LIGHT 1.2 s still opens the QR wallet (and takes no lap)', m(st, 'scr') == S_QR and tt(st, 28) == 0)
st = run(rtc=T0, ram=onface(F_STOP), button=btn(tap(3000, A_)), max_ms=4500)
shots['st_run'] = st['panel']
a = run(rtc=T0, ram=onface(F_STOP), button=btn(tap(3000, A_)), max_ms=70000, count=True)
b = run(rtc=T0, ram=onface(F_STOP), button=btn(tap(3000, A_)), max_ms=130000, count=True)
check('... running, after its lively minute it rests: drawn once a minute (%d lines, %.1fk instr/s)' % (b['lines_sent'] - a['lines_sent'], (b['insns'] - a['insns']) / 60e3),
      b['lines_sent'] - a['lines_sent'] < 60 and (b['insns'] - a['insns']) / 60 < 20000)
shots['st_rest'] = b['panel']

# ---------------- timers: from Pulse ('J'), running, going off
J = b'J' + b't' + bytes([0, 0, 0, 5]) + b'Tea'
st = run(rtc=T0, button=btn(tap(12000, A_), bt=True), phone=phone(J, b'F' + bytes([F_TIMER])), max_ms=20000)
c = st['c2']['notifies']
check("'J' t 0 0:00:05 'Tea' -> timer 1 renamed (in capitals) and set, 'OK J <sum>'", tname(st, 0) == 'TEA' and tt(st, 56 + 8) == 5 and any(x.startswith(b'OK J ') for x in c), str(c[-3:]))
check('... 24HR starts it; 5 s later it goes off: its screen, "!T|t|0" for Pulse, no LED (the MIP blocks it)', m(st, 'scr') == S_ALERT and m(st, 'alKind') == 1 and b'!T|t|0' in c and led_colour(st, 17000) == set(), 'scr %d leds %s' % (m(st, 'scr'), led_colour(st, 17000)))
shots['timer_done'] = st['panel']
st = run(rtc=T0, button=btn(tap(12000, A_), tap(19500, A_), bt=True), phone=phone(J, b'F' + bytes([F_TIMER])), max_ms=20500)
check('... any button stops it; the timer is ready again (5 s)', m(st, 'scr') == 0 and tt(st, 56 + 20, 1) == 0 and tt(st, 56 + 16) == 5)
st = run(rtc=T0, button=btn(tap(12000, A_), tap(19500, M_), bt=True), phone=phone(J, b'F' + bytes([F_TIMER])), max_ms=20500)
check('... MODE on it: one more minute', m(st, 'scr') == 0 and tt(st, 56 + 20, 1) == 1 and 58 <= tt(st, 56 + 12) - (tt(st, 48) * 60) <= 120)
st = run(rtc=T0, button=btn(tap(12000, A_), bt=True), phone=phone(J, b'F' + bytes([F_TIMER]), (12600, b'F\x00')), max_ms=40000)
check('... nothing missed while on another face (Casio): it goes off there too', m(st, 'scr') == S_ALERT and m(st, 'face') == 0)
st = run(rtc=T0, button=btn(tap(12000, A_), bt=True), phone=phone(J, b'F' + bytes([F_TIMER])), max_ms=80000)
check('... a minute later the screen goes by itself, the LED stops', m(st, 'scr') == 0 and not [x for x in st['led'] if x[0] > 79000])
J2 = b'J' + b't' + bytes([0, 0, 30, 0]) + b'Incub'
st = run(rtc=T0, button=btn(tap(12000, A_), bt=True), phone=phone(J2, b'F' + bytes([F_TIMER]), (12800, b'F\x05')), max_ms=14000)
check('a running timer: the tab on other faces (Card Time) with its minutes left', m(st, 'ovSig') >> 10 & 3 == 1 and (m(st, 'ovSig') >> 12 & 1023) == 30, hex(m(st, 'ovSig')))
shots['ct_tab'] = st['panel']
st = run(rtc=T0, button=btn(tap(12000, A_), bt=True), phone=phone(J2, b'F' + bytes([F_TIMER])), max_ms=13000)
shots['timer_run'] = st['panel']
st = run(rtc=T0, ram=onface(F_TIMER), button=btn(tap(3000, L_), tap(4000, A_), tap(6000, A_), tap(7000, L_)), max_ms=8000)
check('TR: LIGHT = the next timer; paused, LIGHT resets it', tt(st, 9, 1) == 1 and tt(st, 56 + 24 + 20, 1) == 0 and tt(st, 56 + 24 + 16) == 600)

# ---------------- setting a timer on the watch (hold MODE 3 s), Bluetooth never toggled by it
st = run(rtc=T0, ram=onface(F_TIMER), button=btn((3000, 6500, M_), tap(7000, A_), tap(7500, M_), tap(8000, L_), tap(8500, M_), tap(9000, M_)), max_ms=10000)
check('TR: hold MODE 3 s -> set it; 24HR +1 h, MODE, LIGHT -1 min, MODE, MODE saves: 1:04:00', m(st, 'editOn') == 0 and tt(st, 56 + 8) == 3600 + 4 * 60 and tt(st, 8, 1) == 0, 'len %d' % tt(st, 56 + 8))
st = run(rtc=T0, ram=onface(F_TIMER), button=btn((3000, 6500, M_), (7000, 11500, A_)), max_ms=12000)
check('... holding 24HR 4.5 s there repeats (+1, then every 150 ms: 27 steps, round past 23 to 3) and does NOT switch Bluetooth on', m(st, 'editOn') == 1 and 2 <= ms_(st, 'editV') <= 4 and m(st, 'bt') == 0, 'h %d bt %d' % (ms_(st, 'editV'), m(st, 'bt')))
shots['timer_set'] = st['panel']
st = run(rtc=T0, ram=onface(0), button=btn((3000, 6500, M_)), max_ms=7000)
check('... on a clock face holding MODE still sets the time', m(st, 'setMode') == 1)

# ---------------- alarms
A1 = b'J' + b'a' + bytes([0, 8, 16, 0x7F, 1]) + b'Wake'
st = run(rtc=T0, button=BT if False else btn(bt=True), phone=phone(A1), max_ms=53000)
c = st['c2']['notifies']
check("'J' a 0 08:16 daily 'Wake' -> at 08:16 it goes off: its screen, '!T|a|0', no LED", m(st, 'scr') == S_ALERT and m(st, 'alKind') == 2 and b'!T|a|0' in c and led_colour(st, 50000) == set(), '%s %s' % (m(st, 'scr'), led_colour(st, 50000)))
shots['alarm_ring'] = st['panel']
st = run(rtc=T0, button=btn(tap(52000, M_), bt=True), phone=phone(A1), max_ms=53000)
check('... MODE: snooze 5 min', m(st, 'scr') == 0 and ms_(st, 'tt', 4) is not None and tt(st, 52) == 0 and tt(st, 44) - tt(st, 48) * 60 >= 290)
A2 = b'J' + b'a' + bytes([1, 8, 16, 0x01, 1]) + b'Mon'
st = run(rtc=T0, button=btn(bt=True), phone=phone(A2), max_ms=53000)
check('... a Mondays-only alarm stays quiet on a Sunday', m(st, 'scr') == 0)
A3 = b'J' + b'a' + bytes([2, 8, 16, 0, 1]) + b'Once'
st = run(rtc=T0, button=btn(bt=True), phone=phone(A3), max_ms=53000)
check('... a once-only alarm goes off and switches itself off', m(st, 'scr') == S_ALERT and tt(st, 128 + 24 + 3, 1) == 0)
st = run(rtc=T0, ram=onface(F_ALARM), button=btn(tap(3000, A_), tap(4000, L_)), max_ms=5000)
check('AL: 24HR turns alarm 1 on, LIGHT goes to alarm 2; the settings are no longer "never set"', tt(st, 128 + 3, 1) == 1 and tt(st, 10, 1) == 1 and tt(st, 8, 1) == 0)
st = run(rtc=T0, ram=onface(F_ALARM), button=btn((3000, 6500, M_), tap(7000, A_), tap(7500, M_), tap(8000, A_), tap(8500, M_), tap(9000, A_), tap(9500, M_)), max_ms=10500)
check('... hold MODE: set it: 08:01, then the days (MO-FR -> SA-SU) -> on', tt(st, 128, 1) == 8 and tt(st, 129, 1) == 1 and tt(st, 130, 1) == 0x60 and tt(st, 131, 1) == 1, '%d:%d days %x' % (tt(st, 128, 1), tt(st, 129, 1), tt(st, 130, 1)))
st = run(rtc=T0, ram=onface(F_ALARM), button=btn(tap(3000, A_)), max_ms=4000)
shots['alarm_face'] = st['panel']

# ---------------- what Pulse reads back, and keeping it over a restart
st = run(rtc=T0, button=btn(bt=True), phone=phone(b'S', J, A1, b'jt\x00', b'ja\x00', b'S'), max_ms=13500)
c = st['c2']['notifies']; ss = [x.split(b'|') for x in c if x.startswith(b'S|')]
check("'S' time sum: 0 while never set, then the same number 'OK J' gave", ss[0][17] == b'0' and ss[1][17] != b'0' and (b'OK J ' + ss[1][17]) in c, str([s[17] for s in ss]))
check("'j' t 0 / 'j' a 0 -> the timer and the alarm as the watch has them", b'j|t|0|5|TEA' in c and b'j|a|0|8|16|127|1|WAKE' in c, str(c))
kept = st['read'](TT, 176)
st2 = run(rtc=T0, ram={TT: kept}, button=btn(bt=True), phone=phone(b'S'), max_ms=10500)
check('after a restart the timers and alarms are still there (same sum)', status(st2)[17] == ss[1][17] and tname(st2, 0) == 'TEA')
bad = bytearray(kept); bad[60] ^= 0x55
st3 = run(rtc=T0, ram={TT: bytes(bad)}, button=btn(bt=True), phone=phone(b'S'), max_ms=10500)
check('a damaged store (power loss) -> defaults, "never set" (0), so Pulse sends its own', status(st3)[17] == b'0' and tname(st3, 0) == 'TIMER')

# ---------------- the data bank
Y1 = b'Y\x02\x00' + b'Hemoglobin\x1f13.5-17.5\x1fMale, g/dL\x1fFemale 12.0-15.5\x1fLab'
Y2 = b'Y\x02\x01' + b'Mama\x1f0917 555 0142\x1fHome\x1f\x1f'
st = run(rtc=T0, button=btn(bt=True), phone=phone(Y1, Y2, b'F' + bytes([F_DATA]), b'S'), max_ms=12000)
c = st['c2']['notifies']
check("'Y' 2 entries -> stored (capitals), the DATA BANK face shows them, 'S' has the data sum", st['mem'](DB + 8) == 2 and st['read'](DB + 12, 10) == b'HEMOGLOBIN' and status(st)[18] not in (b'0', b''), str(c[-4:]))
shots['data'] = st['panel']
st = run(rtc=T0, button=btn(tap(12500, A_), bt=True), phone=phone(Y1, Y2, b'F' + bytes([F_DATA])), max_ms=13000)
check('... 24HR: the next entry', m(st, 'dbCur') == 1)
shots['data2'] = st['panel']
st = run(rtc=T0, button=btn(bt=True), phone=phone(Y1, Y2, b'Y\x00', b'S'), max_ms=12000)
check("... 'Y' 0 empties it", st['mem'](DB + 8) == 0)

# ---------------- games
st = run(rtc=T0, ram=onface(F_GAMES), max_ms=3000)
shots['games'] = st['panel']
st = run(rtc=T0, ram=onface(F_GAMES), button=btn(tap(3000, A_), tap(4000, A_), tap(5000, M_), tap(5500, L_), tap(6000, M_)), max_ms=6800)
check('GAMES: 24HR opens video poker, 24HR deals (5 credits), MODE holds, LIGHT moves on, MODE holds',
      m(st, 'scr') == S_GAME and m(st, 'game') == 0 and m(st, 'phase') == 1 and st['mem'](GS + 8) == 95 and st['read'](SYMS['pkHeld'], 5)[:2] == b'\x01\x01')
shots['poker'] = st['panel']
st = run(rtc=T0, ram=onface(F_GAMES), button=btn(tap(3000, A_), tap(4000, A_), tap(5000, M_), tap(6000, A_)), max_ms=7000)
pay = [0, 1, 2, 3, 4, 6, 9, 25, 50, 250][m(st, 'pkRes')] * 5
check('... 24HR draws: paid by the table (%s, +%d)' % (m(st, 'pkRes'), pay), m(st, 'phase') == 2 and st['mem'](GS + 8) == 95 + pay)
shots['poker_end'] = st['panel']
a = run(rtc=T0, ram=onface(F_GAMES), button=btn(tap(3000, A_), tap(4000, A_)), max_ms=70000, count=True)
b = run(rtc=T0, ram=onface(F_GAMES), button=btn(tap(3000, A_), tap(4000, A_)), max_ms=130000, count=True)
check('... a game left open is not drawn every second: %d lines, %.1fk instr/s in a minute' % (b['lines_sent'] - a['lines_sent'], (b['insns'] - a['insns']) / 60e3),
      b['lines_sent'] - a['lines_sent'] < 80 and (b['insns'] - a['insns']) / 60 < 30000)
st = run(rtc=T0, ram=onface(F_GAMES), button=btn(tap(3000, A_)), max_ms=240000)
check('... and closes by itself after 3 idle minutes (at the next minute after)', m(st, 'scr') == 0)
st = run(rtc=T0, ram=onface(F_GAMES), button=btn(tap(3000, L_), tap(4000, A_), tap(5000, A_), tap(6000, M_)), max_ms=7000)
check('blackjack: LIGHT picks it, deal, MODE stands -> settled, chips moved by the result', m(st, 'game') == 1 and m(st, 'phase') == 2 and st['mem'](GS + 16) == 100 + ms_(st, 'bjWon'), 'chips %d won %d' % (st['mem'](GS + 16), ms_(st, 'bjWon')))
shots['blackjack'] = st['panel']
st = run(rtc=T0, ram=onface(F_GAMES), button=btn(tap(3000, L_), tap(3500, L_), tap(4000, A_), tap(5000, A_), tap(6000, A_)), max_ms=7000)
check('hi-lo: deal, guess higher -> on, or missed', m(st, 'game') == 2 and m(st, 'phase') in (1, 2))
shots['hilo'] = st['panel']
st = run(rtc=T0, ram=onface(F_GAMES), button=btn(tap(3000, L_), tap(3500, L_), tap(4000, L_), tap(4500, A_), tap(5500, A_), tap(6000, A_), tap(6500, L_), tap(7000, M_)), max_ms=8000)
check('golf: deal 7 x 5, draw from the stock, move, take', m(st, 'game') == 3 and m(st, 'phase') in (1, 2) and st['mem'](SYMS['gfStockN'], 1) == 15)
shots['golf'] = st['panel']
st = run(rtc=T0, ram=onface(F_GAMES), button=btn(tap(3000, A_), tap(4000, A_), (5000, 6000, M_)), max_ms=6500)
check('hold MODE in a game: back to the GAMES face (the game is kept)', m(st, 'scr') == 0 and m(st, 'face') == F_GAMES and m(st, 'phase') == 1)

# ---------------- battery and Bluetooth
for f, nm in ((F_TIMER, 'TIMER'), (F_ALARM, 'ALARM'), (F_GAMES, 'GAMES'), (F_DATA, 'DATA BANK')):
    a = run(rtc=T0, ram=onface(f), max_ms=70000, count=True); b = run(rtc=T0, ram=onface(f), max_ms=130000, count=True)
    k = (b['insns'] - a['insns']) / 60
    check('%s at rest: %.1fk instr/s, %d lines a minute' % (nm, k / 1e3, b['lines_sent'] - a['lines_sent']), k < 15000 and b['lines_sent'] - a['lines_sent'] < 80)
a = run(rtc=T0, ram=onface(0), max_ms=70000, count=True); b = run(rtc=T0, ram=onface(0), max_ms=130000, count=True)
print('   (Casio at rest for comparison: %.1fk instr/s)' % ((b['insns'] - a['insns']) / 60e3))
st = run(rtc=T0, button=btn(bt=True), phone=phone(J2, A1, Y1, b'F' + bytes([F_GAMES])), max_ms=40000)
check('Bluetooth on, linked, timers + alarms + data set: still sleeps between radio events and seconds (%d sleeps)' % st['sleeps'], st['sleeps'] > 25 and not st['err'] and st['wdog_bite'] is None and st['reset'] is None, str(st['err']))
st = run(rtc=T0, button=btn(tap(13000, A_), tap(13800, A_), bt=True), phone=phone(J, b'F' + bytes([F_TIMER]), (20000, b'S')), max_ms=21000)
check('... and still answers the phone during and after a timer going off', any(x.startswith(b'S|3.9') for x in st['c2']['notifies']))

save([shots[k] for k in ['st_run', 'st_split', 'st_stop', 'st_rest', 'timer_run', 'timer_set', 'timer_done', 'alarm_face', 'alarm_ring', 'ct_tab',
                         'data', 'data2', 'games', 'poker', 'poker_end', 'blackjack', 'hilo', 'golf']], 'v38_screens.png')
fails = results.count(False)
print('ALL PASS' if not fails else '%d FAILED' % fails)
sys.exit(1 if fails else 0)
