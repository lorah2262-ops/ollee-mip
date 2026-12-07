/*
 * Ollee v2 Bluetooth: talks to the wireless core (CPU2) through ST's transport layer.
 * Only started on request; turning Bluetooth off restarts CPU1 so CPU2 never runs again.
 *
 * Exposes the Nordic UART service (like the official firmware) as "Ollee MIP" on the same
 * address the official firmware uses (00:80:E1:..., from the chip's unique ID), so the
 * Ollee OTA app finds it the same way. Commands written to NUS RX:
 *   00 06 aa 55 4f 2e 02 21    reboot to update mode (the official app's command)
 *   'T' yy mo dd hh mm ss      set the clock (yy = year - 2000)
 *   'B'                        Bluetooth off
 * The watch answers on NUS TX (notify) with short text: "OK T", "OK B", "OK U".
 * v2.3: everything else goes to main.c (ble_on_cmd: notifications, status, faces...), and a
 * message too long for one write is sent in pieces: '+' piece ... (answer "OK +" each), then
 * '=' last piece; the joined message is handled like a single write.
 * v3.0: Bluetooth stays on (Pulse): the watch sends its own events on TX too (ble_send, lines
 * starting with '!'), asks the phone for a relaxed connection (50-100 ms, latency 9) once linked,
 * and advertises fast for a minute after starting or losing the phone, then once a second.
 *
 * Nothing here may hang: every wait has a time limit, and a time-out jumps back out of
 * the ST code (ble_fail) so the watch carries on without Bluetooth.
 */
#include <stdint.h>
#include "stm32_wpan_common.h"
#include "tl.h"
#include "shci_tl.h"
#include "shci.h"
#include "hci_tl.h"
#include "ble_core.h"
#include "ble_l2cap_aci.h"
#include "hw.h"

#define R(a) (*(volatile uint32_t *) (a))

/* provided by main.c */
uint32_t ble_now_ms(void);
void ble_feed(void);
void ble_clock_changed(uint32_t hz);
void ble_on_time(int y, int mo, int d, int h, int m, int s);
void ble_on_ota(void);
void ble_on_off(void);
int ble_on_cmd(const uint8_t *b, int n, char *reply);
extern const char *clockSrc;

/* ------------------------------------------------------------------ escape from stuck waits */
static uint32_t jb[10];
static int jbArmed;
__attribute__((naked, returns_twice)) static int bsetjmp(uint32_t *b)
{
    __asm volatile("mov r2, sp\n stmia r0!, {r2, r4-r11, lr}\n movs r0, #0\n bx lr");
}
__attribute__((naked, noreturn)) static void blongjmp(uint32_t *b, int v)
{
    __asm volatile("ldmia r0!, {r2, r4-r11, lr}\n mov sp, r2\n movs r0, r1\n bx lr");
}
int ble_failed;
static void ble_fail(void)
{
    ble_failed = 1;
    if (jbArmed) { jbArmed = 0; blongjmp(jb, 1); }
}

/* ------------------------------------------------------------------ shared buffers (SRAM2a) */
#define POOL_SIZE (4u * 4u * DIVC((sizeof(TL_PacketHeader_t) + TL_EVT_HDR_SIZE + 255u), 4u))
PLACE_IN_SECTION("MB_MEM2") ALIGN(4) static uint8_t EvtPool[POOL_SIZE];
PLACE_IN_SECTION("MB_MEM2") ALIGN(4) static TL_CmdPacket_t SystemCmdBuffer;
PLACE_IN_SECTION("MB_MEM2") ALIGN(4) static uint8_t SystemSpareEvtBuffer[sizeof(TL_PacketHeader_t) + TL_EVT_HDR_SIZE + 255U];
PLACE_IN_SECTION("MB_MEM2") ALIGN(4) static uint8_t BleSpareEvtBuffer[sizeof(TL_PacketHeader_t) + TL_EVT_HDR_SIZE + 255U];
PLACE_IN_SECTION("MB_MEM1") ALIGN(4) static TL_CmdPacket_t BleCmdBuffer;

/* ------------------------------------------------------------------ polling glue for ST's layer */
static volatile int sysEvtPending, hciEvtPending, sysRespDone, hciRespDone;
void shci_notify_asynch_evt(void *p) { (void) p; sysEvtPending = 1; }
void shci_cmd_resp_release(uint32_t f) { (void) f; sysRespDone = 1; }
void hci_notify_asynch_evt(void *p) { (void) p; hciEvtPending = 1; }
void hci_cmd_resp_release(uint32_t f) { (void) f; hciRespDone = 1; }

static void pump(void)
{
    HW_IPCC_Rx_Handler();
    HW_IPCC_Tx_Handler();
}
static void waitFlag(volatile int *flag, uint32_t ms)
{
    uint32_t t0 = ble_now_ms();
    while (!*flag)
    {
        pump();
        ble_feed();
        if (ble_now_ms() - t0 > ms) ble_fail();
    }
    *flag = 0;
}
void shci_cmd_resp_wait(uint32_t timeout) { (void) timeout; waitFlag(&sysRespDone, 3000); }
void hci_cmd_resp_wait(uint32_t timeout) { (void) timeout; waitFlag(&hciRespDone, 3000); }

/* ------------------------------------------------------------------ state */
static volatile int c2Ready, c2Fus;
int ble_connected, ble_advertising;
static uint16_t connHandle, nusSvc, nusRx, nusTx;
static uint8_t rxBuf[200];
static uint8_t msg[1600];                                /* a message sent in pieces (3.4: a face with a drawing) */
static int msgLen;
static volatile int rxLen = -1;
static int wantAdv, advSlow, advSecs, connSecs, connAsked;

static void sysEvt(void *p)
{
    tSHCI_UserEvtRxParam *prm = (tSHCI_UserEvtRxParam *) p;
    TL_AsynchEvt_t *e = (TL_AsynchEvt_t *) prm->pckt->evtserial.evt.payload;
    if (e->subevtcode == SHCI_SUB_EVT_CODE_READY)
    {
        SHCI_C2_Ready_Evt_t *r = (SHCI_C2_Ready_Evt_t *) e->payload;
        if (r->sysevt_ready_rsp == WIRELESS_FW_RUNNING) c2Ready = 1;
        else c2Fus = 1;                    /* only the update service is running: no Bluetooth stack */
    }
}

static void hciEvt(void *p)
{
    tHCI_UserEvtRxParam *prm = (tHCI_UserEvtRxParam *) p;
    uint8_t code = prm->pckt->evtserial.evt.evtcode;
    uint8_t *pl = prm->pckt->evtserial.evt.payload;
    if (code == 0x05)                                  /* disconnection complete */
    {
        ble_connected = 0;
        ble_advertising = 0;
        advSecs = 0; advSlow = 0;                    /* the phone left: advertise fast again for a while */
    }
    else if (code == 0x3E && (pl[0] == 0x01 || pl[0] == 0x0A) && pl[1] == 0)   /* connected */
    {
        ble_connected = 1;
        ble_advertising = 0;
        connHandle = (uint16_t) (pl[2] | pl[3] << 8);
        connSecs = 0; connAsked = 0;
    }
    else if (code == 0xFF && (pl[0] | pl[1] << 8) == ACI_GATT_ATTRIBUTE_MODIFIED_VSEVT_CODE)
    {
        aci_gatt_attribute_modified_event_rp0 *m = (aci_gatt_attribute_modified_event_rp0 *) (pl + 2);
        if (m->Attr_Handle == nusRx + 1 && rxLen < 0)
        {
            int n = m->Attr_Data_Length > sizeof rxBuf ? (int) sizeof rxBuf : m->Attr_Data_Length;
            for (int i = 0; i < n; i++) rxBuf[i] = m->Attr_Data[i];
            rxLen = n;
        }
    }
}

static void processEvents(void)
{
    pump();
    if (sysEvtPending) { sysEvtPending = 0; shci_user_evt_proc(); }
    if (hciEvtPending) { hciEvtPending = 0; hci_user_evt_proc(); }
}

/* ------------------------------------------------------------------ clocks for the radio */
static int clocks_for_radio(void)
{
    /* HSE load-capacitor trimming from OTP (id 0), as ST and the bootloader do */
    volatile uint8_t *p = (volatile uint8_t *) (0x1FFF73FFu - 7u);
    while (p[7] != 0 && p != (volatile uint8_t *) 0x1FFF7000u) p -= 8;
    if (p[7] == 0)
    {
        R(0x5800009C) = 0xCAFECAFEu;                   /* RCC_HSECR unlock */
        R(0x5800009C) = (R(0x5800009C) & ~(0x3Fu << 8)) | ((uint32_t) (p[6] & 0x3F) << 8);
    }
    R(0x58000000) |= 1u << 16;                         /* HSEON */
    uint32_t t0 = ble_now_ms();
    while (!(R(0x58000000) & (1u << 17))) { ble_feed(); if (ble_now_ms() - t0 > 1000) return 0; }
    R(0x58004000) = (R(0x58004000) & ~7u) | 1u;        /* flash: 1 wait state for 32 MHz */
    while ((R(0x58004000) & 7u) != 1u) {}
    R(0x58000008) = (R(0x58000008) & ~3u) | 2u;        /* SYSCLK = HSE 32 MHz */
    t0 = 0;
    while ((R(0x58000008) & 0xCu) != 0x8u) { if (++t0 > 1000000u) return 0; }
    ble_clock_changed(32000000u);
    R(0x58000094) = (R(0x58000094) & ~(3u << 14)) | (1u << 14);   /* radio wake-up clock = LSE */
    R(0x58000050) |= (1u << 19) | (1u << 20);          /* HSEM, IPCC clocks */
    (void) R(0x58000050);
    return 1;
}

/* ------------------------------------------------------------------ GATT */
static const uint8_t NUS_SVC[16] = { 0x9e,0xca,0xdc,0x24,0x0e,0xe5,0xa9,0xe0,0x93,0xf3,0xa3,0xb5,0x01,0x00,0x40,0x6e };
static const uint8_t NUS_RX[16]  = { 0x9e,0xca,0xdc,0x24,0x0e,0xe5,0xa9,0xe0,0x93,0xf3,0xa3,0xb5,0x02,0x00,0x40,0x6e };
static const uint8_t NUS_TX[16]  = { 0x9e,0xca,0xdc,0x24,0x0e,0xe5,0xa9,0xe0,0x93,0xf3,0xa3,0xb5,0x03,0x00,0x40,0x6e };
static const char NAME[] = "Ollee MIP";
static const uint8_t ADV_NAME[] = { 0x09, 'O', 'l', 'l', 'e', 'e', ' ', 'M', 'I', 'P' };

static void advertise(void)            /* 80-100 ms at first, then 1 s (saves the coin cell while the phone is away) */
{
    uint16_t lo = advSlow ? 0x0640 : 0x80, hi = advSlow ? 0x0680 : 0xA0;
    if (aci_gap_set_discoverable(0x00, lo, hi, 0x00, 0x00, sizeof ADV_NAME, ADV_NAME, 0, 0, 0, 0) == 0)
        ble_advertising = 1;
}

static void reply(const char *s)
{
    if (!ble_connected) return;
    uint8_t n = 0;
    while (s[n]) n++;
    aci_gatt_update_char_value(nusSvc, nusTx, 0, n, (const uint8_t *) s);
}

/* ------------------------------------------------------------------ public */
int ble_send(const char *s) { if (!ble_connected) return 0; reply(s); return 1; }   /* an event for the phone */
/* once a second while Bluetooth is on: slow advertising after a minute, relaxed connection once linked */
void ble_second(void)
{
    if (bsetjmp(jb)) return;
    jbArmed = 1;
    if (!ble_connected && ble_advertising && !advSlow && ++advSecs >= 60)
    {
        advSlow = 1;
        if (aci_gap_set_non_discoverable() == 0) { ble_advertising = 0; advertise(); }
    }
    if (ble_connected && !connAsked && ++connSecs >= 4)
    {
        connAsked = 1;                                 /* 50-100 ms, may skip 9 events, 6 s timeout */
        aci_l2cap_connection_parameter_update_req(connHandle, 40, 80, 9, 600);
    }
    jbArmed = 0;
}
/* no news waiting from the wireless core (so CPU1 may sleep) */
int ble_idle(void) { return !sysEvtPending && !hciEvtPending && rxLen < 0 && !(R(0x58000C1C) & ~R(0x58000C04) & 0x3Fu); }
int ble_start(void)
{
    ble_failed = 0;
    if (bsetjmp(jb)) return 0;                         /* a wait timed out somewhere below */
    jbArmed = 1;

    if (!clocks_for_radio()) { jbArmed = 0; ble_failed = 1; return 0; }

    /* clear any old mailbox state */
    R(0x58000C08) = 0x3Fu;                             /* IPCC C1SCR: clear CPU1 receive flags */
    R(0x58000C04) = 0x003F003Fu;                       /* C1MR: everything masked */

    TL_Init();
    SHCI_TL_HciInitConf_t sconf = { .p_cmdbuffer = (uint8_t *) &SystemCmdBuffer, .StatusNotCallBack = 0 };
    shci_init(sysEvt, &sconf);
    TL_MM_Config_t mm = { .p_BleSpareEvtBuffer = BleSpareEvtBuffer, .p_SystemSpareEvtBuffer = SystemSpareEvtBuffer,
                          .p_AsynchEvtPool = EvtPool, .AsynchEvtPoolSize = POOL_SIZE };
    TL_MM_Init(&mm);
    R(0x58000480) = (R(0x58000480) & ~7u) | 4u;        /* PWR_C2CR1: CPU2 deep sleep = shutdown, as ST sets it */
    TL_Enable();                                       /* boots the wireless core */

    uint32_t t0 = ble_now_ms();
    while (!c2Ready)
    {
        processEvents();
        ble_feed();
        if (c2Fus || ble_now_ms() - t0 > 3000) ble_fail();
    }

    HCI_TL_HciInitConf_t hconf = { .p_cmdbuffer = (uint8_t *) &BleCmdBuffer, .StatusNotCallBack = 0 };
    hci_init(hciEvt, &hconf);

    /* the exact BLE init parameters the official firmware sends (46 bytes) */
    static uint8_t params[46] = {
        0,0,0,0, 0,0,0,0, 0x44,0x00, 0x08,0x00, 0x40,0x05, 0x02, 0x01, 0x12, 0x29, 0x9c,0x00,
        0xf4,0x01, 0x00, 0x00, 0xff,0xff,0xff,0xff, 0x48,0x01, 0x01, 0x00, 0x00, 0x20, 0xd8, 0x06,
        0x00, 0x03, 0x72,0x06, 0x00,0x00, 0x00,0x00, 0x0d, 0x00 };
    if (clockSrc[2] != 'E') params[23] = 1;            /* no crystal: tell the stack */
    uint32_t rsp[24];
    shci_send(0xFC66, sizeof params, params, (TL_EvtPacket_t *) rsp);
    TL_EvtPacket_t *rp = (TL_EvtPacket_t *) (void *) rsp;
    if (((TL_CcEvt_t *) (void *) rp->evtserial.evt.payload)->payload[0] != 0) ble_fail();

    if (hci_reset()) ble_fail();
    uint32_t udn = R(0x1FFF7580), w1 = R(0x1FFF7584);
    uint8_t addr[6] = { (uint8_t) udn, (uint8_t) (udn >> 8), (uint8_t) w1,
                        (uint8_t) (w1 >> 8), (uint8_t) (w1 >> 16), (uint8_t) (w1 >> 24) };
    if (udn != 0xFFFFFFFFu) aci_hal_write_config_data(0x00, 6, addr);   /* same address as the official firmware */
    aci_hal_set_tx_power_level(1, 0x18);
    if (aci_gatt_init()) ble_fail();
    uint16_t gapSvc, gapName, gapApp;
    if (aci_gap_init(0x01, 0, sizeof NAME - 1, &gapSvc, &gapName, &gapApp)) ble_fail();
    aci_gatt_update_char_value(gapSvc, gapName, 0, sizeof NAME - 1, (const uint8_t *) NAME);
    aci_gap_set_io_capability(0x03);                   /* no input, no output: no pairing prompts */

    if (aci_gatt_add_service(0x02, (const Service_UUID_t *) NUS_SVC, 0x01, 8, &nusSvc)) ble_fail();
    if (aci_gatt_add_char(nusSvc, 0x02, (const Char_UUID_t *) NUS_RX, sizeof rxBuf, 0x08 | 0x04, 0x00, 0x01, 0x10, 1, &nusRx)) ble_fail();
    if (aci_gatt_add_char(nusSvc, 0x02, (const Char_UUID_t *) NUS_TX, 150, 0x10, 0x00, 0x00, 0x10, 1, &nusTx)) ble_fail();

    wantAdv = 1;
    advertise();
    jbArmed = 0;
    return !ble_failed;
}

/* call often while Bluetooth is on */
void ble_poll(void)
{
    if (bsetjmp(jb)) return;
    jbArmed = 1;
    for (int i = 0; i < 8; i++) { processEvents(); if (!sysEvtPending && !hciEvtPending) break; }
    if (rxLen >= 0)
    {
        int n = rxLen;
        const uint8_t *b = rxBuf;
        if (n >= 1 && (rxBuf[0] == '+' || rxBuf[0] == '='))             /* a piece of a long message */
        {
            if (msgLen + n - 1 > (int) sizeof msg) { msgLen = 0; reply("ERR LONG"); rxLen = -1; jbArmed = 0; return; }
            for (int i = 1; i < n; i++) msg[msgLen++] = rxBuf[i];
            if (rxBuf[0] == '+') { reply("OK +"); rxLen = -1; jbArmed = 0; return; }
            b = msg; n = msgLen; msgLen = 0;
        }
        else msgLen = 0;
        if (n == 0) { reply("ERR ?"); }
        else if (n == 8 && b[0] == 0x00 && b[1] == 0x06 && b[2] == 0xaa && b[3] == 0x55 && b[7] == 0x21)
        {
            reply("OK U");
            uint32_t t0 = ble_now_ms();                /* let the write response go out first */
            while (ble_now_ms() - t0 < 300) { processEvents(); ble_feed(); }
            jbArmed = 0;
            ble_on_ota();
        }
        else if (n >= 7 && b[0] == 'T')
        {
            ble_on_time(b[1], b[2], b[3], b[4], b[5], b[6]);
            reply("OK T");
        }
        else if (b[0] == 'B')
        {
            reply("OK B");
            uint32_t t0 = ble_now_ms();
            while (ble_now_ms() - t0 < 300) { processEvents(); ble_feed(); }
            jbArmed = 0;
            ble_on_off();
        }
        else
        {
            char r[160];                                   /* 3.7: 'S' grew past 64 (awake meter, QR checksum) */
            r[0] = 0;
            ble_on_cmd(b, n, r);
            reply(r);
        }
        rxLen = -1;
    }
    if (wantAdv && !ble_connected && !ble_advertising) advertise();
    jbArmed = 0;
}
