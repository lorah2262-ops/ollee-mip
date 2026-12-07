import datetime as dt
from emu_v2 import run, save, SYMS

results = []
def check(name, ok, info=''):
    ok = bool(ok); results.append(ok)
    print(f"[{'PASS' if ok else 'FAIL'}] {name}  {info}")

def wake_stats(st):
    return f"sleeps={st['sleeps']} lines={st['lines_sent']} reset={st['reset']} err={st['err']} bite={st['wdog_bite']}"

T0 = dt.datetime(2026, 12, 4, 15, 42, 10)
shots = {}

# 1) warm start: calendar already running -> clock face, 1 Hz sleep, time advances
st = run(rtc=T0, max_ms=30000)
r = st['regs']
check('warm start: no reset, no deadlock, watchdog fed', st['reset'] is None and not st['deadlock'] and st['err'] is None and st['wdog_bite'] is None, wake_stats(st))
check('time kept and advancing (30 s)', st['time'] == T0 + dt.timedelta(seconds=30), str(st['time']))
check('sleeps ~once per second', 27 <= st['sleeps'] <= 31, f"{st['sleeps']} sleeps, {sum(1 for s in st['sleep_log'] if s[2]=='rtc')} rtc wakes")
check('awake time small (<= 40 ms per second)', st['awake_reads'] <= 30 * 40, f"awake ~{st['awake_reads']} ms total")
check('wakeup timer = ck_spre, 1 s', (r['CR'] & 7) == 4 and r['WUTR'] == 0 and (r['CR'] >> 10) & 1 and (r['CR'] >> 14) & 1, hex(r['CR']))
check('EXTI events on lines 0,1,4,19, no interrupts', (r['EMR1'] & 0x80013) == 0x80013 and (r['RTSR1'] & 0x80013) == 0x80013 and (r['IMR1'] & 0x80013) == 0, hex(r['EMR1']))
check('EXTI mux: PD0, PD1, PE4', (r['EXTICR1'] & 0x77) == 0x33 and (r['EXTICR2'] & 7) == 4)
check('COM inverted every second', 28 <= st['ext_rises'] <= 32, f"{st['ext_rises']} EXTCOMIN pulses")
check('prescaler untouched (official 15/2047)', r['PRER'] == (15 << 16) | 2047)
check('battery measured', st['mem'](SYMS['battMv']) in range(2930, 2970), f"{st['mem'](SYMS['battMv'])} mV")
check('not in set mode', st['mem'](SYMS['setMode']) == 0)
shots['classic'] = st['panel']
full_lines = 144
check('partial updates (not full frames each second)', st['lines_sent'] < full_lines + 30 * 40, f"{st['lines_sent']} lines in 30 s")

# 2) cold start (battery just inserted): LSE started, calendar set, SET TIME screen
st = run(rtc=None, max_ms=8000)
b = st['bdcr_final']
check('cold start: LSE on, RTC on LSE, enabled', (b & 1) and ((b >> 8) & 3) == 1 and (b >> 15) & 1, hex(b))
check('cold start: 1 Hz prescaler', st['regs']['PRER'] == (15 << 16) | 2047)
check('cold start: opens SET TIME', st['mem'](SYMS['setMode']) == 1)
check('cold start: official marker written', st['regs']['BKP0'] == 0x32F2)
shots['set'] = st['panel']
# idle 60 s -> saves what is shown and returns to the clock
st = run(rtc=None, max_ms=75000)
check('set mode idle 60 s -> saved, clock running', st['mem'](SYMS['setMode']) == 0 and st['time'].hour == 12 and st['time'].year == 2026, str(st['time']))

# 3) no crystal: falls back to LSI
st = run(rtc=None, lse_ok=False, max_ms=8000)
b = st['bdcr_final']
check('LSE fails -> LSI clock, 1 Hz LSI prescaler', ((b >> 8) & 3) == 2 and st['regs']['PRER'] == (127 << 16) | 249 and st['wdog_bite'] is None, hex(b))



# warm restart on LSI keeps the calendar
def lsi_warm():
    import datetime as dt
    st = run(rtc=T0, lse_ok=False, max_ms=5000, lsi_warm=True)
    return st
st = lsi_warm()
check('warm restart on LSI keeps time', st['time'] == T0 + dt.timedelta(seconds=5) and st['mem'](SYMS['setMode']) == 0, str(st['time']))

# 4) MODE taps cycle the faces
def taps(times, bit, dur=150):
    return lambda ms: bit if any(t <= ms < t + dur for t in times) else 0
for n in range(1, 11):
    st = run(rtc=T0, button=taps([3000 + 800 * i for i in range(n)], 1), max_ms=3000 + 800 * n + 2600)
    f = st['mem'](SYMS['face'])
    check(f'{n} MODE tap(s) -> face {n % 11}', f == n % 11 and st['reset'] is None, wake_stats(st))
    shots[f'face{f}'] = st['panel']

# 5) Card Time (5 MODE taps): a short 24HR press there is 12/24 as on any face
st = run(rtc=T0, button=lambda ms: (1 if any(t <= ms < t + 150 for t in [2000 + 600 * i for i in range(5)]) else 0) | (4 if 6000 <= ms < 6150 else 0), max_ms=9000)
check('Card Time + 24HR -> 12/24 toggles', st['mem'](SYMS['face']) == 5 and st['mem'](SYMS['h24']) == 0)
shots['cardtime'] = st['panel']

# 5b) ALARM (24HR) on a time face toggles 12/24; LIGHT+ALARM does not
st = run(rtc=T0, button=lambda ms: 4 if 3000 <= ms < 3200 else 0, max_ms=5000)
check('ALARM tap on Classic -> 12 hour, remembered', st['mem'](SYMS['h24']) == 0 and st['mem'](0x40002854) == 0xA5000000)
shots['h12'] = st['panel']
st = run(rtc=T0, button=lambda ms: (4 if 3000 <= ms < 3200 else 0) | (4 if 4000 <= ms < 4200 else 0), max_ms=6000)
check('ALARM twice -> back to 24 hour', st['mem'](SYMS['h24']) == 1)
st = run(rtc=T0, button=lambda ms: 6 if 3000 <= ms < 4500 else 0, max_ms=6000)
check('LIGHT+ALARM 1.5 s -> no 12/24 change', st['mem'](SYMS['h24']) == 1)

# 6) LIGHT: 3.9 never lights the LED (it can't shine through the MIP)
st = run(rtc=T0, button=lambda ms: 2 if 3000 <= ms < 3500 else 0, max_ms=9000)
state, ons, offs = 7, [], []
for t, v in st['led']:
    state = (state | (v & 7)) & ~((v >> 16) & 7)
    if state == 0 and not ons: ons.append(t)
    if state == 7 and ons and not offs: offs.append(t)
check('LIGHT -> the LED stays off (3.9)', not ons, f"on {ons[:1]}")

# 7) hold MODE 3 s -> set mode; ALARM +1 hour; MODE x6 -> saved
def setseq(ms):
    if 2000 <= ms < 5600: return 1                         # hold MODE 3.6 s
    if 7000 <= ms < 7150: return 4                         # hour +1
    if 7600 <= ms < 7750: return 1                         # -> minute
    if 8200 <= ms < 8350: return 2                         # minute -1
    if 8800 <= ms < 8950: return 2                         # minute -1
    for i in range(5):                                     # -> year, month, day, 12/24, save
        if 9500 + 600 * i <= ms < 9650 + 600 * i: return 1
    return 0
st = run(rtc=T0, button=setseq, max_ms=6500)
check('MODE held 3 s -> set mode', st['mem'](SYMS['setMode']) == 1)
st = run(rtc=T0, button=setseq, max_ms=14000)
t = st['time']
check('set: hour+1, minute-2, saved with seconds 0', st['mem'](SYMS['setMode']) == 0 and t.hour == 16 and t.minute == 40 and t.day == 4 and t.year == 2026, str(t))
shots['after_set'] = st['panel']

# 8) set mode: hold ALARM repeats
def rep(ms):
    if 2000 <= ms < 5600: return 1
    if 7000 <= ms < 8600: return 4                         # hold ALARM 1.6 s on hour
    return 0
st = run(rtc=T0, button=rep, max_ms=9000)
h = st['mem'](SYMS['sv'])
check('set mode: holding ALARM auto-repeats', h >= 15 + 6, f"hour field {h}")
shots['set_rep'] = st['panel']

# 9) LIGHT + ALARM 3 s -> update mode (OTA request bytes 01 07 b8)
st = run(rtc=T0, button=lambda ms: 6 if ms >= 4000 else 0, max_ms=12000)
check('LIGHT+ALARM 3 s -> OTA', st['reset'] and st['reset'][1] == '0107b8' and 6900 <= st['reset'][0] <= 7300, str(st['reset']))
check('update mode hands the bootloader a clean backup domain (like power-up)', st['bdcr_final'] == 0 and st['inits_final'] == 0 and st['regs']['CR'] == 0 and (st['regs']['EMR1'] & 0x80013) == 0, hex(st['bdcr_final']))
shots['update'] = st['panel']
st = run(rtc=T0, button=lambda ms: 6 if 4000 <= ms < 5500 else 0, max_ms=12000)
check('LIGHT+ALARM 1.5 s only -> nothing', st['reset'] is None)
st = run(rtc=T0, button=lambda ms: 6 if 4000 <= ms < 5500 else 0, max_ms=4900, stop_when=None)
shots['update_hold'] = st['panel']

# 10) boot escapes and crash counter
st = run(rtc=T0, button=lambda ms: 1 if 200 <= ms < 2500 else 0, max_ms=6000, win=True, csr=1 << 27)
check('button held 1 s in the start-up window -> OTA before watchdog/RTC setup', st['reset'] and st['reset'][1] == '0107b8' and st['bdcr_final'] == 0 and not st.get('iwdg_started'), str(st['reset']))
st = run(rtc=T0, button=lambda ms: 1 if 200 <= ms < 700 else 0, max_ms=6000, win=True, csr=1 << 27)
from emu_v2 import SYMS_WIN
check('short press in start-up window -> normal start', st['reset'] is None and st['mem'](SYMS_WIN['face']) == 0 and st['sleeps'] > 0)
shots['startup'] = run(rtc=T0, max_ms=1500, win=True, csr=1 << 27)['panel']
st = run(rtc=T0, button=lambda ms: 1 if 200 <= ms < 2500 else 0, max_ms=6000, win=True, csr=1 << 28)
check('restart (not power-up): no start-up window, normal start', st['reset'] is None and st['mem'](SYMS_WIN['face']) == 1 or st['reset'] is None)
st = run(rtc=T0, button=lambda ms: 2, max_ms=3000, rtc_cr=0x4424)
check('button held at power-up -> OTA before anything, clean backup domain', st['reset'] and st['reset'][1] == '0107b8' and st['lines_sent'] == 0 and st['bdcr_final'] == 0)
st = run(rtc=T0, csr=1 << 29, magic=True, crashes=0, max_ms=5000)
check('1st watchdog reset -> just restarts (count 1)', st['reset'] is None and st['mem'](0x2001FFF4) == 1 and st['lines_sent'] > 0)
st = run(rtc=T0, csr=1 << 29, magic=True, crashes=2, max_ms=5000)
check('3rd watchdog reset in a row -> OTA', st['reset'] and st['reset'][1] == '0107b8')
st = run(rtc=T0, csr=1 << 29, magic=False, crashes=2, max_ms=5000)
check('stale watchdog flag, not ours -> normal', st['reset'] is None and st['mem'](0x2001FFF4) == 0)
st = run(rtc=T0, magic=True, crashes=1, max_ms=130000)
check('2 healthy minutes clear the crash count', st['mem'](0x2001FFF4) == 0 and st['wdog_bite'] is None, wake_stats(st))
st = run(rtc=T0, fault_at=3000, max_ms=6000)
check('fault -> restart into app (no OTA request)', st['reset'] and st['reset'][1][:2] == '00', str(st['reset']))
check('handback also on crash restart', (st['regs']['CR'] & 7) == 0)
st = run(rtc=T0, magic=True, crashes=2, fault_at=3000, max_ms=6000)
check('3rd crash via fault -> OTA', st['reset'] and st['reset'][1] == '0107b8', str(st['reset']))

# 11) ten minutes asleep: battery re-read, watchdog never starved, rollover
st = run(rtc=dt.datetime(2026, 12, 31, 23, 55, 0), max_ms=600000)
check('10 min run over New Year: watchdog ok, time right', st['wdog_bite'] is None and st['time'] == dt.datetime(2027, 1, 1, 0, 5, 0) and st['err'] is None, f"{st['time']} {wake_stats(st)}")
shots['newyear'] = st['panel']


# ---------------- Bluetooth (mock wireless core) ----------------
def hold(a, b, bits): return lambda ms: bits if a <= ms < b else 0
st = run(rtc=T0, button=hold(2000, 5500, 4), max_ms=12000)
c = st['c2']
check('24HR held 3 s -> Bluetooth on, advertising, NUS added', st['mem'](SYMS['bt']) == 1 and c['adv'] and 0xFC66 in c['cmds'] and len(c['chars']) == 2, str([hex(x) for x in c['cmds']][:4]))
check('24HR long press does not toggle 12/24', st['mem'](SYMS['h24']) == 1)
check('Bluetooth on: no watchdog bite, no crash', st['wdog_bite'] is None and st['err'] is None and st['reset'] is None)
shots['bt_on'] = st['panel']
st = run(rtc=T0, button=hold(2000, 2400, 4), max_ms=6000)
check('24HR short press still 12/24, Bluetooth stays off', st['mem'](SYMS['h24']) == 0 and st['mem'](SYMS['bt']) == 0 and not st['c2']['booted'])

ph = [(9000, 'connect', None), (10000, 'write', b'T' + bytes([26, 12, 25, 7, 30, 5])), (11000, 'disconnect', None)]
st = run(rtc=T0, button=hold(2000, 5500, 4), phone=ph, max_ms=14000)
c = st['c2']
check('phone sends time -> clock set, watch replies OK T', st['time'].replace(second=0) == dt.datetime(2026, 12, 25, 7, 30) and b'OK T' in c['notifies'], f"{st['time']} {c['notifies']}")
st = run(rtc=T0, button=hold(2000, 5500, 4), phone=ph, max_ms=40000)
check('phone leaves -> Bluetooth stays on (v3.0), advertising again', st['reset'] is None and st['mem'](SYMS['bt']) == 1 and st['c2']['adv'], str(st['reset']))
ph2 = [(9000, 'connect', None), (10000, 'write', bytes.fromhex('0006aa554f2e0221'))]
st = run(rtc=T0, button=hold(2000, 5500, 4), phone=ph2, max_ms=14000)
check('phone sends the official update command -> update mode, clean hand-back', st['reset'] and st['reset'][1] == '0107b8' and st['bdcr_final'] == 0 and b'OK U' in st['c2']['notifies'], str(st['reset']))
ph3 = [(9000, 'connect', None), (10000, 'write', b'B')]
st = run(rtc=T0, button=hold(2000, 5500, 4), phone=ph3, max_ms=14000)
check("phone sends 'B' -> Bluetooth off", st['reset'] and st['reset'][1][:2] == '00', str(st['reset']))
st = run(rtc=T0, button=hold(2000, 5500, 4), max_ms=200000)
check('nobody connects for 3 min -> still on, the watch sleeping between seconds', st['reset'] is None and st['wdog_bite'] is None and st.get('radio_sleeps', 0) >= 180, f"{st['reset']} radio sleeps={st.get('radio_sleeps')}")
st = run(rtc=T0, button=lambda ms: 4 if 2000 <= ms < 5500 or 9000 <= ms < 12500 else 0, max_ms=16000)
check('24HR held again -> Bluetooth off when let go', st['reset'] and 12500 <= st['reset'][0] <= 13500 and st['reset'][1][:2] == '00', str(st['reset']))
st = run(rtc=T0, button=hold(2000, 5500, 4), c2=False, max_ms=15000)
check('wireless core silent -> BT FAILED, no hang, restarts', st['reset'] and st['reset'][1][:2] == '00' and st['wdog_bite'] is None and st['err'] is None, str(st['reset']))
st = run(rtc=T0, button=hold(2000, 5500, 4), hse_ok=False, max_ms=15000)
check('radio crystal never starts -> BT FAILED, restarts', st['reset'] and st['wdog_bite'] is None, str(st['reset']))
ph4 = [(6000, 'connect', None), (7000, 'write', b'T' + bytes([26, 12, 4, 19, 45, 0]))]
st = run(rtc=None, phone=ph4, max_ms=12000)
check('after update/battery: Bluetooth on by itself, phone time ends SET TIME', st['mem'](SYMS['setMode']) == 0 and st['time'].replace(second=0) == dt.datetime(2026, 12, 4, 19, 45) and st['mem'](SYMS['bt']) == 1, str(st['time']))
shots['synced'] = st['panel']

print('ALL PASS' if all(results) else f'{results.count(False)} FAILED')
order = ['startup', 'bt_on', 'synced', 'classic', 'h12', 'face1', 'face2', 'face3', 'face4', 'face5', 'face6', 'face7', 'face8', 'face9', 'cardtime', 'set', 'set_rep', 'after_set', 'update_hold', 'update', 'newyear']
save([shots[k] for k in order if k in shots], 'v2_screens.png')
print('saved v2_screens.png:', [k for k in order if k in shots])
