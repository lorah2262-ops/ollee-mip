/*
 * Startup for Ollee custom firmware v1, loaded by the ST BLE_Ota bootloader at 0x08007000.
 *
 * v1 is for daily wear, so a single glitch must not wipe the app (entering OTA erases it).
 * Ways back to the bootloader (STM_OTA, flash with the Ollee OTA app):
 *   - any button held while power comes on (checked first, before anything else runs)
 *   - LIGHT + ALARM held 3 s while running (handled in main.c)
 *   - 3 crashes in a row (fault or watchdog reset) without 2 healthy minutes in between
 * A single fault or watchdog reset just restarts the watch.
 */
#include <stdint.h>

#define REG(a) (*(volatile uint32_t *) (a))
#define RCC_AHB2ENR  REG(0x5800004C)
#define RCC_CSR      REG(0x58000094)
#define SCB_AIRCR    REG(0xE000ED0C)
#define GPIOD_MODER  REG(0x48000C00)
#define GPIOD_PUPDR  REG(0x48000C0C)
#define GPIOD_IDR    REG(0x48000C10)
#define GPIOE_MODER  REG(0x48001000)
#define GPIOE_PUPDR  REG(0x48001000 + 0x0C)
#define GPIOE_IDR    REG(0x48001000 + 0x10)

#define RCC_APB1ENR1 REG(0x58000058)
#define PWR_CR1      REG(0x58000400)
#define RTC_CR       REG(0x40002808)
#define RTC_ISR      REG(0x4000280C)
#define RTC_WUTR     REG(0x40002814)
#define RTC_WPR      REG(0x40002824)

#define OTA_REQ      ((volatile uint8_t *) 0x20000000)
#define RUN_MAGIC    REG(0x2001FFF0)          /* set while this app runs; survives a reset, not power-off */
#define RUN_MAGIC_V  0xC0DEB007u
#define CRASHES      REG(0x2001FFF4)          /* crash count, kept across resets */
#define CRASH_LIMIT  3u

extern uint32_t _estack, _sidata, _sdata, _edata, __bss_start, __bss_end;
int main(void);
uint32_t boot_csr;                                               /* reset flags at start-up (main.c) */

static void sys_reset(void)
{
    __asm volatile("dsb");
    SCB_AIRCR = 0x05FA0004u | (SCB_AIRCR & 0x700u);
    __asm volatile("dsb");
    for (;;) {}
}

/* The RTC lives in the backup domain, so our settings survive a reset. The bootloader's BLE timer
   server divides by (4 - WUCKSEL) and skips RTC init when the calendar is already set: with our
   1 Hz setting (WUCKSEL = 4) it divides by zero and never advertises. Put back what the official
   firmware leaves: wakeup timer off, WUCKSEL = 0 (RTCCLK/16). The calendar keeps running. */
void rtc_handback(void)
{
    RCC_APB1ENR1 |= 1u << 10;                                    /* RTC APB clock */
    (void) RCC_APB1ENR1;
    PWR_CR1 |= 1u << 8;                                          /* DBP */
    RTC_WPR = 0xCA; RTC_WPR = 0x53;
    RTC_CR &= ~((1u << 14) | (1u << 10));                        /* WUTIE, WUTE off */
    for (int i = 0; i < 400000 && !(RTC_ISR & (1u << 2)); i++) {}   /* WUTWF */
    RTC_CR &= ~7u;                                               /* WUCKSEL = RTCCLK/16 */
    RTC_WUTR = 0xFFFFu;
    RTC_WPR = 0xFF;
    RTC_ISR = ~((1u << 10) | (1u << 7)) | (RTC_ISR & (1u << 7)); /* clear WUTF */
}

/* Update mode only works reliably from a power-on-like state (proven: button held at power-up).
   So before handing over to the bootloader, undo everything v1 set up that survives a reset:
   the whole backup domain (RTC, its wakeup timer, backup registers, crystal) is reset, and our
   low-power and wake-line settings are cleared. The time is lost: the new firmware asks for it. */
static void ota_handback(void)
{
    REG(0x58000884) &= ~0x80013u;                                /* EXTI_EMR1: our event lines off */
    REG(0x58000800) &= ~0x80013u;                                /* EXTI_RTSR1 */
    REG(0x5800080C) = 0x80013u;                                  /* EXTI_PR1 */
    REG(0x40010008) &= ~0x77u;                                   /* SYSCFG_EXTICR1 */
    REG(0x4001000C) &= ~0x7u;                                    /* SYSCFG_EXTICR2 */
    REG(0xE000ED10) &= ~4u;                                      /* SCB_SCR: SLEEPDEEP off */
    PWR_CR1 = (PWR_CR1 & ~7u) | (1u << 8);                       /* LPMS = Stop0 (reset value), DBP on */
    REG(0x58000480) &= ~7u;                                      /* PWR_C2CR1 LPMS = reset value */
    for (volatile int i = 0; i < 100; i++) {}
    REG(0x58000090) |= 1u << 16;                                 /* RCC_BDCR: backup domain reset */
    for (volatile int i = 0; i < 100; i++) {}
    REG(0x58000090) &= ~(1u << 16);
}

__attribute__((noreturn)) void enter_ota(void)
{
    __asm volatile("cpsid i");
    ota_handback();
    RUN_MAGIC = 0;
    CRASHES = 0;
    OTA_REQ[0] = 1;
    OTA_REQ[1] = 7;
    OTA_REQ[2] = 0xB8;
    sys_reset();
    for (;;) {}
}

/* plain restart into this app: make sure the bootloader does not see an OTA request */
__attribute__((noreturn)) void app_restart(void)
{
    __asm volatile("cpsid i");
    rtc_handback();
    OTA_REQ[0] = 0;
    sys_reset();
    for (;;) {}
}

void crash_ok(void) { CRASHES = 0; }       /* main() calls this after 2 healthy minutes */

/* buttons: A = PE4, C = PD0, L = PD1, inputs with pull-down (pressed = high), as the official firmware sets them */
void buttons_init(void)
{
    RCC_AHB2ENR |= (1u << 3) | (1u << 4);                        /* GPIOD, GPIOE clocks */
    (void) RCC_AHB2ENR;
    GPIOD_MODER &= ~((3u << 0) | (3u << 2));                     /* PD0, PD1 input */
    GPIOD_PUPDR = (GPIOD_PUPDR & ~((3u << 0) | (3u << 2))) | (2u << 0) | (2u << 2);
    GPIOE_MODER &= ~(3u << 8);                                   /* PE4 input */
    GPIOE_PUPDR = (GPIOE_PUPDR & ~(3u << 8)) | (2u << 8);
}
int any_button(void)
{
    return (GPIOD_IDR & 3u) || (GPIOE_IDR & (1u << 4));
}
int button_bits(void)          /* bit0 MODE(PD0), bit1 LIGHT(PD1), bit2 ALARM(PE4) */
{
    return (int) (GPIOD_IDR & 3u) | (int) ((GPIOE_IDR >> 2) & 4u);
}

void Fault_Handler(void)
{
    __asm volatile("cpsid i");
    if (RUN_MAGIC != RUN_MAGIC_V || CRASHES > CRASH_LIMIT) CRASHES = 0;
    CRASHES = CRASHES + 1;
    if (CRASHES >= CRASH_LIMIT) enter_ota();
    app_restart();
}

void Reset_Handler(void);
#define F ((void (*)(void)) Fault_Handler)
__attribute__((section(".isr_vector"), used))
void (*const vectors[80])(void) = {
    (void (*)(void)) &_estack,
    Reset_Handler,
    [2 ... 79] = F               /* NMI, HardFault, any unexpected interrupt: counts as a crash */
};

extern const uint32_t _ota_magic;
__attribute__((section(".ota_tag_ptr"), used)) const uint32_t *const ota_tag_ptr = &_ota_magic;
__attribute__((section(".ota_tag"), used)) const uint32_t ota_magic = 0x94448A29;

void Reset_Handler(void)
{
    __asm volatile("cpsid i");

    /* 1) escape hatch: any button held at power-up -> bootloader */
    buttons_init();
    for (volatile int i = 0; i < 20000; i++) {}                  /* let the pull-downs settle */
    if (any_button()) enter_ota();

    /* 2) crash counter: a watchdog reset while this app was running counts as a crash */
    uint32_t csr = RCC_CSR;
    RCC_CSR = csr | (1u << 23);                                  /* RMVF: clear the reset flags */
    if (RUN_MAGIC != RUN_MAGIC_V || CRASHES > CRASH_LIMIT) CRASHES = 0;   /* fresh start */
    else if (csr & (1u << 29))
    {
        CRASHES = CRASHES + 1;
        if (CRASHES >= CRASH_LIMIT) enter_ota();
    }

    uint32_t *src = &_sidata, *dst = &_sdata;
    while (dst < &_edata) *dst++ = *src++;
    for (uint32_t *b = &__bss_start; b < &__bss_end; b++) *b = 0;
    boot_csr = csr;
    RUN_MAGIC = RUN_MAGIC_V;

    main();
    app_restart();
}
