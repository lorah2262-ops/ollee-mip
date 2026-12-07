"""v3.0 tests: Pulse on the watch. Bluetooth that stays on (and sleeps between radio events), the
commands from the phone (notifications, music, maps, macros, Ask AI...), the events the
watch sends back, and the app screens' buttons. Runs on the mock radio core in emu_v2.py.
Run after build: ./build.sh sim_v2 -DSIM_NOWIN -DFASTSIM && ./build.sh sim_v2win -DFASTSIM"""
import datetime as dt, struct, sys
from emu_v2 import run, save, SYMS

results = []
def check(name, ok, info=''):
    ok = bool(ok); results.append(ok)
    print(f"[{'PASS' if ok else 'FAIL'}] {name}  {info}")

T0 = dt.datetime(2026, 12, 6, 8, 15, 10)
def hold(a, b, bits): return lambda ms: bits if a <= ms < b else 0
BT = hold(2000, 5500, 4)                       # 24HR held 3 s: Bluetooth on
def btn(*presses):                             # extra presses after Bluetooth is on: (start, end, bits)
    def f(ms):
        v = 4 if 2000 <= ms < 5500 else 0
        for a, b, bits in presses:
            if a <= ms < b: v |= bits
        return v
    return f
def tap(t, bits, n=150): return (t, t + n, bits)
M_, L_, A_ = 1, 2, 4                           # MODE, LIGHT, 24HR
def N(app, title, body, h=9, m=41, flags=0, group=None):
    return b'N' + bytes([h, m, flags]) + app.encode() + b'\x1f' + title.encode() + b'\x1f' + body.encode() + (b'\x1f' + group.encode() if group else b'')
def phone(*writes, start=9000, gap=400):
    ph = [(start, 'connect', None)]
    t = start + 600
    for w in writes:
        if isinstance(w, tuple): t = w[0]; w = w[1]
        ph.append((t, 'write', w)); t += gap
    return ph
NOTES = SYMS['notes']; NSZ = 224
def note_count(st): return st['mem'](NOTES + 4)
def note_field(st, i, off, n):
    return st['read'](NOTES + 12 + i * NSZ + off, n).split(b'\0')[0].decode()
def m(st, name): return st['mem'](SYMS[name])
def ms(st, name, n=40): return st['read'](SYMS[name], n).split(b'\0')[0].decode()
def evs(st): return [x for x in st['c2']['notifies'] if x.startswith(b'!')]
BKP2 = 0x40002858
shots = {}

# ---------------- status and notifications (v2.3 commands, now with the bubble viewer)
st = run(rtc=T0, button=BT, phone=phone(b'S'), max_ms=11000)
r = [x for x in st['c2']['notifies'] if x.startswith(b'S|')]
check("'S' -> status: version 3.9, battery, 31 faces, own-faces sum, awake meter, seconds mode, own faces from 32, time + data sums", r and r[0].split(b'|')[1] == b'3.9' and r[0].split(b'|')[3] == b'2950' and r[0].split(b'|')[9] == b'31' and len(r[0].split(b'|')) == 19 and r[0].split(b'|')[16] == b'32' and r[0].split(b'|')[17] == b'0', str(r))
check('no crash, no watchdog bite', st['err'] is None and st['wdog_bite'] is None and st['reset'] is None)

st = run(rtc=T0, button=BT, phone=phone(N('Messenger', 'Justine', "Ano na? Nasa lab ka pa ba?", group='BSMLS GC')), max_ms=12000)
c = st['c2']
check("'N' -> stored, viewer up, answers OK N 1", note_count(st) == 1 and m(st, 'noteOn') == 1 and b'OK N 1' in c['notifies'], str(c['notifies']))
check('stored in capitals: app, sender, text, group, time', note_field(st, 0, 4, 16) == 'MESSENGER' and note_field(st, 0, 20, 28) == 'JUSTINE' and note_field(st, 0, 48, 160).startswith('ANO NA?') and note_field(st, 0, 208, 16) == 'BSMLS GC' and st['read'](NOTES + 12, 2) == bytes([9, 41]))
check('3.9: no LED for a new one (it can\'t shine through the MIP)', len([x for x in st['led'] if x[0] > 9000 and x[1] >> 16 & 7]) == 0, str(st['led'][:6]))
shots['note'] = st['panel']
st = run(rtc=T0, button=BT, phone=phone(N('Gmail', 'Prof', 'Quiz moved to Friday', flags=1)), max_ms=12000)
check('flag 1 = no LED blink', len([x for x in st['led'] if x[0] > 9000]) == 0 and note_count(st) == 1)

body = ('Reminder: Hematology lab tomorrow at 7:30. Bring your lab gown, the CBC worksheet and two '
        'EDTA tubes. Quiz on red cell indices after the lab, so review MCV MCH MCHC tonight please.')
msg = N('Classroom', 'BMLS 3-3 Hema lab', body)
pieces = [msg[i:i + 60] for i in range(0, len(msg), 60)]
writes = [b'+' + p for p in pieces[:-1]] + [b'=' + pieces[-1]]
st = run(rtc=T0, button=btn(tap(12500, A_)), phone=phone(*writes), max_ms=13500)
c = st['c2']
check('long message in pieces: OK + for each, then joined', c['notifies'].count(b'OK +') == len(pieces) - 1 and note_field(st, 0, 48, 160) == body[:159].upper() and note_count(st) == 1)
check('24HR -> the next part of the same message', m(st, 'notePage') == 1 and m(st, 'noteOn') == 1)
shots['note_long'] = st['panel']
st = run(rtc=T0, button=btn(*[tap(12000 + 700 * i, A_) for i in range(8)]), phone=phone(*writes), max_ms=18500)
check('24HR through every part -> done, viewer closes, 12/24 unchanged', note_count(st) == 0 and m(st, 'noteOn') == 0 and m(st, 'h24') == 1, f"page={m(st, 'notePage')} n={note_count(st)}")
st = run(rtc=T0, button=btn(tap(12000, M_)), phone=phone(N('A', 'one', 'first'), N('B', 'two', 'second')), max_ms=13000)
check('MODE -> that one is read, the older one shows, face unchanged', note_count(st) == 1 and m(st, 'noteOn') == 1 and m(st, 'face') == 0)
st = run(rtc=T0, button=BT, phone=phone(N('Viber', 'Mama', 'Uwi ka na?')), max_ms=33000)
check('20 s alone -> viewer hides, still unread', m(st, 'noteOn') == 0 and note_count(st) == 1)
shots['tab'] = st['panel']
st = run(rtc=T0, button=btn(tap(34000, A_)), phone=phone(N('Viber', 'Mama', 'Uwi ka na?')), max_ms=35000)
check('24HR with unread -> opens them, no 12/24 change', m(st, 'noteOn') == 1 and m(st, 'h24') == 1)
st = run(rtc=T0, button=BT, phone=phone(*[N('App', 'n%d' % i, 'body %d' % i) for i in range(10)], gap=300), max_ms=14000)
check('at most 8 kept, the oldest go', note_count(st) == 8 and note_field(st, 0, 20, 28) == 'N2' and note_field(st, 7, 20, 28) == 'N9')

st = run(rtc=T0, button=BT, phone=phone(b'F\x03', bytes([ord('L'), 11]), bytes([ord('L'), 10]), b'H\x00', b'?'), max_ms=12500)
c = st['c2']
check("'F' 3 -> face 3; 'L' 11 -> PULSE, 10 -> F-91W; 'H' 0 -> 12 hour; unknown -> ERR ?", m(st, 'face') == 3 and b'L|11|PULSE' in c['notifies'] and b'L|10|F-91W' in c['notifies'] and m(st, 'h24') == 0 and b'ERR ?' in c['notifies'], str(c['notifies']))
st = run(rtc=T0, button=BT, phone=phone(b'Z'), max_ms=14000)
check("'Z' -> find me shows its note, no LED", len([x for x in st['led'] if x[0] > 9000 and x[1] >> 16 & 7]) == 0)
st = run(rtc=T0, button=BT, phone=phone(N('A', 't', 'b'), N('B', 't', 'b'), b'X'), max_ms=12000)
check("'X' -> every notification forgotten", note_count(st) == 0 and m(st, 'noteOn') == 0)
st = run(rtc=T0, button=BT, phone=phone(b'T' + bytes([26, 12, 25, 7, 30, 5])), max_ms=11000)
check("'T' sets the time", st['time'].replace(second=0) == dt.datetime(2026, 12, 25, 7, 30) and b'OK T' in st['c2']['notifies'])

# ---------------- Bluetooth stays on, and the watch sleeps while it is
st = run(rtc=T0, button=BT, max_ms=75000)
c = st['c2']
check('nobody connects: Bluetooth still on after 70 s, no restart', m(st, 'bt') == 1 and st['reset'] is None and st['wdog_bite'] is None and st['err'] is None, str(st['reset']))
check('... and CPU1 sleeps between seconds with the radio on (Stop 2, semaphores)', st.get('radio_sleeps', 0) >= 55 and all(v == 0 for k, v in st['hsem'].items() if k == 3), f"radio sleeps={st.get('radio_sleeps')} hsem={st['hsem']}")
check('... advertising slows down after a minute', 0xFC81 in c['cmds'] and c['cmds'].count(0xFC83) >= 2)
check('turned on: remembered (comes back after an update or restart)', st['mem'](BKP2) == 0xB7000001)
ph = phone((30000, b'M\x02\x00\x3c\x01\x2cSpotify\x1fBohemian Rhapsody\x1fQueen'), start=29000)
st = run(rtc=T0, button=BT, phone=ph, max_ms=33000)
check('a phone write wakes the sleeping watch: now playing stored', m(st, 'muSt') == 2 and ms(st, 'muTitle') == 'BOHEMIAN RHAPSODY' and b'OK M' in st['c2']['notifies'], str(st['c2']['notifies']))
check('... the request for a relaxed connection went out once', st['c2']['cmds'].count(0xFD81) == 1)
ph = [(9000, 'connect', None), (10000, 'write', b'S'), (11000, 'disconnect', None)]
st = run(rtc=T0, button=BT, phone=ph, max_ms=45000)
check('the phone leaves: Bluetooth stays on and advertises again', st['reset'] is None and m(st, 'bt') == 1 and st['c2']['adv'], str(st['reset']))
st = run(rtc=T0, button=lambda ms: 4 if 2000 <= ms < 5500 or 9000 <= ms < 13500 else 0, max_ms=16000)
check('24HR held again -> off once it is let go (no update mode), forgotten', st['reset'] and st['reset'][1][:2] == '00' and 13500 <= st['reset'][0] <= 14500 and st['mem'](BKP2) == 0, str(st['reset']))
st = run(rtc=T0, button=BT, phone=phone(b'B'), max_ms=12000)
check("phone sends 'B' -> off and forgotten", st['reset'] and st['reset'][1][:2] == '00' and st['mem'](BKP2) == 0, str(st['reset']))
st = run(rtc=T0, button=BT, phone=phone(b'F\x05', b'B'), max_ms=12000)
bk1 = st['mem'](BKP2 - 4)
st2 = run(rtc=T0, ram={BKP2 - 4: struct.pack('<I', bk1)}, max_ms=4000)
check("face 5, then 'B' (a restart) -> still face 5 after it", st['reset'] and (bk1 >> 8 & 0xFF) == 5 and m(st2, 'face') == 5, hex(bk1))
st = run(rtc=T0, ram={BKP2: struct.pack('<I', 0xB7000001)}, max_ms=4000)
check('after a restart with it on: Bluetooth back on by itself', m(st, 'bt') == 1 and st['c2']['adv'])
st = run(rtc=T0, ram={BKP2: struct.pack('<I', 0xB7000001), 0x2001FFF0: struct.pack('<II', 0xC0DEB007, 1)}, magic=True, crashes=1, max_ms=4000)
check('... but not right after a crash', m(st, 'bt') == 0)

# ---------------- the PULSE face, the menu and the app screens
PULSE = b'F\x0b'
MU = b'M\x02\x00\x3c\x01\x2cSpotify\x1fBohemian Rhapsody\x1fQueen'
st = run(rtc=T0, button=BT, phone=phone(PULSE, MU, N('Messenger', 'Justine', 'Pasa na', group='BSMLS GC'), b'X'), max_ms=12500)
check('PULSE face', m(st, 'face') == 11)
shots['pulse'] = st['panel']
st = run(rtc=T0, button=btn(tap(11500, A_)), phone=phone(PULSE, MU), max_ms=12300)
check('PULSE: 24HR -> the menu, on MUSIC', m(st, 'scr') == 1 and m(st, 'mnSel') == 1)
shots['menu'] = st['panel']
st = run(rtc=T0, button=btn(tap(11500, M_)), phone=phone(PULSE, MU), max_ms=12300)
check('PULSE: MODE -> the next face (3.8: STOPWATCH), like every face', m(st, 'scr') == 0 and m(st, 'face') == 12)
st = run(rtc=T0, button=btn(tap(11500, A_), tap(12000, L_), tap(12400, L_), tap(12800, L_), tap(13200, L_), tap(13600, L_), tap(14000, L_), tap(14400, A_)), phone=phone(PULSE, MU), max_ms=15200)
check('PULSE menu: FACES -> back to the first face', m(st, 'scr') == 0 and m(st, 'face') == 0)
st = run(rtc=T0, button=btn(tap(32000, A_), tap(32600, A_)), phone=phone(PULSE, N('Messenger', 'Mika', 'hi')), max_ms=33400)
check('PULSE menu with unread: starts on INBOX, 24HR opens them', m(st, 'noteOn') == 1 and m(st, 'scr') == 0, f"noteOn={m(st, 'noteOn')} scr={m(st, 'scr')}")
seq = [tap(11500, A_), tap(12500, A_), tap(13500, M_), tap(14500, L_), tap(15500, A_), (16500, 17600, M_)]
st = run(rtc=T0, button=btn(*seq), phone=phone(PULSE, MU), max_ms=16400)
e = evs(st)
check('menu -> MUSIC asks for now playing; MODE play/pause, LIGHT previous, 24HR next', e[:4] == [b'!M|?', b'!M|p', b'!M|b', b'!M|n'] and m(st, 'scr') == 2, str(e))
check('... LIGHT on an app screen is a button, not the light', not [x for x in st['led'] if 14500 <= x[0] < 16400 and x[1] >= 65536], str([x for x in st['led'] if x[0] > 14000][:4]))
shots['music'] = st['panel']
st = run(rtc=T0, button=btn(*seq), phone=phone(PULSE, MU), max_ms=18500)
check('hold MODE on an app screen -> back to the face', m(st, 'scr') == 0 and m(st, 'face') == 11)
# macros: menu, LIGHT to MACROS, open, the list comes, 24HR down, MODE run
KS = b'KRec lecture\x1fMark moment\x1fSnap board\x1fLock phone'
st = run(rtc=T0, button=btn(tap(11500, A_), tap(12000, L_), tap(12500, A_), tap(14500, A_), tap(15000, M_)), phone=phone(PULSE, (13500, KS)), max_ms=15600)
e = evs(st)
check('MACROS: asks for the list, shows it, runs the chosen one (!K|1)', b'!K|?' in e and b'!K|1' in e and m(st, 'mcN') == 4, str(e))
shots['macros'] = st['panel']
# Ask AI by voice
st = run(rtc=T0, button=btn(tap(11500, A_), tap(12000, L_), tap(12400, L_), tap(12900, A_)), phone=phone(PULSE, (14000, b'QHep A?'), (15000, b'ARNA virus, spread fecal-oral. Never chronic. Anti-HAV IgM = acute infection, IgG = past infection or vaccine.')), max_ms=15800)
check('ASK AI: the phone is told to listen, then the answer shows', b'!A|v' in evs(st) and m(st, 'scr') == 4 and m(st, 'aiSt') == 3 and ms(st, 'aiA', 20).startswith('RNA VIRUS'), str(evs(st)))
shots['ai'] = st['panel']
# camera preset -> thinking
CS = b'CRead\x1fSolve\x1fTranslate'
st = run(rtc=T0, button=btn(tap(11500, A_), *[tap(12000 + 400 * i, L_) for i in range(3)], tap(13400, A_), tap(15000, A_), tap(15500, M_)), phone=phone(PULSE, (14400, CS)), max_ms=16300)
check('CAMERA: presets come, 24HR down, MODE snaps with preset 1 and waits for the answer', b'!C|?' in evs(st) and b'!C|1' in evs(st) and m(st, 'scr') == 4 and m(st, 'aiSt') == 2, str(evs(st)))
# maps: the turn screen pops up by itself near a turn; MODE hides it, 24HR brings it back
G = b'G\x01\x00\x00\xfa\x02\x0c\x3a\x00\x2aRizal Ave'
st = run(rtc=T0, button=BT, phone=phone(G), max_ms=11000)
check('MAPS: a turn 250 m ahead pops up the street view', m(st, 'scr') == 6 and m(st, 'nvDist') == 250 and ms(st, 'nvStreet') == 'RIZAL AVE')
shots['nav'] = st['panel']
st = run(rtc=T0, button=btn(tap(11500, M_)), phone=phone(G), max_ms=12200)
check('... MODE hides it', m(st, 'scr') == 0 and m(st, 'nvHidden') == 1)
st = run(rtc=T0, button=btn(tap(11500, M_), tap(12500, A_)), phone=phone(G), max_ms=13200)
check('... 24HR on a face brings it back', m(st, 'scr') == 6)
st = run(rtc=T0, button=btn(tap(11500, M_)), phone=phone(G, (13000, b'G\x01\x00\x00\x1e\x02\x0c\x3a\x00\x2aRizal Ave')), max_ms=15500)
check('... and at the turn (30 m) it comes back by itself (no LED)', m(st, 'scr') == 6 and len([x for x in st['led'] if x[0] > 13000 and x[1] >> 16 & 7]) == 0)
shots['nav_now'] = st['panel']
st = run(rtc=T0, button=BT, phone=phone(G, b'g'), max_ms=11500)
check("'g' -> navigation over, screen closes", m(st, 'scr') == 0 and m(st, 'nvOn') == 0)
st = run(rtc=T0, button=BT, phone=phone(b'WMacro done'), max_ms=11000)
check("'W' -> a short message on the watch", m(st, 'toastT') > 0)

# ---------------- after Bluetooth goes off, unread ones survive (.noinit)
st = run(rtc=T0, button=BT, phone=phone(N('Messenger', 'Mika', 'still here?'), N('Gmail', 'Prof', 'see you'), b'B'), max_ms=14000)
kept = st['read'](NOTES, 12 + 8 * NSZ)
st2 = run(rtc=T0, ram={NOTES: kept}, max_ms=4000)
check('after Bluetooth off (a restart): both still there, tab, viewer closed', note_count(st2) == 2 and m(st2, 'noteOn') == 0)
shots['after_restart'] = st2['panel']
bad = bytearray(kept); bad[60] ^= 0x55
st3 = run(rtc=T0, ram={NOTES: bytes(bad)}, max_ms=3000)
check('damaged store (power-up garbage) -> started empty', note_count(st3) == 0)
st4 = run(rtc=T0, ram={NOTES: kept}, button=hold(1500, 1650, 4), max_ms=30000)
check('Bluetooth off: still sleeps between seconds', st4['sleeps'] >= 20, f"sleeps={st4['sleeps']}")


# ---------------- 3.3: your own faces from the phone ('P'), the MODE order ('R')
import cfenc
def longw(msg):
    ps = [msg[i:i + 60] for i in range(0, len(msg), 60)]
    return [b'+' + p for p in ps[:-1]] + [b'=' + ps[-1]] if len(ps) > 1 else [msg]
put = longw(b'P\x00' + cfenc.F91)
st = run(rtc=T0, button=BT, phone=phone(*put, b'F\x20', bytes([ord('L'), 32]), b'S'), max_ms=14000)
c = st['c2']['notifies']
check("'P' 0 + a face file -> stored, 'F' 32 shows it, 'L' 32 names it", b'OK P 0' in c and b'OK F' in c and b'L|32|MY F-91W' in c and m(st, 'face') == 32, str(c))
s1 = [x for x in c if x.startswith(b'S|')]
check("... 'S' carries a new own-faces sum", s1 and s1[0].split(b'|')[10] not in (b'', b'0'), str(s1))
shots['own_face'] = st['panel']
CF = SYMS['cf']
kept = st['read'](CF, 0x2F1C)
st2 = run(rtc=T0, ram={CF: kept, BKP2 - 4: struct.pack('<I', 0xA5000000 | 32 << 8 | 1)}, max_ms=4000)
check('after a restart: the face and the file are still there', m(st2, 'face') == 32)
bad = bytearray(kept); bad[40] ^= 0x5A
st3 = run(rtc=T0, ram={CF: bytes(bad), BKP2 - 4: struct.pack('<I', 0xA5000000 | 32 << 8 | 1)}, max_ms=4000)
check('a damaged store (power loss) -> dropped, back to Casio', m(st3, 'face') == 0)
st = run(rtc=T0, button=btn(tap(13500, M_), tap(14300, M_)), phone=phone(*put, b'R\x20\x0a\x00', b'F\x20'), max_ms=15500)
check("'R' 32 10 0 -> MODE goes my face -> F-91W -> Casio", m(st, 'face') == 0 and b'OK R 3' in st['c2']['notifies'], str(m(st, 'face')))
st = run(rtc=T0, button=btn(tap(13500, M_)), phone=phone(*put, b'R\x20\x0a', b'F\x0a'), max_ms=14800)
check('... and wraps round: F-91W -> my face', m(st, 'face') == 32)
st = run(rtc=T0, button=BT, phone=phone(*put, b'F\x20', b'p\x00'), max_ms=13000)
check("'p' 0 deletes it; the watch leaves it for Casio", m(st, 'face') == 0 and b'OK p' in st['c2']['notifies'])
st = run(rtc=T0, button=BT, phone=phone(*longw(b'P\x02' + cfenc.DRAWN), b'F\x22'), max_ms=16000)
check("3.4: a face with a drawing (%d bytes, in pieces) -> stored and shown" % len(cfenc.DRAWN), b'OK P 2' in st['c2']['notifies'] and m(st, 'face') == 34, str(st['c2']['notifies'][-3:]))
shots['own_drawing'] = st['panel']
import random
random.seed(3)
_big = cfenc.face('Noise', [cfenc.blk('DRAW', 10, 10, 40, 30, text=cfenc.rle([random.choice([0, 4, 1, None]) for _ in range(1200)], 40, 30))])
st = run(rtc=T0, button=BT, phone=phone(*longw(b'P\x03' + _big), b'F\x23'), max_ms=22000)
check("3.4: a %d-byte face (over the old 640-byte limit) -> stored and shown" % len(_big), len(_big) > 900 and b'OK P 3' in st['c2']['notifies'] and m(st, 'face') == 35, str(st['c2']['notifies'][-3:]))
st = run(rtc=T0, button=BT, phone=phone(*longw(b'P\x04' + cfenc.CARDS), b'F\x24'), max_ms=9600 + 400 * (len(longw(b'P\x04' + cfenc.CARDS))) + 400)
check("3.5: a face that deals its cards when it appears -> its animation runs", m(st, 'face') == 36 and m(st, 'animKind') == 6, 'anim=%d' % m(st, 'animKind'))
shots['own_cards'] = st['panel']
st = run(rtc=T0, button=BT, phone=phone(*longw(b'P\x04' + cfenc.CARDS), b'F\x24'), max_ms=9600 + 400 * (len(longw(b'P\x04' + cfenc.CARDS))) + 3500)
check("... and stops after it (1.2 s), the cards at rest", m(st, 'face') == 36 and m(st, 'animKind') == 0)
st = run(rtc=T0, button=BT, phone=phone(b'V\x01 4PM HEMA LAB', b'V\x09x'), max_ms=11500)
check("'V' 1 text -> kept for DATA pieces; a key past the end -> ERR V", b'OK V' in st['c2']['notifies'] and b'ERR V' in st['c2']['notifies'], str(st['c2']['notifies']))
st = run(rtc=T0, button=BT, phone=phone(b'P\x01XX', b'F\x21'), max_ms=11500)
check('not a face file -> refused, no face 33', b'ERR P' in st['c2']['notifies'] and b'ERR F' in st['c2']['notifies'])

old = bytearray(kept); old[0:4] = struct.pack('<I', 0x43466332)        # a 3.7 store: magic CFc2, the old ids in the order
no = 24                                                                  # nOrder (after magic, sum, len[8]); the order starts 4 later
old[no] = 2; old[no + 4] = 16; old[no + 5] = 10
import struct as _s
def _fnv(b):
    h = 2166136261
    for x in b: h = ((h ^ x) * 16777619) & 0xFFFFFFFF
    return h
old[4:8] = _s.pack('<I', _fnv(bytes(old[8:])))
st4 = run(rtc=T0, ram={CF: bytes(old), BKP2 - 4: struct.pack('<I', 0xA5000000 | 16 << 8 | 1)}, button=lambda t: 1 if 4000 <= t < 4150 else 0, max_ms=5000)
o4 = st4['read'](CF, 0x60)
check("3.8: a 3.7 store moves your face from id 16 to 32 (the MODE order and the face it was on), and MODE goes on to F-91W", m(st4, 'face') == 10 and o4[no + 4] == 32 and o4[0:4] == _s.pack('<I', 0x43466333), 'face %d order %s' % (m(st4, 'face'), list(o4[no + 4:no + 6])))
# ---------------- 3.6: battery
CASIO = {0x40002854: struct.pack('<I', 0xA5000000)}
a = run(rtc=T0, ram=CASIO, max_ms=70000); b = run(rtc=T0, ram=CASIO, max_ms=130000)
per_min = b['lines_sent'] - a['lines_sent']
check("3.6 seconds on demand: Casio after its lively minute is drawn once a minute (lines in a minute: %d)" % per_min, per_min < 60)
a2 = run(rtc=T0, ram={0x40002854: struct.pack('<I', 0xA5000002)}, max_ms=70000); b2 = run(rtc=T0, ram={0x40002854: struct.pack('<I', 0xA5000002)}, max_ms=130000)
check("... with seconds always on (saved bit 1) it still ticks every second (lines: %d)" % (b2['lines_sent'] - a2['lines_sent']), b2['lines_sent'] - a2['lines_sent'] > 300)
c = run(rtc=T0, ram=CASIO, button=lambda t: 1 if 75000 <= t < 75150 else 0, max_ms=100000)
check("... a press brings the seconds back for a minute", c['lines_sent'] - a['lines_sent'] > per_min + 200, 'lines %d' % (c['lines_sent'] - a['lines_sent']))
st = run(rtc=T0, button=BT, phone=phone(b'D\x01', b'S'), max_ms=11500)
bk = int.from_bytes(st['read'](0x40002854, 4), 'little')
check("'D' 1 -> seconds always, kept over a restart (backup register bit 1), and 'S' says so", b'OK D' in st['c2']['notifies'] and bk & 2 and any(x.startswith(b'S|') and x.split(b'|')[14] == b'1' for x in st['c2']['notifies']), hex(bk))
c = run(rtc=T0, ram=CASIO, button=lambda t: 1 if 75000 <= t < 75150 else 0, max_ms=90000)
check("3.6 short sleeps: while the face switch's toast shows, the watch sleeps between frames (%d short sleeps)" % c.get('short_sleeps', 0), c.get('short_sleeps', 0) > 50 and not c['err'], str(c['err']))

# ---------------- 3.7: QR wallet
import qrcode as _qr
PAY = '00020101021127830012com.p2pqrpay0111GXCHPHM2XXX02089996440303152170200000006560417DWQM4TK3JDO0EG1KS5204601653036085802PH5913JUAN DELA CRUZ6011Mandaluyong6304A1B2'
_q = _qr.QRCode(error_correction=_qr.constants.ERROR_CORRECT_L, border=0); _q.add_data(PAY); _q.make(fit=True)
_m = _q.get_matrix(); _n = len(_m)
_bits = bytearray((_n * _n + 7) // 8)
for _y in range(_n):
    for _x in range(_n):
        if _m[_y][_x]: _k = _y * _n + _x; _bits[_k >> 3] |= 0x80 >> (_k & 7)
U = b'U' + bytes([0, _n, 1, 5]) + b'GCASH' + bytes([7]) + b'JUAN D.' + bytes(_bits)
st = run(rtc=T0, button=btn((15000, 16400, L_)), phone=phone(*longw(U), b'S'), max_ms=17500)
shots['qr'] = st['panel']
import numpy as _np, cv2 as _cv
_PAL = [(26,28,25),(46,72,176),(60,150,64),(64,160,170),(200,46,42),(172,60,150),(214,190,58),(214,216,204)]
_img = _np.array([[_PAL[v & 7] for v in row] for row in st['panel']], dtype=_np.uint8)
_big = _cv.resize(_img, (144 * 8, 72 * 8), interpolation=_cv.INTER_NEAREST)
_big = _cv.copyMakeBorder(_big, 40, 40, 40, 40, _cv.BORDER_CONSTANT, value=(214, 216, 204))
_cv.imwrite('/tmp/qr_panel.png', _big[:, :, ::-1])
_dec, _, _ = _cv.QRCodeDetector().detectAndDecode(_big)
check("3.7 'U' stores a QR, holding LIGHT 1.2 s opens the wallet, and the screen scans back to the same text (%dx%d)" % (_n, _n),
      b'OK U' in st['c2']['notifies'] and _dec == PAY, 'decoded %r %s' % (_dec[:30], st['c2']['notifies'][-3:]))
check("... 'S' carries the wallet's checksum", any(x.startswith(b'S|') and len(x.split(b'|')) == 19 and x.split(b'|')[15] != b'0' for x in st['c2']['notifies']))
st = run(rtc=T0, button=btn(), phone=phone(b'U\x00\x00', b'U\x09\x00', b'U\x00\x50\x01'), max_ms=11500)
check("... 'U' slot 0 = delete; a bad slot or size -> ERR U", st['c2']['notifies'].count(b'OK U') == 1 and st['c2']['notifies'].count(b'ERR U') == 2, str(st['c2']['notifies'][-4:]))

print('ALL PASS' if all(results) else f'{results.count(False)} FAILED')
order = ['pulse', 'menu', 'music', 'macros', 'ai', 'nav', 'nav_now', 'note', 'note_long', 'tab', 'after_restart', 'own_face', 'own_drawing', 'own_cards', 'qr']
save([shots[k] for k in order if k in shots], 'v30_screens.png')
print('saved v30_screens.png:', [k for k in order if k in shots])
sys.exit(0 if all(results) else 1)
