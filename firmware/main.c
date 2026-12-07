/*
 * Ollee custom firmware v2 (Bluetooth on request).
 *   Display: JDI LPM009M360A MIP on the soldered pads
 *     SCLK PB3  SI PB5  SCS PB4  EXTCOMIN PB7  DISP PC12
 *   Time: the chip's RTC on the 32.768 kHz crystal (LSE), kept across resets; LSI fallback.
 *   Power: Stop 2 between seconds; wakes on the RTC 1 Hz tick or any button.
 *
 * Buttons (pressed = high): MODE PD0, LIGHT PD1, ALARM PE4
 *   MODE tap        next face
 *   MODE hold 3 s   set time (ALARM +, LIGHT -, MODE next field; fields: hour, min, year, month, day, 12/24)
 *   LIGHT           a button (3.9: the LED is never lit, it can't shine through the MIP)
 *   ALARM (24HR)    12/24 hour
 *   ALARM hold 3 s  Bluetooth on / off. like the Ollee firmware, it stays on (and comes back
 *                   on after an update or a restart) until 24HR is held again or the phone turns it off.
 *                   While on, the watch still sleeps (Stop 2) between radio events.
 *   v3.0 Pulse: the PULSE face (the last one) and the app screens (menu, music, macros, Ask AI,
 *         camera, maps, QR) in pulse_ui.c. On an app screen LIGHT is a button too, and holding
 *         MODE goes back. Notifications: MODE = done, 24HR = more / next. A tab on the other faces
 *         shows unread messages and the link.
 *   LIGHT+ALARM 3 s update mode (bootloader, flash with an STM32WB OTA app)
 */
#include <stdint.h>
#include <stddef.h>
#define FW_VER "3.9"
#ifndef FW_BUILD
#define FW_BUILD 0                                       /* CI passes a checksum of this source (its revision) */
#endif
void *memset(void *d, int c, size_t n) { uint8_t *p = d; while (n--) *p++ = (uint8_t) c; return d; }
void *memcpy(void *d, const void *s, size_t n) { uint8_t *p = d; const uint8_t *q = s; while (n--) *p++ = *q++; return d; }

void enter_ota(void);
void crash_ok(void);
int button_bits(void);   /* bit0 MODE(PD0), bit1 LIGHT(PD1), bit2 ALARM(PE4) */

#define REG(a) (*(volatile uint32_t *) (a))
/* RCC */
#define RCC_CR       REG(0x58000000)
#define RCC_CFGR     REG(0x58000008)
#define RCC_AHB2ENR  REG(0x5800004C)
#define RCC_APB1ENR1 REG(0x58000058)
#define RCC_BDCR     REG(0x58000090)
#define RCC_CSR      REG(0x58000094)
/* PWR */
#define PWR_CR1      REG(0x58000400)
#define PWR_C2CR1    REG(0x58000480)
/* RTC */
#define RTC_TR       REG(0x40002800)
#define RTC_DR       REG(0x40002804)
#define RTC_CR       REG(0x40002808)
#define RTC_ISR      REG(0x4000280C)
#define RTC_PRER     REG(0x40002810)
#define RTC_WUTR     REG(0x40002814)
#define RTC_WPR      REG(0x40002824)
#define RTC_SSR      REG(0x40002828)
#define RTC_BKP0R    REG(0x40002850)
#define RTC_BKP1R    REG(0x40002854)          /* our settings: 0xA5000000 | face << 8 | h24 */
#define RTC_BKP2R    REG(0x40002858)          /* Bluetooth wanted on: BT_WANT */
#define BT_WANT      0xB7000001u
#define CRASHES_NOW  REG(0x2001FFF4)          /* startup.c's crash count */
/* EXTI / SYSCFG */
#define EXTI_RTSR1   REG(0x58000800)
#define EXTI_FTSR1   REG(0x58000804)
#define EXTI_PR1     REG(0x5800080C)
#define EXTI_IMR1    REG(0x58000880)
#define EXTI_EMR1    REG(0x58000884)
#define SYSCFG_EXTICR1 REG(0x40010008)
#define SYSCFG_EXTICR2 REG(0x4001000C)
/* IWDG */
#define IWDG_KR      REG(0x40003000)
#define IWDG_PR      REG(0x40003004)
#define IWDG_RLR     REG(0x40003008)
#define IWDG_SR      REG(0x4000300C)
/* ADC1 */
#define ADC_ISR      REG(0x50040000)
#define ADC_CR       REG(0x50040008)
#define ADC_SMPR1    REG(0x50040014)
#define ADC_SQR1     REG(0x50040030)
#define ADC_DR       REG(0x50040040)
#define ADC_CCR      REG(0x50040308)
#define VREFINT_CAL  (*(volatile uint16_t *) 0x1FFF75AA)   /* raw reading at 3.6 V */
/* core */
#define SCB_SCR      REG(0xE000ED10)
#define SYST_CSR     REG(0xE000E010)
#define SYST_RVR     REG(0xE000E014)
#define SYST_CVR     REG(0xE000E018)
/* GPIO */
#define GPIO(p)      (0x48000000u + 0x400u * (p))
#define MODER(p)     REG(GPIO(p) + 0x00)
#define OTYPER(p)    REG(GPIO(p) + 0x04)
#define OSPEEDR(p)   REG(GPIO(p) + 0x08)
#define PUPDR(p)     REG(GPIO(p) + 0x0C)
#define BSRR(p)      REG(GPIO(p) + 0x18)

#define PA 0
#define PB 1
#define PC 2
#define SCLK 3
#define SCS 4
#define SI 5
#define EXTCOM 7
#define DISP 12

#define B_MODE  1
#define B_LIGHT 2
#define B_ALARM 4

#define BKP_MAGIC 0x32F2u
#ifndef ROTATE180
#define ROTATE180 1                /* 1 = picture turned 180 degrees (right way up in the case) */
#endif          /* same marker the official firmware uses for "calendar is set" */

static inline void hi(int port, int pin) { BSRR(port) = 1u << pin; }
static inline void lo(int port, int pin) { BSRR(port) = 1u << (pin + 16); }
static void out(int port, int pin, int level)
{
    if (level) hi(port, pin); else lo(port, pin);          /* set the level before the pin starts driving */
    OTYPER(port) &= ~(1u << pin);
    OSPEEDR(port) &= ~(3u << (2 * pin));
    PUPDR(port) &= ~(3u << (2 * pin));
    MODER(port) = (MODER(port) & ~(3u << (2 * pin))) | (1u << (2 * pin));
}

/* ---------------------------------------------------------------- awake-time clock (SysTick: 16 MHz, 32 MHz with Bluetooth on) */
static uint32_t lastCvr, rem, msNow, tpm = 16000u, dly = 3;
static uint32_t awakeMs;                                 /* 3.6 awake meter: SysTick only runs while awake */
static uint32_t nowMs(void)
{
    uint32_t c = SYST_CVR;
    uint32_t d = (lastCvr - c) & 0xFFFFFFu;
    lastCvr = c;
    rem += d;
    msNow += rem / tpm;
    awakeMs += rem / tpm;
    rem %= tpm;
    return msNow;
}
static void delayUs(int us)
{
#ifdef FASTSIM
    (void) us; return;
#endif
    for (volatile int i = 0; i < us * (int) dly; i++) {}
}
static inline void feed(void) { IWDG_KR = 0xAAAA; }

/* wait for (reg & mask) == want, at most `loops` polls; returns 1 on success */
static int waitFor(volatile uint32_t *reg, uint32_t mask, uint32_t want, uint32_t loops)
{
    while (loops--) { if ((*reg & mask) == want) return 1; }
    return 0;
}

/* ---------------------------------------------------------------- display */
static int battMv, battery;
static int awakeLastHour = -1, hourStartSec = -1, lastHourSeen = -1;   /* 3.6 awake meter */
static uint32_t awakeHourStart;
const char *clockSrc = "LSE";
#include "faces.c"
/* 12/24 and the face survive a restart (Bluetooth off restarts the chip, so did a link drop with "BT OFF") */
static void saveSettings(void) { RTC_BKP1R = 0xA5000000u | (uint32_t) (w_face() & 0xFF) << 8 | (uint32_t) w_getSecAlways() << 1 | (uint32_t) h24; }

static uint8_t vcom;                       /* COM polarity for panels that take it over serial */
/* the panel takes SCLK at 1 MHz typical, 2 MHz at most: hold each half clock about 0.5 us
   (spinN tracks the CPU clock), instead of the old ~2.5 us, so a full screen goes ~5x faster */
static uint32_t spinN = 1;
static inline void spin(void)
{
#ifndef FASTSIM
    for (volatile uint32_t i = 0; i < spinN; i++) {}
#endif
}
static void spiByte(uint8_t b)
{
    for (int i = 7; i >= 0; i--)
    {
        if (b & (1u << i)) hi(PB, SI); else lo(PB, SI);
        spin();
        hi(PB, SCLK);
        spin();
        lo(PB, SCLK);
    }
}
static uint8_t pkt[31];
static uint8_t outfb[W * H] __attribute__((aligned(4)));   /* fb fitted into the case window: what is sent */
static int setMode;
static void sendLine(int L)
{
    pkt[0] = 0x80 | vcom;
    pkt[1] = (uint8_t) (L + 1);
    for (int i = 2; i < 31; i++) pkt[i] = 0;
#if ROTATE180
    int x = 143 - L, bit = 0;                            /* panel mounted upside down in the F-91W case */
#else
    int x = L, bit = 0;
#endif
    for (int h = 0; h < 72; h++)
    {
#if ROTATE180
        int y = h;
#else
        int y = 71 - h;
#endif
        uint8_t c = outfb[y * W + x];
        if (c & 4) pkt[2 + (bit >> 3)] |= 0x80 >> (bit & 7);
        bit++;
        if (c & 2) pkt[2 + (bit >> 3)] |= 0x80 >> (bit & 7);
        bit++;
        if (c & 1) pkt[2 + (bit >> 3)] |= 0x80 >> (bit & 7);
        bit++;
    }
    hi(PB, SCS);
    delayUs(6);
    for (int i = 0; i < 31; i++) spiByte(pkt[i]);
    delayUs(2);
    lo(PB, SCS);
    delayUs(6);
}
static void panelCmd(uint8_t c)
{
    hi(PB, SCS);
    delayUs(6);
    spiByte(c);
    spiByte(0x00);
    delayUs(2);
    lo(PB, SCS);
    delayUs(6);
}
/* once a second: flip the panel's COM polarity (EXTCOMIN pulse, plus the serial bit) */
static void comInvert(void)
{
    hi(PB, EXTCOM);
    delayUs(20);
    lo(PB, EXTCOM);
    vcom ^= 0x40;
    panelCmd(0x00 | vcom);                 /* "no update" command, carries the COM bit */
}
static uint32_t shownSum[W];               /* 3.6: a checksum of each panel line as last sent (was a copy of the screen) */
static int shownValid;
static uint32_t colSum(int x) { uint32_t h = 2166136261u; for (int y = 0; y < H; y++) h = (h ^ outfb[y * W + x]) * 16777619u; return h; }
static void flush(void)                    /* send only the panel lines (screen columns) that changed */
{
    w_fit(outfb, !setMode);                /* squeeze the picture into the case window */
    const uint8_t *dirty = w_fitDirty();   /* 3.6: only the columns that may have changed */
    for (int x = 0; x < W; x++)
    {
        if (shownValid && !dirty[x]) continue;
        uint32_t cs = colSum(x);
        if (shownValid && cs == shownSum[x]) continue;
#if ROTATE180
        sendLine(143 - x);
#else
        sendLine(x);
#endif
        shownSum[x] = cs;
        feed();
    }
    shownValid = 1;
}

/* ---------------------------------------------------------------- watchdog */
static void iwdg_init(void)
{
    IWDG_KR = 0xCCCC;                      /* start (no-op if the official firmware already did) */
    IWDG_KR = 0x5555;
    IWDG_PR = 4;                           /* /64 -> ~500 Hz */
    IWDG_RLR = 2500;                       /* ~5 s, same as the official firmware */
    waitFor(&IWDG_SR, 7u, 0u, 200000);
    feed();
}

/* ---------------------------------------------------------------- RTC */
typedef struct { int h, m, s, y, mo, d, wd; } Time;     /* y 0..99, mo 1..12, wd 0 = Sunday */
static int rtcFresh;                                     /* calendar was not running: ask for the time */
static uint32_t secsSinceBoot;

static int bcd(uint32_t v) { return (int) ((v >> 4) * 10 + (v & 15)); }
static uint32_t tobcd(int v) { return (uint32_t) ((v / 10) << 4 | (v % 10)); }
static int weekday(int y, int m, int d)                 /* Sakamoto, 0 = Sunday, y = full year */
{
    static const int t[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    if (m < 3) y -= 1;
    return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}
static int monthDays(int y, int m)
{
    static const uint8_t md[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m == 2 && (y % 4) == 0) return 29;               /* 2000..2099 */
    return md[m - 1];
}
static void rtc_unlock(void) { RTC_WPR = 0xCA; RTC_WPR = 0x53; }
static void rtc_lock(void) { RTC_WPR = 0xFF; }

static void rtc_set(const Time *t)
{
    int wd = weekday(2000 + t->y, t->mo, t->d);
    rtc_unlock();
    RTC_ISR = RTC_ISR | (1u << 7);                       /* INIT */
    if (waitFor(&RTC_ISR, 1u << 6, 1u << 6, 400000))     /* INITF */
    {
        RTC_TR = tobcd(t->h) << 16 | tobcd(t->m) << 8 | tobcd(t->s);
        RTC_DR = tobcd(t->y) << 16 | (uint32_t) (wd ? wd : 7) << 13 | tobcd(t->mo) << 8 | tobcd(t->d);
        RTC_CR &= ~(1u << 6);                            /* 24 h format */
    }
    RTC_ISR = RTC_ISR & ~(1u << 7);                      /* leave init: the calendar runs again */
    rtc_lock();
    RTC_BKP0R = BKP_MAGIC;                               /* the official firmware keeps this time too */
}

static void rtc_read(Time *t)
{
    /* after Stop the shadow registers are stale until RSF is set again */
    rtc_unlock();
    RTC_ISR = 0x0001FF5Fu;                               /* clear RSF (and keep INIT = 0), flags untouched */
    rtc_lock();
    waitFor(&RTC_ISR, 1u << 5, 1u << 5, 20000);
    uint32_t tr = RTC_TR, dr = RTC_DR;                   /* TR first: locks DR until it is read */
    t->h = bcd((tr >> 16) & 0x3F); t->m = bcd((tr >> 8) & 0x7F); t->s = bcd(tr & 0x7F);
    t->y = bcd((dr >> 16) & 0xFF); t->mo = bcd((dr >> 8) & 0x1F); t->d = bcd(dr & 0x3F);
    t->wd = (int) ((dr >> 13) & 7) % 7;
    if (t->mo < 1 || t->mo > 12) t->mo = 1;
    if (t->d < 1 || t->d > 31) t->d = 1;
    if (t->h > 23) t->h = 0;
    if (t->m > 59) t->m = 0;
    if (t->s > 59) t->s = 0;
}

static void rtc_clear_wakeup(void)
{
    RTC_ISR = ~((1u << 10) | (1u << 7)) | (RTC_ISR & (1u << 7));   /* WUTF */
    EXTI_PR1 = 1u << 19;
}

static void rtc_init(void)
{
    RCC_APB1ENR1 |= 1u << 10;                            /* RTCAPB clock */
    (void) RCC_APB1ENR1;
    PWR_CR1 |= 1u << 8;                                  /* DBP: backup domain writable */
    for (volatile int i = 0; i < 1000; i++) {}

    uint32_t bd = RCC_BDCR;
    int sel = (int) ((bd >> 8) & 3u);
    int running = (bd & (1u << 15)) && sel == 1 && (bd & (1u << 1)) && (RTC_ISR & (1u << 4));
    if (!running && (bd & (1u << 15)) && sel == 2 && (RTC_ISR & (1u << 4)))
    {
        /* earlier fallback to LSI: keep that calendar (LSI itself stops on reset, restart it) */
        RCC_CSR |= 1u;
        waitFor(&RCC_CSR, 2u, 2u, 400000);
        clockSrc = "LSI";
        running = 1;
    }
    if (!running)
    {
        rtcFresh = 1;
        if (sel != 0)                                    /* wrong/stopped source: reset the backup domain */
        {
            RCC_BDCR = bd | (1u << 16);
            RCC_BDCR = bd & ~(1u << 16) & ~(3u << 8) & ~(1u << 15);
        }
        RCC_BDCR = (RCC_BDCR & ~(3u << 3)) | (1u << 0);  /* LSE on, low drive (as the official firmware) */
        uint32_t t0 = nowMs();
        int ok = 0;
        while (nowMs() - t0 < 3000)
        {
            feed();
            if (RCC_BDCR & (1u << 1)) { ok = 1; break; }
        }
        if (ok)
        {
            RCC_BDCR = (RCC_BDCR & ~(3u << 8)) | (1u << 8);   /* RTC clock = LSE */
            RCC_BDCR |= 1u << 15;
            rtc_unlock();
            RTC_ISR = RTC_ISR | (1u << 7);
            if (waitFor(&RTC_ISR, 1u << 6, 1u << 6, 400000)) RTC_PRER = (15u << 16) | 2047u;   /* 1 Hz */
            RTC_ISR = RTC_ISR & ~(1u << 7);
            rtc_lock();
        }
        else
        {
            /* no crystal: run on the internal ~32 kHz oscillator (drifts a few minutes a day) */
            RCC_BDCR &= ~1u;
            RCC_CSR |= 1u;                               /* LSI1 on */
            waitFor(&RCC_CSR, 2u, 2u, 400000);
            RCC_BDCR = (RCC_BDCR & ~(3u << 8)) | (2u << 8);
            RCC_BDCR |= 1u << 15;
            clockSrc = "LSI";
            rtc_unlock();
            RTC_ISR = RTC_ISR | (1u << 7);
            if (waitFor(&RTC_ISR, 1u << 6, 1u << 6, 400000)) RTC_PRER = (127u << 16) | 249u;
            RTC_ISR = RTC_ISR & ~(1u << 7);
            rtc_lock();
        }
        Time t = { 12, 0, 0, 26, 12, 4, 0 };
        rtc_set(&t);
    }

    /* 1 Hz wakeup timer on ck_spre */
    rtc_unlock();
    RTC_CR &= ~((1u << 10) | (1u << 14));               /* WUTE, WUTIE off */
    waitFor(&RTC_ISR, 1u << 2, 1u << 2, 400000);         /* WUTWF */
    RTC_WUTR = 0;                                        /* (0 + 1) x 1 s */
    RTC_CR = (RTC_CR & ~7u & ~(1u << 5)) | 4u;           /* WUCKSEL = ck_spre; BYPSHAD off (bootloader sets it) */
    RTC_CR |= (1u << 10) | (1u << 14);
    rtc_lock();
    rtc_clear_wakeup();
}

/* ---------------------------------------------------------------- wake sources and Stop 2 */
static void wake_init(void)
{
    SYSCFG_EXTICR1 = (SYSCFG_EXTICR1 & ~0x77u) | 0x33u;  /* EXTI0, EXTI1 <- port D */
    SYSCFG_EXTICR2 = (SYSCFG_EXTICR2 & ~0x7u) | 0x4u;    /* EXTI4 <- port E */
    uint32_t lines = (1u << 0) | (1u << 1) | (1u << 4) | (1u << 19);
    EXTI_IMR1 &= ~lines;                                 /* no interrupts: events only (WFE) */
    EXTI_RTSR1 |= lines;
    EXTI_FTSR1 &= ~lines;
    EXTI_EMR1 |= lines;
    EXTI_PR1 = lines;
    RCC_CFGR |= 1u << 15;                                /* STOPWUCK: wake up on HSI16 */
}

/* With Bluetooth on, CPU1 still stops between events, the way ST's own BLE examples do: the
   wireless core keeps the link, and its mailbox (IPCC, EXTI line 36) wakes CPU1. Before stopping,
   the two cores agree on the clock with hardware semaphores 3 (RCC) and 4 (stop entry); after,
   CPU1 puts its 32 MHz crystal clock back. Every wait is bounded. */
#define HSEM_R(n)    REG(0x58001400u + 4u * (n))
#define HSEM_RLR(n)  REG(0x58001480u + 4u * (n))
#define PWR_EXTSCR   REG(0x58000488)
#define RCC_SMPSCR   REG(0x58000024)
#define EXTI_IMR2    REG(0x58000890)
#define NVIC_ICPR1   REG(0xE000E284)
#define FLASH_ACR_   REG(0x58004000)
static int hsemTake(int n) { return HSEM_RLR(n) == 0x80000400u; }     /* 1-step lock by CPU1 */
static void hsemGive(int n) { HSEM_R(n) = 0x400u; }
static int hsemWait(int n) { for (int i = 0; i < 200000; i++) if (hsemTake(n)) return 1; return 0; }
static void toHSI(void)
{
    RCC_CR |= 1u << 8;
    waitFor(&RCC_CR, 1u << 10, 1u << 10, 200000);
    RCC_CFGR = (RCC_CFGR & ~3u) | 1u;
    RCC_SMPSCR &= ~3u;                                   /* SMPS clock: HSI */
    waitFor(&RCC_CFGR, 0xCu, 0x4u, 200000);
    FLASH_ACR_ = FLASH_ACR_ & ~7u;
}
void ble_clock_changed(uint32_t hz);
__attribute__((noinline)) void cpu_sleep(int radio)
{
    if (!radio) PWR_C2CR1 = (PWR_C2CR1 & ~7u) | 2u;      /* CPU2 (unused) allows Stop 2 */
    else
    {
        if (!hsemWait(3)) return;                        /* the core is busy with the clocks: try again later */
        if (hsemTake(4)) { if (PWR_EXTSCR & ((1u << 15) | (1u << 10))) { hsemGive(4); toHSI(); } }
        else toHSI();
        hsemGive(3);
        NVIC_ICPR1 = 1u << 12;                           /* IPCC RX: a new message pends it again and wakes us */
    }
    PWR_CR1 = (PWR_CR1 & ~7u) | 2u;                      /* Stop 2 on deep sleep */
    SCB_SCR |= 1u << 2;                                  /* SLEEPDEEP */
    __asm volatile("dsb\n wfe\n nop");
    SCB_SCR &= ~(1u << 2);
    if (radio)
    {
        hsemGive(4);
        if (hsemWait(3))
        {
            if ((RCC_CFGR & 0xCu) != 0x8u)               /* woke on HSI16: back to the 32 MHz crystal */
            {
                RCC_CR |= 1u << 16;
                FLASH_ACR_ = (FLASH_ACR_ & ~7u) | 1u;
                if (waitFor(&RCC_CR, 1u << 17, 1u << 17, 400000))
                {
                    RCC_CFGR = (RCC_CFGR & ~3u) | 2u;
                    waitFor(&RCC_CFGR, 0xCu, 0x8u, 200000);
                }
            }
            hsemGive(3);
        }
        ble_clock_changed((RCC_CFGR & 0xCu) == 0x8u ? 32000000u : 16000000u);
    }
}

/* ---------------------------------------------------------------- 3.6: short sleeps
   While something moves (an animation, a held button, the light, a message dropping in) the watch
   used to stay awake and spin between frames. Now it sleeps (Stop 2) until the next frame: the RTC
   wakeup timer is set to a short period (RTCCLK / 16 = 2048 Hz), and put back to the 1 Hz tick
   once nothing moves. SysTick stops in Stop 2, so the time asleep is read from the RTC's
   sub-seconds and added to the millisecond clock. */
static int wutTicks;                                     /* 0: the 1 Hz tick; else the short period */
static void wut_mode(int ticks)
{
    rtc_unlock();
    RTC_CR &= ~((1u << 10) | (1u << 14));                /* WUTE, WUTIE off */
    waitFor(&RTC_ISR, 1u << 2, 1u << 2, 400000);         /* WUTWF */
    if (ticks) { RTC_WUTR = (uint32_t) (ticks - 1); RTC_CR = RTC_CR & ~7u; }          /* RTCCLK / 16 */
    else { RTC_WUTR = 0; RTC_CR = (RTC_CR & ~7u) | 4u; }                              /* ck_spre: 1 Hz */
    RTC_CR |= (1u << 10) | (1u << 14);
    rtc_lock();
    rtc_clear_wakeup();
    wutTicks = ticks;
}
static int rtcSubMs(void)                                /* ms into the current minute, from the RTC */
{
    rtc_unlock();
    RTC_ISR = 0x0001FF5Fu;                               /* clear RSF */
    rtc_lock();
    waitFor(&RTC_ISR, 1u << 5, 1u << 5, 20000);
    uint32_t ss = RTC_SSR, tr = RTC_TR;
    (void) RTC_DR;                                       /* unlocks the shadows */
    int pre = (int) (RTC_PRER & 0x7FFFu);
    return bcd(tr & 0x7F) * 1000 + (pre - (int) (ss & 0xFFFFu)) * 1000 / (pre + 1);
}
static uint32_t asleepMs;                                /* 3.6 awake meter: time spent in Stop 2 */
static void clock_fast(int on);
static void shortSleep(int ms, int radio)
{
    if (ms < 2) ms = 2;
    clock_fast(0);                                       /* Stop 2 wakes on HSI16 anyway */
    int ticks = ms * 2048 / 1000;
    wut_mode(ticks < 2 ? 2 : ticks);                     /* re-armed: the next wake is ms from now */
    int a = rtcSubMs();
    cpu_sleep(radio);
    int el = rtcSubMs() - a;
    if (el < 0) el += 60000;
    if (el > 2000) el = ms;                              /* can't be: the RTC was being set */
    msNow += (uint32_t) el;
    asleepMs += (uint32_t) el;
}

/* ---------------------------------------------------------------- battery (VDD from the internal reference) */
static int batt_read(void)
{
    int mv = 0;
    RCC_AHB2ENR |= 1u << 13;                             /* ADC clock */
    (void) RCC_AHB2ENR;
    ADC_CCR = (ADC_CCR & ~(3u << 16)) | (1u << 16) | (1u << 22);   /* HCLK/1, VREFINT on */
    ADC_CR = 0;                                          /* leave deep power-down */
    ADC_CR = 1u << 28;                                   /* regulator on */
    for (volatile int i = 0; i < 2000; i++) {}
    ADC_CR = (1u << 28) | (1u << 31);                    /* calibrate */
    if (waitFor(&ADC_CR, 1u << 31, 0, 400000))
    {
        for (volatile int i = 0; i < 200; i++) {}
        ADC_ISR = 1u;                                    /* clear ADRDY */
        ADC_CR = (1u << 28) | 1u;                        /* enable */
        if (waitFor(&ADC_ISR, 1u, 1u, 400000))
        {
            ADC_SMPR1 = 7u;                              /* channel 0 (VREFINT): longest sample time */
            ADC_SQR1 = 0;                                /* 1 conversion, channel 0 */
            uint32_t sum = 0, n = 0;
            for (int k = 0; k < 4; k++)
            {
                ADC_ISR = 1u << 2;
                ADC_CR = (1u << 28) | 1u | (1u << 2);    /* start */
                if (!waitFor(&ADC_ISR, 1u << 2, 1u << 2, 400000)) break;
                sum += ADC_DR & 0xFFFu; n++;
            }
            if (n && sum) mv = (int) ((uint32_t) VREFINT_CAL * 3600u * n / sum);
            ADC_CR = (1u << 28) | 1u | (1u << 1);        /* disable */
            waitFor(&ADC_CR, 1u, 0, 400000);
        }
    }
    ADC_CR = 0;                                          /* regulator off */
    ADC_CR = 1u << 29;                                   /* deep power-down */
    ADC_CCR &= ~(1u << 22);
    RCC_AHB2ENR &= ~(1u << 13);
    if (mv < 1500 || mv > 3700) mv = 0;
    return mv;
}
/* A coin cell sags while the radio or the CPU works (an update, a busy minute) and recovers when
   left alone, so a single reading can look far too low. Keep the last hour's readings (every
   10 min) and go by the highest: that's the cell at rest. The percentage follows a CR20xx's
   discharge curve: flat near 2.9-3.0 V most of its life, falling fast below 2.7 V. */
static int battHist[6], battN;
static int battPct(int mv)
{
    static const int16_t V[6] = { 2500, 2600, 2700, 2800, 2900, 3000 }, P[6] = { 0, 8, 25, 50, 80, 100 };
    if (mv <= V[0]) return 0;
    for (int i = 1; i < 6; i++) if (mv <= V[i]) return P[i - 1] + (P[i] - P[i - 1]) * (mv - V[i - 1]) / (V[i] - V[i - 1]);
    return 100;
}
static void batt_update(void)
{
    int mv = batt_read();
    if (!mv) return;
    battHist[battN++ % 6] = mv;
    int rest = 0;
    for (int i = 0; i < 6; i++) if (battHist[i] > rest) rest = battHist[i];
    battMv = rest;
    battery = battPct(rest);
}

/* ---------------------------------------------------------------- LED (active-low, PA0 R, PA1 G, PA2 B) */
/* 3.9: the MIP screen covers the LED, so it is never lit: LIGHT no longer turns it on, news and alarms no
   longer blink it, and none of them keeps the CPU in its fast loop for it (2 s a press, 8 s a notification) */
#define LED_USED 0
static void led(int c)                                   /* 3.8: a colour (bits: 4 red, 2 green, 1 blue; 7 white), 0 = off */
{
    if (!LED_USED) c = 0;
    uint32_t v = 0;                                      /* all three pins in one write: no other colour on the way */
    v |= (c & 4) ? 1u << 16 : 1u << 0;
    v |= (c & 2) ? 1u << 17 : 1u << 1;
    v |= (c & 1) ? 1u << 18 : 1u << 2;
    BSRR(PA) = v;
}

/* ---------------------------------------------------------------- screens */
static void centered(int y, const char *s, int c, int scale) { text((W - textw(s, scale)) / 2, y, s, c, scale); }

static int setMode, field, sv[6];
static uint32_t lightDown; static int lightQr;   /* 3.7: holding LIGHT opens the QR wallet */                        /* hour, min, year, month, day, 24h */
static const char *FIELD[6] = { "HOUR", "MINUTE", "YEAR", "MONTH", "DAY", "12/24H" };
static void drawSet(int blink)
{
    clear(WH);
    fill(0, 0, W, 11, K);
    text(3, 2, "SET TIME", WH, 1);
    text(W - textw(FIELD[field], 1) - 3, 2, FIELD[field], YL, 1);
    char b[8];
    /* time, big */
    int x = 14, y = 16;
    int hcol = field == 0 && blink ? WH : K, mcol = field == 1 && blink ? WH : K;
    if (field == 0) fill(x - 2, y - 2, 40, 27, RD);
    if (field == 1) fill(x + 48, y - 2, 40, 27, RD);
    int h = sv[0];
    if (!sv[5]) { h %= 12; if (!h) h = 12; }
    digit7(x, y, 17, 23, 3, h / 10 ? h / 10 : (sv[5] ? 0 : -1), hcol, -1);
    digit7(x + 19, y, 17, 23, 3, h % 10, hcol, -1);
    fill(x + 40, y + 5, 3, 3, K); fill(x + 40, y + 15, 3, 3, K);
    digit7(x + 50, y, 17, 23, 3, sv[1] / 10, mcol, -1);
    digit7(x + 69, y, 17, 23, 3, sv[1] % 10, mcol, -1);
    const char *ampm = sv[5] ? "24H" : (sv[0] < 12 ? "AM" : "PM");
    if (field == 5) { fill(x + 90, y, 22, 11, RD); text(x + 92, y + 2, ampm, blink ? WH : YL, 1); }
    else text(x + 92, y + 2, ampm, RD, 1);
    /* date */
    y = 46;
    const int fx[3] = { 10, 70, 106 };                   /* year, month, day */
    for (int i = 0; i < 3; i++)
    {
        int f = 2 + i, sel = field == f;
        if (i == 0) { b[0] = '2'; b[1] = '0'; num2(b + 2, sv[2]); }
        else num2(b, sv[2 + i]);
        int w = textw(b, 2) + 4;
        if (sel) fill(fx[i] - 2, y - 2, w, 18, RD);
        text(fx[i], y, b, sel ? (blink ? WH : YL) : K, 2);
        if (i < 2) fill(fx[i] + textw(b, 2) + 3, y + 6, 6, 2, K);
    }
    text(2, 64, "A+  L-  M NEXT", BL, 1);
}

static void drawUpdate(int secsLeft)                     /* LIGHT+ALARM held: countdown to update mode */
{
    fill(4, 14, W - 8, 44, K);
    fill(6, 16, W - 12, 40, WH);
    centered(19, "UPDATE MODE", RD, 2);
    char b[2] = { (char) ('0' + secsLeft), 0 };
    if (secsLeft > 0) { centered(37, "KEEP HOLDING", K, 1); centered(46, b, K, 1); }
    else { centered(37, "OPEN OLLEE OTA APP", K, 1); centered(46, "TO FLASH FIRMWARE", K, 1); }
}

/* ---------------------------------------------------------------- main */
static Time now_t;
static int lastSec = -1;

/* ---------------------------------------------------------------- Bluetooth (ble_app.c) */
int ble_start(void);
void ble_poll(void);
int ble_send(const char *s);
void ble_second(void);
int ble_idle(void);
extern int ble_connected;
extern uint32_t boot_csr;
void app_restart(void);
enum { BT_OFF, BT_ON, BT_FAILED };
static int bt = BT_OFF;
static uint32_t btSince, btActive;                       /* turned on at / last activity */
static int btOta, btOff;
uint32_t ble_now_ms(void) { return nowMs(); }
void ble_feed(void) { feed(); }
void ble_clock_changed(uint32_t hz) { nowMs(); tpm = hz / 1000u; dly = 3u * (hz / 16000000u); spinN = hz / 16000000u; }
static void leaveSet(void);
void ble_on_time(int y, int mo, int d, int h, int m, int s)
{
    if (mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || m > 59 || s > 59 || y > 99) return;
    Time t = { h, m, s, y, mo, d, 0 };
    rtc_set(&t);
    rtcFresh = 0;
    setMode = 0;
    rtc_read(&now_t);
    lastSec = -1;
    toastT = 8; toastMsg = "TIME SYNCED";
    btActive = nowMs();
}
void ble_on_ota(void) { btOta = 1; }
void ble_on_off(void) { btOff = 1; }
static uint32_t blinkUntil;                              /* LED blinks until then (find me, a new notification) */
static int blinkFast, blinkC = 7;                        /* 3.8: in this colour (a timer green, an alarm yellow) */
static int put(char *r, const char *s) { int n = 0; while (s[n]) { r[n] = s[n]; n++; } r[n] = 0; return n; }
static char *putNum(char *r, int v) { char t[12]; int n = 0; if (v < 0) { *r++ = '-'; v = -v; } do t[n++] = (char) ('0' + v % 10); while (v /= 10); while (n) *r++ = t[--n]; *r = 0; return r; }
/* v2.3 commands (ble_app.c handles T, B and the update command, and joins long messages);
   3.3-3.5 add P p R V (custom.c: your own faces, MODE order, data from the phone):
 *   'N' h m flags app 0x1F title 0x1F body   notification (h > 23: now); flags bit0 = no LED blink
 *   'S'                                     status -> "S|ver|build|mV|pct|face|24h|clock|unread|faces|ownSum"
 *   'L' n                                   face name -> "L|n|NAME"
 *   'F' n                                   show face n
 *   'H' 0/1                                 12 / 24 hour
 *   'Z'                                     find me: the LED blinks for 8 s
 *   'X'                                     forget every notification on the watch
 * Every one answers on NUS TX, so the phone sends the next only after the answer. */
int ble_on_cmd(const uint8_t *b, int n, char *r)
{
    btActive = nowMs();
    if (w_uiCmd(b, n, r)) return 1;                      /* Pulse: N M G g K C Q A O W (pulse_ui.c) */
    switch (b[0])
    {
    case 'S':
    {
        char *e = r + put(r, "S|" FW_VER "|");
        e = putNum(e, FW_BUILD); *e++ = '|';
        e = putNum(e, battMv); *e++ = '|';
        e = putNum(e, battery); *e++ = '|';
        e = putNum(e, face); *e++ = '|';
        e = putNum(e, h24); *e++ = '|';
        *e++ = clockSrc[2]; *e++ = '|';
        e = putNum(e, w_noteCount()); *e++ = '|';
        e = putNum(e, NFACES); *e++ = '|';
        e = putNum(e, (int) w_cfSum()); *e++ = '|';     /* your own faces + MODE order: Pulse resends when it differs */
        /* 3.6: the awake meter (ms awake in the last whole hour, -1 = none yet; this hour so far;
           seconds into this hour) and seconds on demand (0) or always (1) */
        e = putNum(e, awakeLastHour); *e++ = '|';
        e = putNum(e, (int) (awakeMs - awakeHourStart)); *e++ = '|';
        e = putNum(e, now_t.m * 60 + now_t.s - hourStartSec); *e++ = '|';
        e = putNum(e, w_getSecAlways()); *e++ = '|';
        e = putNum(e, w_qrSum()); *e++ = '|';            /* 3.7: your QR codes: Pulse resends when it differs */
        /* 3.8: your own faces' first id (32; 16 before), the timers' and alarms' settings (0 = never
           set: Pulse sends its own), the data bank */
        e = putNum(e, w_own0()); *e++ = '|';
        e = putNum(e, w_timeSum()); *e++ = '|';
        putNum(e, w_dataSum());
        return 1;
    }
    case 'D':                                            /* 3.6: 'D' 1 = seconds all the time, 0 = on demand */
    {
        if (n < 2) return put(r, "ERR D");
        w_secAlways(b[1] != 0);
        saveSettings();
        return put(r, "OK D");
    }
    case 'L':
        if (n < 2 || !faceOk(b[1])) return put(r, "ERR L");
        { char *e = r + put(r, "L|"); e = putNum(e, b[1]); *e++ = '|'; put(e, faceName(b[1])); }
        return 1;
    case 'F':
        if (n < 2 || !faceOk(b[1])) return put(r, "ERR F");
        w_setFace(b[1]);
        return put(r, "OK F");
    case 'H':
        if (n < 2) return put(r, "ERR H");
        h24 = b[1] ? 1 : 0;
        saveSettings();
        toastT = 6; toastMsg = h24 ? "24 HOUR" : "12 HOUR";
        return put(r, "OK H");
    case 'Z':
        if (LED_USED) { blinkUntil = nowMs() + 8000; blinkFast = 0; blinkC = 7; }   /* 3.9: the toast says it (no LED)*/
        toastT = 30; toastMsg = "HERE I AM";
        return put(r, "OK Z");
    case 'X':
        noteClear();
        return put(r, "OK X");
    }
    return put(r, "ERR ?");
}

static void render(int t_ms)
{
    uiBt = bt;                                           /* INFO face: Bluetooth tile */
    w_link(bt == BT_ON ? (ble_connected ? 2 : 1) : 0);   /* Pulse: the heartbeat and the screens */
    if (setMode) { drawSet((t_ms / 300) & 1); return; }
    int wd = now_t.wd;
    w_tick(now_t.h, now_t.m, now_t.s, wd, now_t.d, now_t.mo - 1, 2000 + now_t.y, 0);
}

static void enterSet(void)
{
    setMode = 1; field = 0;
    sv[0] = now_t.h; sv[1] = now_t.m; sv[2] = now_t.y; sv[3] = now_t.mo; sv[4] = now_t.d; sv[5] = h24;
}
static void leaveSet(void)
{
    Time t = { sv[0], sv[1], 0, sv[2], sv[3], sv[4], 0 };
    int md = monthDays(2000 + t.y, t.mo);
    if (t.d > md) t.d = md;
    rtc_set(&t);
    h24 = sv[5];
    saveSettings();
    setMode = 0;
    rtcFresh = 0;
    rtc_read(&now_t);
    lastSec = now_t.s;
    toastT = 6; toastMsg = "TIME SAVED";
}
static void bump(int dir)
{
    static const int lo_[6] = { 0, 0, 0, 1, 1, 0 }, hi_[6] = { 23, 59, 99, 12, 31, 1 };
    int f = field, v = sv[f] + dir;
    int top = hi_[f];
    if (f == 4) top = monthDays(2000 + sv[2], sv[3]);
    if (v > top) v = lo_[f];
    if (v < lo_[f]) v = top;
    sv[f] = v;
    if (f == 2 || f == 3) { int md = monthDays(2000 + sv[2], sv[3]); if (sv[4] > md) sv[4] = md; }
}

/* ---------------------------------------------------------------- 48 MHz while a face animates
   Normally the CPU runs from HSI16. While an animation plays (and Bluetooth is off) it switches
   to MSI at 48 MHz so each frame is drawn 3x faster, then drops back; Stop 2 always wakes on
   HSI16 anyway. CPU2 is held at /2 so its clock stays within 32 MHz. */
#define FLASH_ACR    REG(0x58004000)
#define RCC_EXTCFGR  REG(0x58000108)
static int fastClk;
static void clock_fast(int on)
{
    if (on == fastClk) return;
    nowMs();
    if (on)
    {
        RCC_EXTCFGR = (RCC_EXTCFGR & ~(0xFu << 4)) | (8u << 4);        /* CPU2 clock = SYSCLK / 2 */
        waitFor(&RCC_EXTCFGR, 1u << 17, 1u << 17, 100000);
        FLASH_ACR = (FLASH_ACR & ~7u) | 2u;                            /* 2 wait states for 48 MHz */
        if ((FLASH_ACR & 7u) != 2u) return;
        RCC_CR &= ~1u;                                                 /* MSI off to change its range */
        waitFor(&RCC_CR, 2u, 0u, 100000);
        RCC_CR = (RCC_CR & ~(0xFu << 4)) | (11u << 4);                 /* range 11 = 48 MHz */
        RCC_CR |= 1u;
        if (!waitFor(&RCC_CR, 2u, 2u, 200000)) return;                 /* MSIRDY */
        RCC_CFGR = RCC_CFGR & ~3u;                                     /* SYSCLK = MSI */
        if (!waitFor(&RCC_CFGR, 0xCu, 0x0u, 200000)) { RCC_CFGR = (RCC_CFGR & ~3u) | 1u; return; }
        tpm = 48000u; dly = 9; spinN = 3;
    }
    else
    {
        RCC_CFGR = (RCC_CFGR & ~3u) | 1u;                              /* back to HSI16 */
        waitFor(&RCC_CFGR, 0xCu, 0x4u, 200000);
        tpm = 16000u; dly = 3; spinN = 1;
        FLASH_ACR = FLASH_ACR & ~7u;                                   /* 0 wait states */
        RCC_EXTCFGR = RCC_EXTCFGR & ~(0xFu << 4);
        RCC_CR &= ~1u;                                                 /* MSI off */
    }
    fastClk = on;
}

static void bt_on(void)
{
    if (bt != BT_OFF) return;
    clock_fast(0);
    clear(WH);
    centered(24, "BLUETOOTH", K, 2);
    centered(46, "STARTING...", K, 1);
    flush();
    shownValid = 0;
    if (ble_start())
    {
        bt = BT_ON;
        btSince = btActive = nowMs();
        RTC_BKP2R = BT_WANT;                             /* stays on, also after an update or a restart */
        SCB_SCR |= 1u << 4;                              /* SEVONPEND: a radio message wakes WFE */
        EXTI_IMR2 |= 1u << 4;                            /* EXTI 36 (IPCC CPU1 RX) wakes from Stop 2 */
        toastT = 8; toastMsg = "BLUETOOTH ON";
    }
    else
    {
        bt = BT_FAILED;                                  /* keep working without it; restart later */
        btSince = nowMs();
        toastT = 8; toastMsg = "BT FAILED";
    }
}
static void bt_restart(const char *why)                  /* the only clean way to stop the wireless core */
{
    RTC_BKP2R = 0;                                       /* turned off on purpose: stays off */
    clear(WH);
    centered(22, why, K, 2);
    if (button_bits()) centered(44, "LET GO", BL, 1);
    flush();
    /* a button still held at the restart would open update mode (startup.c): wait for it */
    for (uint32_t t0 = nowMs(); button_bits() && nowMs() - t0 < 10000; ) feed();
    app_restart();
}

int main(void)
{
    /* HSI16, AHB /1 (the bootloader may have left HSE/PLL running; we never touch them) */
    RCC_CR |= 1u << 8;
    waitFor(&RCC_CR, 1u << 10, 1u << 10, 400000);
    RCC_CFGR &= ~(0xFu << 4);
    RCC_CFGR = (RCC_CFGR & ~3u) | 1u;
    waitFor(&RCC_CFGR, 0xCu, 0x4u, 400000);
    SYST_RVR = 0xFFFFFF;
    SYST_CVR = 0;
    SYST_CSR = 5;                                        /* processor clock, no interrupt */
    lastCvr = SYST_CVR;
    RCC_AHB2ENR |= 7u;                                   /* GPIOA..C */

    out(PB, SCLK, 0); out(PB, SI, 0); out(PB, SCS, 0); out(PB, EXTCOM, 0);
    out(PC, DISP, 0);
    out(PA, 0, 1); out(PA, 1, 1); out(PA, 2, 1);           /* LED off (active-low) */

    panelCmd(0x20);                                      /* clear the panel memory */
    hi(PC, DISP);
    /* start-up window: for 3 s after power-up, holding any button 1 s goes to update mode.
       Runs before the watchdog, RTC and sleep setup, so the bootloader gets a clean chip. */
#ifndef SIM_NOWIN
    if (boot_csr & (1u << 27))                           /* power-up (battery in), not a restart */
    {
        clear(WH);
        centered(14, "OLLEE v" FW_VER, K, 2);
        centered(36, "HOLD ANY BUTTON", K, 1);
        centered(46, "FOR UPDATE MODE", K, 1);
        flush();
        uint32_t t0 = nowMs(), held = 0, heldFrom = 0;
        while (nowMs() - t0 < 3000)
        {
            if (button_bits())
            {
                if (!held) { held = 1; heldFrom = nowMs(); }
                if (nowMs() - heldFrom >= 1000)
                {
                    clear(WH);
                    drawUpdate(0);
                    flush();
                    enter_ota();
                }
            }
            else held = 0;
        }
    }
#endif


    iwdg_init();
    noteCheck();                                         /* unread notifications survive a restart */
    cfCheck();                                           /* and your own faces */
    w_qrCheck();                                         /* and your QR codes */
    w_toolsCheck();                                      /* 3.8: timers, alarms, the stopwatch, scores, the data bank */
    rtc_init();
    wake_init();
    battery = 0;                                         /* no sample value: measured below */
    batt_update();

    if ((RTC_BKP1R >> 24) == 0xA5u)                     /* remembered 12/24 setting and face */
    {
        h24 = (int) (RTC_BKP1R & 1u);
        w_secAlways((int) (RTC_BKP1R >> 1 & 1u));         /* 3.6: seconds all the time, or on demand */
        w_restoreFace((int) (RTC_BKP1R >> 8 & 0xFFu));
    }
    rtc_read(&now_t);
    if (rtcFresh)                                        /* power was lost or just updated: */
    {
        bt_on();                                         /* let the phone send the time */
        rtc_read(&now_t);
        if (rtcFresh) enterSet();                        /* or set it by hand */
    }
    else if (RTC_BKP2R == BT_WANT && CRASHES_NOW == 0) bt_on();   /* it was on: back on (not after a crash) */

    int prev = button_bits();                            /* ignore whatever is held right now */
    uint32_t modeDown = 0, comboDown = 0, ledUntil = 0, lastAct = 0, lastRender = 0, repeatAt = 0;
    int modeHeld = 0, modeLong = 0, combo = 0, ledOn = 0, dirty = 1, alarmHeld = 0, alarmCombo = 0, alarmLong = 0, lightUi = 0, lightCombo = 0;
    uint32_t alarmDown = 0;
    lastAct = nowMs();

    for (;;)
    {
        feed();
        uint32_t t = nowMs();
        rtc_read(&now_t);
        rtc_clear_wakeup();
        int newSec = now_t.s != lastSec;
        if (newSec)
        {
            lastSec = now_t.s;
            comInvert();
            if (secsSinceBoot < 1000000u) secsSinceBoot++;
            if (secsSinceBoot == 120) crash_ok();        /* 2 healthy minutes: forget earlier crashes */
            if (now_t.s == 30 && now_t.m % 10 == 0) batt_update();
            /* 3.8: timers and alarms, checked in this wake (no wakeups of their own) */
            if (!setMode && w_second(now_t.h, now_t.m, now_t.s, now_t.wd, now_t.d, now_t.mo, 2000 + now_t.y)) dirty = 1;
            if (now_t.h != lastHourSeen)                 /* the awake meter's hours */
            {
                if (lastHourSeen >= 0) awakeLastHour = hourStartSec == 0 ? (int) (nowMs(), awakeMs - awakeHourStart) : -1;
                hourStartSec = lastHourSeen >= 0 ? 0 : now_t.m * 60 + now_t.s;
                lastHourSeen = now_t.h;
                awakeHourStart = awakeMs;
            }
        }

        int b = button_bits();
        int down = b & ~prev, up = prev & ~b;
        prev = b;
        if (down || up) { lastAct = t; dirty = 1; w_clockMs(2000 + now_t.y, now_t.mo, now_t.d, now_t.h, now_t.m, now_t.s, rtcSubMs()); }   /* 3.8: the stopwatch's ms */
        if (down) { w_wake(); w_noteTouch(); }           /* any press: the Tic faces animate again for a minute */

        /* LIGHT + ALARM for 3 s: update mode */
        if ((b & (B_LIGHT | B_ALARM)) == (B_LIGHT | B_ALARM))
        {
            if (!combo) { combo = 1; comboDown = t; }
            uint32_t held = t - comboDown;
            if (held >= 3000)
            {
                led(0);
                render(t);
                drawUpdate(0);
                flush();
                enter_ota();
            }
        }
        else combo = 0;

        if (setMode)
        {
            if (down & B_MODE) { modeHeld = 1; modeLong = 0; modeDown = t; }
            if (modeHeld && !modeLong && (b & B_MODE) && t - modeDown >= 3000) { modeLong = 1; leaveSet(); }
            if ((up & B_MODE) && modeHeld)
            {
                modeHeld = 0;
                if (!modeLong && setMode) { field++; if (field > 5) leaveSet(); }
            }
            if (!combo && setMode)
            {
                if (down & B_ALARM) { bump(+1); repeatAt = t + 600; }
                else if (down & B_LIGHT) { bump(-1); repeatAt = t + 600; }
                else if ((b & (B_ALARM | B_LIGHT)) && (int32_t) (t - repeatAt) >= 0)
                {
                    bump((b & B_ALARM) ? +1 : -1);
                    repeatAt = t + 150;
                    dirty = 1;
                }
            }
            if (setMode && t - lastAct > 60000) leaveSet();      /* idle a minute: keep what is shown */
        }
        else if (w_editing())                            /* 3.8: setting a timer or an alarm on its face */
        {
            if (down & B_MODE) { modeHeld = 1; modeLong = 0; modeDown = t; }
            if (modeHeld && !modeLong && (b & B_MODE) && t - modeDown >= 1500) { modeLong = 1; w_editDone(); }   /* hold: save now */
            if ((up & B_MODE) && modeHeld) { modeHeld = 0; if (!modeLong) w_editNext(); }
            if (!combo)
            {
                if (down & B_ALARM) { w_editBump(+1); repeatAt = t + 600; }
                else if (down & B_LIGHT) { w_editBump(-1); repeatAt = t + 600; }
                else if ((b & (B_ALARM | B_LIGHT)) && (int32_t) (t - repeatAt) >= 0) { w_editBump((b & B_ALARM) ? +1 : -1); repeatAt = t + 150; dirty = 1; }
            }
            alarmHeld = 0; lightQr = 1; lightUi = 1;     /* no Bluetooth toggle, no QR, no light while setting */
            if (t - lastAct > 60000) w_editDone();       /* idle a minute: keep what is shown */
        }
        else
        {
            if (down & B_MODE) { modeHeld = 1; modeLong = 0; modeDown = t; }
            if (modeHeld && !modeLong && (b & B_MODE) && w_uiUp() && t - modeDown >= 800) { modeLong = 1; w_uiBack(); dirty = 1; }   /* app screen: hold = back */
            if (modeHeld && !modeLong && (b & B_MODE) && t - modeDown >= 3000) { modeLong = 1; if (!w_faceSet()) enterSet(); }   /* 3.8: TIMER and ALARM set their own */
            if ((up & B_MODE) && modeHeld)
            {
                modeHeld = 0;
                if (!modeLong) w_button(1);              /* next face, menu, or the screen's own action */
            }
            if (down & B_ALARM) { alarmHeld = 1; alarmCombo = 0; alarmLong = 0; alarmDown = t; }
            if (combo || (b & B_LIGHT)) alarmCombo = 1;
            if (alarmHeld && !alarmCombo && !alarmLong && (b & B_ALARM) && t - alarmDown >= 3000)
            {
                alarmLong = 1;                           /* 24HR held 3 s: Bluetooth on / off */
                if (bt == BT_OFF) { bt_on(); dirty = 1; }
                else bt_restart("BT OFF");
            }
            if ((up & B_ALARM) && alarmHeld)
            {
                alarmHeld = 0;
                if (!alarmCombo && !alarmLong)
                {
                    if (!w_button(2))                    /* notifications, the route, app screens... */
                    { h24 = !h24; saveSettings(); toastT = 6; toastMsg = h24 ? "24 HOUR" : "12 HOUR"; }   /* 24HR button */
                }
            }
            if (down & B_LIGHT) { lightDown = t; lightQr = 0; lightCombo = 0; }
            if ((b & B_LIGHT) && (b & (B_ALARM | B_MODE))) lightCombo = 1;
            if ((b & B_LIGHT) && !(b & B_ALARM) && !lightUi && !lightQr && !w_uiUp() && t - lightDown >= 1200)
            { lightQr = 1; w_qrOpen(); dirty = 1; }      /* 3.7: hold LIGHT on a face: your QR codes */
            if ((down & B_LIGHT) && w_uiLight()) { lightUi = 1; w_button(0); }   /* on an app screen LIGHT is a button */
            else if (down & B_LIGHT) w_light();          /* your face may play its animation on LIGHT */
            if ((up & B_LIGHT) && !lightUi && !lightQr && !lightCombo && !combo && w_lightTap()) dirty = 1;   /* 3.8: LIGHT let go: lap, next timer... */
            if (!(b & B_LIGHT)) lightUi = 0;
            if (LED_USED && (b & B_LIGHT) && !lightUi) ledUntil = t + 2000;
        }
        int wantLed = !setMode && !combo && (int32_t) (ledUntil - t) > 0;
        { int bl = w_blink(); if (bl && LED_USED) { blinkUntil = t + (uint32_t) bl; blinkFast = 1; blinkC = w_blinkCol(); } }   /* Pulse (or a timer, an alarm) wants the LED */
        int blinking = (int32_t) (blinkUntil - t) > 0;
        if (blinking && !wantLed && !setMode && !combo) wantLed = (t / (blinkFast ? 150u : 250u)) & 1;
        if (wantLed != ledOn) { ledOn = wantLed; led(ledOn ? ((int32_t) (ledUntil - t) > 0 ? 7 : blinkC) : 0); }

        if (bt == BT_ON)
        {
            ble_poll();
            if (btOta)
            {
                led(0);
                render(t);
                drawUpdate(0);
                flush();
                enter_ota();
            }
            if (btOff) bt_restart("BT OFF");
            if (newSec) ble_second();
            static int wasLinked;
            if (ble_connected != wasLinked) { wasLinked = ble_connected; dirty = 1; }   /* the heartbeat changes */
            for (const char *e; (e = w_event()); ) ble_send(e);   /* Pulse events: !M|p ... */
        }
        else if (bt == BT_FAILED && !setMode && (int32_t) (nowMs() - btSince) > 3000) bt_restart("BT FAILED");

        { static int keptFace = -1; if (w_face() != keptFace) { keptFace = w_face(); saveSettings(); } }   /* remember the face */
        if (w_uiDirty()) dirty = 1;                      /* the phone sent something to show */
        int anim = !setMode && w_anim();                 /* a face animation is running: ~20 frames a second */
        if (bt == BT_OFF) clock_fast(anim);
        int fast = b || ledOn || blinking || setMode || toastT > 0 || w_noteBusy() || bt == BT_FAILED || anim;
        /* a new second only needs a new picture when something on it changes every second:
           most faces show hours and minutes, so they're drawn once a minute (the panel keeps
           showing them; COM still flips every second above) */
        static int drawnMin = -1;
        int secDraw = newSec && (setMode || now_t.m != drawnMin || w_everySecond());
        if (secDraw || dirty || (fast && t - lastRender >= (anim ? 50u : 250u)))
        {
            if (anim) w_step((int) (nowMs() - lastRender));   /* keep animations at their real speed */
            render(t);
            drawnMin = now_t.m;
            if (combo && t - comboDown >= 500) drawUpdate((int) (3 - (t - comboDown) / 1000));
            flush();
            lastRender = t;
            dirty = 0;
        }

        if (fast)
        {
            /* 3.6: sleep until the next frame (animations: 20 a second) or 20 ms (buttons held,
               the light, a toast), instead of spinning; a press still wakes it at once */
            uint32_t since = nowMs() - lastRender;
            int want = anim ? (since >= 50u ? 2 : (int) (50u - since)) : 20;
            if (want > 20) want = 20;
            if (bt == BT_ON) { ble_poll(); if (ble_idle() && !w_uiDirty()) shortSleep(want, 1); }
            else shortSleep(want, 0);
        }
        else
        {
            modeHeld = 0; alarmHeld = 0;
            clock_fast(0);
            if (wutTicks) wut_mode(0);                   /* back to the 1 Hz tick */
            if (bt == BT_ON) { ble_poll(); if (ble_idle() && !w_uiDirty()) cpu_sleep(1); }   /* Stop 2 until a second, a button or the radio */
            else cpu_sleep(0);                           /* Stop 2 until the next second or a button */
        }
    }
}
