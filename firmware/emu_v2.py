"""Emulate Ollee firmware v2 (v1 + a mock of the wireless core) the way the bootloader starts it.
Models: RCC ready bits and reset flags, backup domain (LSE/LSI, RTC on/off), the RTC calendar,
wakeup timer and its flag, Stop 2 via WFE (time jumps to the next wake event), EXTI event lines,
the independent watchdog, the ADC reading of VREFINT, buttons, and the MIP's bit-banged SPI."""
import struct, subprocess, sys, datetime as dt
from unicorn import *
from unicorn.arm_const import *

BASE = 0x08007000
def syms(elf): return {l.split()[2]: int(l.split()[0], 16) for l in subprocess.check_output(['arm-none-eabi-nm', elf]).decode().splitlines() if len(l.split()) == 3}
SYMS = syms('sim_v2.elf')
SYMS_WIN = syms('sim_v2win.elf')
VREF_CAL = 1655
ROT = True                     # firmware built with ROTATE180 (default)


def bcd(v): return ((v // 10) << 4) | (v % 10)
def unbcd(v): return (v >> 4) * 10 + (v & 15)


def run(button=lambda ms: 0, csr=0, magic=False, crashes=0, rtc=None, lse_ok=True, max_ms=20000,
        vdd_mv=2950, stop_when=None, fault_at=None, lsi_warm=False, rtc_cr=None, win=False, c2=True, phone=(), hse_ok=True, ram=None, count=False, prof=None):
    img = open('sim_v2win.bin' if win else 'sim_v2.bin', 'rb').read()
    S = SYMS_WIN if win else SYMS
    mu = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
    mu.mem_map(0x08000000, 0x100000); mu.mem_write(BASE, img)
    mu.mem_map(0x1FFF0000, 0x10000); mu.mem_write(0x1FFF75AA, struct.pack('<H', VREF_CAL))
    mu.mem_map(0x20000000, 0x40000)
    mu.mem_map(0x40000000, 0x20000000); mu.mem_map(0xE0000000, 0x100000)
    for _a, _b in (ram or {}).items(): mu.mem_write(_a, bytes(_b))   # RAM (and backup registers) kept across a restart
    if magic:
        mu.mem_write(0x2001FFF0, struct.pack('<II', 0xC0DEB007, crashes))
    st = dict(ms=0.0, cvr=0, reset=None, panel=[[0] * 144 for _ in range(72)], cur=None, pb=0, ext_rises=0,
              lines_sent=0, cmds=[], csr=csr, lsi=0, bdcr=0, init=0, pend_tr=None, pend_dr=None,
              sleeps=0, awake_reads=0, last_feed=0.0, wdog_bite=None, deadlock=False, led=[], sleep_log=[],
              wutf_clear_idx=-1, err=None)
    # RTC state
    if rtc:                                    # already running from before (backup domain kept)
        st['base'] = rtc; st['ms0'] = 0.0; st['inits'] = 1
        st['bdcr'] = 0x8000 | 0x100 | 0x3       # RTCEN, RTCSEL=LSE, LSEON, LSERDY
        if lsi_warm: st['bdcr'] = 0x8000 | 0x200
        if rtc_cr is not None: mu.mem_write(0x40002808, struct.pack('<I', rtc_cr))
        mu.mem_write(0x40002850, struct.pack('<I', 0x32F2))
        mu.mem_write(0x40002810, struct.pack('<I', (15 << 16) | 2047))
    else:
        st['base'] = dt.datetime(2000, 1, 1); st['ms0'] = 0.0; st['inits'] = 0

    def ms(): return st['ms']
    def sec_idx(): return int((st['ms'] - st['ms0']) // 1000)
    def now_dt():
        if st['init']: return st['frozen']
        return st['base'] + dt.timedelta(seconds=sec_idx())
    def reg(a): return int.from_bytes(mu.mem_read(a, 4), 'little')
    def wut_on():
        cr = reg(0x40002808)
        return (cr >> 10) & 1 and (cr & 7) == 4
    def wutf(): return (wut_on() and sec_idx() > st['wutf_clear_idx']) or st.get('swutf', False)
    def wut_short():                              # 3.6: WUCKSEL = RTCCLK/16 (2048 Hz), WUTR + 1 ticks
        cr = reg(0x40002808)
        return (cr >> 10) & 1 and (cr & 7) == 0

    def rd(uc, acc, a, size, v, d):
        a4 = a & ~3
        val = int.from_bytes(uc.mem_read(a4, 4), 'little')
        if a4 == 0x58000000:
            val |= 1 << 10
            val = (val & ~2) | ((val & 1) << 1)                      # MSIRDY follows MSION
            if val & (1 << 16) and hse_ok: val |= 1 << 17
        elif a4 == 0x58000008: val = (val & ~0xC) | ((val & 3) << 2)
        elif a4 == 0x58000108: val |= (1 << 16) | (1 << 17)        # prescaler flags always ready
        elif a4 == 0x58000094: val = st['csr'] | st['lsi'] | (st['lsi'] << 1)
        elif a4 == 0x58000090:
            b = st['bdcr']
            b = (b | 2) if (b & 1 and lse_ok) else (b & ~2)
            val = b
        elif a4 == 0x48000C10: val = button(ms()) & 3
        elif a4 == 0x48001010: val = (button(ms()) & 4) << 2
        elif a4 == 0xE000E018:
            st['awake_reads'] += 1; st['ms'] += 1.0
            sw = reg(0x58000008) & 3
            tpm = 32000 if sw == 2 else 48000 if sw == 0 else 16000
            st['fast_reads'] = st.get('fast_reads', 0) + (sw == 0)
            st['cvr'] = (st['cvr'] - tpm) & 0xFFFFFF; val = st['cvr']
            cpu2_tick(uc)
            if st['ms'] >= max_ms: uc.emu_stop()
        elif a4 == 0x40002800:
            t = now_dt(); val = bcd(t.hour) << 16 | bcd(t.minute) << 8 | bcd(t.second)
        elif a4 == 0x40002804:
            t = now_dt(); val = bcd(t.year % 100) << 16 | (t.isoweekday()) << 13 | bcd(t.month) << 8 | bcd(t.day)
        elif a4 == 0x40002828:                                       # SSR: counts down 2047..0 through each second
            frac = 0 if st['init'] else ((st['ms'] - st['ms0']) % 1000) / 1000.0
            val = 2047 - int(frac * 2048)
        elif a4 == 0x4000280C:
            val = (st['inits'] << 4) | (1 << 5) | (st['init'] << 6) | (st['init'] << 7) | (1 << 2) | (wutf() << 10)
        elif a4 == 0x50040008:
            val &= ~(1 << 31)
            if val & 2: val &= ~3
        elif a4 == 0x50040000: val = 0x5
        elif a4 == 0x50040040: val = int(VREF_CAL * 3600 / vdd_mv)
        uc.mem_write(a4, struct.pack('<I', val & 0xFFFFFFFF))

    def wr(uc, acc, a, size, v, d):
        a4 = a & ~3
        if a4 == 0x58000094:
            if v & (1 << 23): st['csr'] = 0
            st['lsi'] = v & 1
        elif a4 == 0x58000090:
            if v & (1 << 16):
                st['bdcr'] = 0; st['inits'] = 0; st['bdrst'] = st.get('bdrst', 0) + 1
                uc.mem_write(0x40002800, b'\0' * 0x60)
            else: st['bdcr'] = v & ~2
        elif a4 == 0x4000280C:
            newinit = (v >> 7) & 1
            if newinit and not st['init']:
                st['frozen'] = now_dt(); st['init'] = 1
            elif not newinit and st['init']:
                st['init'] = 0
                if st['pend_tr'] is not None or st['pend_dr'] is not None:
                    t = st['frozen']
                    tr = st['pend_tr'] if st['pend_tr'] is not None else 0
                    dr = st['pend_dr']
                    st['base'] = dt.datetime(2000 + unbcd(dr >> 16 & 0xFF), unbcd(dr >> 8 & 0x1F), unbcd(dr & 0x3F),
                                             unbcd(tr >> 16 & 0x3F), unbcd(tr >> 8 & 0x7F), unbcd(tr & 0x7F))
                    st['inits'] = 1; st['pend_tr'] = st['pend_dr'] = None
                else:
                    st['base'] = st['frozen']
                st['ms0'] = st['ms']; st['wutf_clear_idx'] = -1
            if not (v >> 10) & 1: st['wutf_clear_idx'] = sec_idx(); st['swutf'] = False
        elif a4 == 0x40002800 and st['init']: st['pend_tr'] = v
        elif a4 == 0x40002804 and st['init']: st['pend_dr'] = v
        elif a4 == 0x40003000 and (v & 0xFFFF) == 0xAAAA: st['last_feed'] = ms()
        elif a4 == 0x40003000 and (v & 0xFFFF) == 0xCCCC: st['iwdg_started'] = True
        elif a4 == 0x48000018:
            st['led'].append((round(ms()), v))

    def wr_aircr(uc, acc, a, size, v, d):
        if (v & 0xFFFF0004) == 0x05FA0004:
            st['reset'] = (round(ms()), bytes(uc.mem_read(0x20000000, 3)).hex())
            uc.emu_stop()

    def handle(bits):
        by = [int(''.join(map(str, bits[i:i + 8])), 2) for i in range(0, len(bits) - len(bits) % 8, 8)]
        if len(by) == 31 and by[0] & 0x80:
            x = by[1] - 1; data = int.from_bytes(bytes(by[2:29]), 'big')
            for h in range(72):
                v = (data >> (216 - 3 * (h + 1))) & 7
                if ROT: st['panel'][h][143 - x] = v
                else: st['panel'][71 - h][x] = v
            st['lines_sent'] += 1
        elif len(by) == 2:
            st['cmds'].append(by[0])
            if by[0] == 0x20: st['panel'] = [[0] * 144 for _ in range(72)]

    def wr_gpiob(uc, acc, a, size, v, d):
        old = st['pb']; new = (old | (v & 0xFFFF)) & ~((v >> 16) & 0xFFFF)
        if (new >> 7 & 1) and not (old >> 7 & 1): st['ext_rises'] += 1
        if (new >> 4 & 1) and not (old >> 4 & 1): st['cur'] = []
        if not (new >> 4 & 1) and (old >> 4 & 1) and st['cur'] is not None: handle(st['cur']); st['cur'] = None
        if (new >> 3 & 1) and not (old >> 3 & 1) and st['cur'] is not None: st['cur'].append(new >> 5 & 1)
        st['pb'] = new

    wfe = None
    cs = S['cpu_sleep'] & ~1
    code = img[cs - BASE: cs - BASE + 0x60]
    for i in range(0, len(code) - 1, 2):
        if code[i:i + 2] == b'\x20\xbf': wfe = cs + i; break
    assert wfe, 'wfe not found'

    def sleep_hook(uc, addr, size, d):
        # Stop 2 check: SLEEPDEEP + LPMS=Stop2 on both CPUs
        ok = (reg(0xE000ED10) & 4) and (reg(0x58000400) & 7) == 2 and (reg(0x58000480) & 7) >= 2 and (reg(0x58000008) >> 15) & 1
        if not ok: st['err'] = 'bad Stop2 setup'; uc.emu_stop(); return
        emr, rtsr, imr = reg(0x58000884), reg(0x58000800), reg(0x58000880)
        t0 = ms(); b0 = button(t0)
        nxt = None
        if (emr >> 19) & 1 and (rtsr >> 19) & 1 and wut_on() and not wutf():
            nxt = st['ms0'] + (sec_idx() + 1) * 1000
        short = None
        if (emr >> 19) & 1 and (rtsr >> 19) & 1 and wut_short() and not wutf():
            short = t0 + (reg(0x40002814) + 1) * 1000.0 / 2048
            nxt = short
            st['short_sleeps'] = st.get('short_sleeps', 0) + 1
        if wutf(): st['err'] = 'slept with WUTF still set (no more RTC events)'
        # Bluetooth on: the wireless core's mailbox (EXTI 36 + SEVONPEND) wakes CPU1 when the phone does something
        radio = (reg(0x58000890) >> 4) & 1 and (reg(0xE000ED10) >> 4) & 1
        if radio:
            st['radio_sleeps'] = st.get('radio_sleeps', 0) + 1
            if c2s['c2to1'] & ~reg(0x58000C04) & 0x3F: nxt = t0
            elif c2s['phone']:
                pt = max(c2s['phone'][0][0], t0)
                if nxt is None or pt < nxt: nxt = pt
        horizon = nxt if nxt else t0 + 600000
        t = t0; bw = None
        while t < horizon:
            t += 5
            nb = button(t)
            rise = nb & ~b0
            lines = ((rise & 1) and emr & 1) or ((rise & 2) and emr & 2) or ((rise & 4) and emr & 16)
            if lines: bw = t; break
            b0 = nb
        wake = bw if bw is not None else nxt
        if wake is None: st['deadlock'] = True; uc.emu_stop(); return
        if short is not None and bw is None: st['swutf'] = True
        st['slept_ms'] = st.get('slept_ms', 0.0) + (wake - t0)
        if wake - st['last_feed'] > 5000 and st['wdog_bite'] is None: st['wdog_bite'] = round(wake)
        st['ms'] = float(wake); st['sleeps'] += 1
        st['sleep_log'].append((round(t0), round(wake), 'btn' if bw is not None else 'rtc'))
        st['resume'] = addr + 2
        uc.emu_stop()

    # ---------------- hardware semaphores (1-step lock: read RLR; release: write R with the core id)
    hsem = {}                                                    # n -> 1 CPU1 holds it
    def hsem_rd(uc, acc, a, size, v, d):
        n = ((a & ~3) - 0x58001480) // 4
        if hsem.get(n, 0) in (0, 1): hsem[n] = 1; val = 0x80000400
        else: val = 0x80000800
        uc.mem_write(a & ~3, struct.pack('<I', val))
    def hsem_wr(uc, acc, a, size, v, d):
        n = ((a & ~3) - 0x58001400) // 4
        if v == 0x400 and hsem.get(n) == 1: hsem[n] = 0
    mu.hook_add(UC_HOOK_MEM_READ, hsem_rd, begin=0x58001480, end=0x580014FF)
    mu.hook_add(UC_HOOK_MEM_WRITE, hsem_wr, begin=0x58001400, end=0x5800147F)
    st['hsem'] = hsem

    # ---------------- mock wireless core (CPU2) speaking ST's mailbox protocol ----------------
    c2s = dict(booted=False, ready_sent=False, c1to2=0, c2to1=0, heap=0x20034000, next_handle=0x10,
               cmds=[], adv=False, conn=False, rx_handle=None, chars=[], notifies=[], phone=list(phone))
    st['c2'] = c2s
    def rd32(a): return int.from_bytes(mu.mem_read(a, 4), 'little')
    def wr32(a, v): mu.mem_write(a, struct.pack('<I', v & 0xFFFFFFFF))
    def table(i): return rd32(rd32(0x20030000 + 4 * i))          # MB_RefTable_t entries
    def list_tail(q, node):
        last = rd32(q + 4)
        wr32(node, q); wr32(node + 4, last); wr32(last, node); wr32(q + 4, node)
    def new_evt(evtcode, payload, typ=0x04):
        a = c2s['heap']; c2s['heap'] += (8 + 3 + len(payload) + 3) & ~3
        mu.mem_write(a + 8, bytes([typ, evtcode, len(payload)]) + bytes(payload))
        return a
    def post_ble(evtcode, payload):
        bt = rd32(0x20030000 + 4)                                    # p_ble_table
        q = rd32(bt + 8)                                             # pevt_queue
        list_tail(q, new_evt(evtcode, payload))
        c2s['c2to1'] |= 1
    def post_sys(subevt, payload):
        sysq = rd32(rd32(0x20030000 + 12) + 4)                       # p_sys_table->sys_queue
        list_tail(sysq, new_evt(0xFF, struct.pack('<H', subevt) + bytes(payload), typ=0x12))
        c2s['c2to1'] |= 2
    def new_handle():
        h = c2s['next_handle']; c2s['next_handle'] += 4; return h
    def ble_cmd():
        buf = rd32(rd32(0x20030000 + 4))                             # pcmd_buffer
        raw = bytes(mu.mem_read(buf + 8, 4 + 255))
        op = raw[1] | raw[2] << 8; plen = raw[3]; prm = raw[4:4 + plen]
        c2s['cmds'].append(op)
        ret = b''
        if op == 0xFC8A: ret = struct.pack('<HHH', new_handle(), new_handle(), new_handle())     # aci_gap_init
        elif op == 0xFD02: ret = struct.pack('<H', new_handle())                       # aci_gatt_add_service
        elif op == 0xFD04:                                                         # aci_gatt_add_char
            h = new_handle(); ret = struct.pack('<H', h); c2s['chars'].append(h)
            if len(c2s['chars']) == 1: c2s['rx_handle'] = h
        elif op == 0xFC83: c2s['adv'] = True                                       # set_discoverable
        elif op == 0xFD06 and c2s['conn']: c2s['notifies'].append(bytes(prm[6:6 + prm[5]]))   # update_char_value
        post_ble(0x0E, bytes([1, op & 0xFF, op >> 8, 0]) + ret)
    def sys_cmd():
        buf = rd32(rd32(0x20030000 + 12))                            # p_sys_table->pcmd_buffer
        raw = bytes(mu.mem_read(buf + 8, 4))
        op = raw[1] | raw[2] << 8
        c2s['cmds'].append(op)
        # system command responses have no list header: evtserial at the start of the buffer
        mu.mem_write(buf, bytes([0x13, 0x0E, 4, 1, op & 0xFF, op >> 8, 0]))
        c2s['c1to2'] &= ~2                                           # channel free again -> CPU1 sees it as done
    def cpu2_tick(uc):
        if c2 and c2s['booted'] and not c2s['ready_sent'] and st['ms'] >= c2s['boot_ms'] + 30:
            c2s['ready_sent'] = True
            post_sys(0x9200, [0x00])                                 # READY, wireless stack running
        while c2s['phone'] and st['ms'] >= c2s['phone'][0][0] and (c2s['adv'] if c2s['phone'][0][1] == 'connect' else c2s['conn']):
            _, act, arg = c2s['phone'].pop(0)
            if act == 'connect':
                c2s['conn'] = True; c2s['adv'] = False
                post_ble(0x3E, bytes([0x01, 0x00, 0x01, 0x08, 0x01, 0x00]) + bytes(13))
            elif act == 'write':
                h = c2s['rx_handle'] + 1
                post_ble(0xFF, struct.pack('<HHHHH', 0x0C01, 0x0801, h, 0, len(arg)) + bytes(arg))
            elif act == 'disconnect':
                c2s['conn'] = False
                post_ble(0x05, bytes([0x00, 0x01, 0x08, 0x13]))
    def ipcc_rd(uc, acc, a, size, v, d):
        a4 = a & ~3
        if a4 == 0x58000C0C: uc.mem_write(a4, struct.pack('<I', c2s['c1to2']))
        elif a4 == 0x58000C1C: uc.mem_write(a4, struct.pack('<I', c2s['c2to1']))
    def ipcc_wr(uc, acc, a, size, v, d):
        a4 = a & ~3
        if a4 == 0x58000C08:
            c2s['c2to1'] &= ~(v & 0x3F)                              # CPU1 acknowledges CPU2's flags
            setf = (v >> 16) & 0x3F
            c2s['c1to2'] |= setf
            if c2 and c2s['booted']:
                if setf & 1: c2s['c1to2'] &= ~1; ble_cmd()           # BLE command
                if setf & 2: sys_cmd()                               # system command
                if setf & 8: c2s['c1to2'] &= ~8                      # buffers handed back
        elif a4 == 0x5800040C and v & (1 << 15) and not c2s['booted']:
            c2s['booted'] = True; c2s['boot_ms'] = st['ms']
    mu.hook_add(UC_HOOK_MEM_READ, ipcc_rd, begin=0x58000C0C, end=0x58000C1F)
    mu.hook_add(UC_HOOK_MEM_WRITE, ipcc_wr, begin=0x58000C08, end=0x58000C0B)
    mu.hook_add(UC_HOOK_MEM_WRITE, ipcc_wr, begin=0x5800040C, end=0x5800040F)

    for lo_, hi_ in [(0x58000000, 0x58000003), (0x58000008, 0x5800000B), (0x58000090, 0x58000097),
                     (0x48000C10, 0x48000C13), (0x48001010, 0x48001013), (0xE000E018, 0xE000E01B),
                     (0x40002800, 0x4000280F), (0x40002828, 0x4000282B), (0x50040000, 0x50040003), (0x50040008, 0x5004000B), (0x50040040, 0x50040043), (0x58000108, 0x5800010B)]:
        mu.hook_add(UC_HOOK_MEM_READ, rd, begin=lo_, end=hi_)
    for lo_, hi_ in [(0x58000090, 0x58000097), (0x40002800, 0x4000280F), (0x40003000, 0x40003003), (0x48000018, 0x4800001B)]:
        mu.hook_add(UC_HOOK_MEM_WRITE, wr, begin=lo_, end=hi_)
    mu.hook_add(UC_HOOK_MEM_WRITE, wr_aircr, begin=0xE000ED0C, end=0xE000ED0F)
    mu.hook_add(UC_HOOK_MEM_WRITE, wr_gpiob, begin=0x48000418, end=0x4800041B)
    mu.hook_add(UC_HOOK_CODE, sleep_hook, begin=wfe, end=wfe)
    # HW_IPCC_Enable does SEV; WFE (clear our own event flag): just step over both
    he = S['HW_IPCC_Enable'] & ~1
    hb = img[he - BASE: he - BASE + 0x50]
    def skip_hook(uc, addr, size, d):
        st['resume'] = addr + 2; uc.emu_stop()
    for i in range(0, len(hb) - 1, 2):
        if hb[i:i + 2] in (b'\x40\xbf', b'\x20\xbf'):
            mu.hook_add(UC_HOOK_CODE, skip_hook, begin=he + i, end=he + i)

    if count:                                    # rough work done: Thumb instructions run (2 bytes each, close enough)
        st['insns'] = 0
        if prof is None:
            def blk(uc, addr, size, d): st['insns'] += size // 2
        else:
            def blk(uc, addr, size, d):
                st['insns'] += size // 2
                if st['ms'] >= prof.get('from', 0): prof[addr] = prof.get(addr, 0) + size // 2
        mu.hook_add(UC_HOOK_BLOCK, blk)
    sp, reset = struct.unpack('<II', img[:8])
    mu.reg_write(UC_ARM_REG_SP, sp)
    pc = reset
    faulted = False
    while st['reset'] is None and st['ms'] < max_ms and not st['deadlock'] and not st['err']:
        st['resume'] = None
        if fault_at and not faulted and st['ms'] >= fault_at:
            faulted = True; pc = S['Fault_Handler']
        try:
            mu.emu_start(pc | 1, 0, count=5_000_000)
        except UcError as e:
            st['err'] = '%s at %#x' % (e, mu.reg_read(UC_ARM_REG_PC)); break
        pc = st['resume'] if st['resume'] else mu.reg_read(UC_ARM_REG_PC)
        if st['ms'] - st['last_feed'] > 5000 and st['wdog_bite'] is None and st['reset'] is None:
            st['wdog_bite'] = round(st['ms'])
        if stop_when and stop_when(st): break
    st['mem'] = lambda a, n=4: int.from_bytes(mu.mem_read(a, n), 'little')
    st['read'] = lambda a, n: bytes(mu.mem_read(a, n))
    st['time'] = now_dt()
    st['bdcr_final'] = st['bdcr']; st['inits_final'] = st['inits']
    st['regs'] = {k: reg(a) for k, a in [('PRER', 0x40002810), ('CR', 0x40002808), ('WUTR', 0x40002814),
                                         ('BKP0', 0x40002850), ('EMR1', 0x58000884), ('RTSR1', 0x58000800),
                                         ('IMR1', 0x58000880), ('EXTICR1', 0x40010008), ('EXTICR2', 0x4001000C)]}
    return st


PAL = [(26, 28, 25), (46, 72, 176), (60, 150, 64), (64, 160, 170), (200, 46, 42), (172, 60, 150), (214, 190, 58), (214, 216, 204)]
def save(panels, name, cols=2):
    from PIL import Image
    S = 3; rows = (len(panels) + cols - 1) // cols
    out = Image.new('RGB', (cols * (144 * S + 10), rows * (72 * S + 10)), (90, 90, 90))
    for i, f in enumerate(panels):
        im = Image.new('RGB', (144, 72)); im.putdata([PAL[v] for row in f for v in row]); im = im.resize((144 * S, 72 * S), Image.NEAREST)
        out.paste(im, ((i % cols) * (144 * S + 10), (i // cols) * (72 * S + 10)))
    out.save(name)
