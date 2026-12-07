/*
 * IPCC glue for the ST transport layer, cut down from ST's hw_ipcc.c (BLE + system + memory
 * manager + traces only) and written with plain register access. Interrupts stay masked in
 * this firmware: ble_app.c polls HW_IPCC_Rx_Handler / HW_IPCC_Tx_Handler instead.
 */
#include <stdint.h>
#define LL_IPCC_CHANNEL_1 0x01u
#define LL_IPCC_CHANNEL_2 0x02u
#define LL_IPCC_CHANNEL_3 0x04u
#define LL_IPCC_CHANNEL_4 0x08u
#define LL_IPCC_CHANNEL_5 0x10u
#define LL_IPCC_CHANNEL_6 0x20u
#include "stm32_wpan_common.h"
#include "mbox_def.h"
#include "hw.h"

#define R(a) (*(volatile uint32_t *) (a))
#define IPCC_C1CR      R(0x58000C00)
#define IPCC_C1MR      R(0x58000C04)
#define IPCC_C1SCR     R(0x58000C08)
#define IPCC_C1TOC2SR  R(0x58000C0C)
#define IPCC_C2TOC1SR  R(0x58000C1C)
#define RCC_AHB3ENR    R(0x58000050)
#define RCC_C2AHB3ENR  R(0x58000150)
#define EXTI_RTSR2     R(0x58000820)
#define EXTI_C2EMR2    R(0x580008D4)
#define PWR_CR4        R(0x5800040C)

#define TX_PENDING(ch) (!(IPCC_C1TOC2SR & (ch)) && (~IPCC_C1MR & ((ch) << 16)))
#define RX_PENDING(ch) ((IPCC_C2TOC1SR & (ch)) && (~IPCC_C1MR & (ch)))

static void (*FreeBufCb)(void);

void HW_IPCC_Rx_Handler(void)
{
    if (RX_PENDING(HW_IPCC_SYSTEM_EVENT_CHANNEL))
    {
        HW_IPCC_SYS_EvtNot();
        IPCC_C1SCR = HW_IPCC_SYSTEM_EVENT_CHANNEL;
    }
    else if (RX_PENDING(HW_IPCC_BLE_EVENT_CHANNEL))
    {
        HW_IPCC_BLE_RxEvtNot();
        IPCC_C1SCR = HW_IPCC_BLE_EVENT_CHANNEL;
    }
    else if (RX_PENDING(HW_IPCC_TRACES_CHANNEL))
    {
        HW_IPCC_TRACES_EvtNot();
        IPCC_C1SCR = HW_IPCC_TRACES_CHANNEL;
    }
}

void HW_IPCC_Tx_Handler(void)
{
    if (TX_PENDING(HW_IPCC_SYSTEM_CMD_RSP_CHANNEL))
    {
        IPCC_C1MR |= HW_IPCC_SYSTEM_CMD_RSP_CHANNEL << 16;
        HW_IPCC_SYS_CmdEvtNot();
    }
    else if (TX_PENDING(HW_IPCC_MM_RELEASE_BUFFER_CHANNEL))
    {
        IPCC_C1MR |= HW_IPCC_MM_RELEASE_BUFFER_CHANNEL << 16;
        FreeBufCb();
        IPCC_C1SCR = HW_IPCC_MM_RELEASE_BUFFER_CHANNEL << 16;
    }
    else if (TX_PENDING(HW_IPCC_HCI_ACL_DATA_CHANNEL))
    {
        IPCC_C1MR |= HW_IPCC_HCI_ACL_DATA_CHANNEL << 16;
        HW_IPCC_BLE_AclDataAckNot();
    }
}

void HW_IPCC_Enable(void)
{
    RCC_C2AHB3ENR |= 1u << 20;                 /* keep the IPCC clocked for CPU2 */
    EXTI_RTSR2 |= 1u << 9;                     /* line 41: CPU2 wake-up */
    EXTI_C2EMR2 |= 1u << 9;
    __asm volatile("sev\n wfe");               /* set, then clear our own event flag */
    PWR_CR4 |= 1u << 15;                       /* C2BOOT: start the wireless core */
}

void HW_IPCC_Init(void)
{
    RCC_AHB3ENR |= 1u << 20;                   /* IPCC clock */
    (void) RCC_AHB3ENR;
    IPCC_C1CR |= (1u << 0) | (1u << 16);       /* RXOIE, TXFIE (status only: NVIC stays off) */
}

void HW_IPCC_BLE_Init(void) { IPCC_C1MR &= ~HW_IPCC_BLE_EVENT_CHANNEL; }
void HW_IPCC_BLE_SendCmd(void) { IPCC_C1SCR = HW_IPCC_BLE_CMD_CHANNEL << 16; }
void HW_IPCC_BLE_SendAclData(void)
{
    IPCC_C1SCR = HW_IPCC_HCI_ACL_DATA_CHANNEL << 16;
    IPCC_C1MR &= ~(HW_IPCC_HCI_ACL_DATA_CHANNEL << 16);
}

void HW_IPCC_SYS_Init(void) { IPCC_C1MR &= ~HW_IPCC_SYSTEM_EVENT_CHANNEL; }
void HW_IPCC_SYS_SendCmd(void)
{
    IPCC_C1SCR = HW_IPCC_SYSTEM_CMD_RSP_CHANNEL << 16;
    IPCC_C1MR &= ~(HW_IPCC_SYSTEM_CMD_RSP_CHANNEL << 16);
}

void HW_IPCC_MM_SendFreeBuf(void (*cb)(void))
{
    if (IPCC_C1TOC2SR & HW_IPCC_MM_RELEASE_BUFFER_CHANNEL)
    {
        FreeBufCb = cb;                        /* CPU2 still busy: finish when the channel frees */
        IPCC_C1MR &= ~(HW_IPCC_MM_RELEASE_BUFFER_CHANNEL << 16);
    }
    else
    {
        cb();
        IPCC_C1SCR = HW_IPCC_MM_RELEASE_BUFFER_CHANNEL << 16;
    }
}

void HW_IPCC_TRACES_Init(void) { IPCC_C1MR &= ~HW_IPCC_TRACES_CHANNEL; }

/* channels we never use */
void HW_IPCC_THREAD_Init(void) {}
void HW_IPCC_MAC_802_15_4_Init(void) {}
void HW_IPCC_ZIGBEE_Init(void) {}
void HW_IPCC_LLDTESTS_Init(void) {}
void HW_IPCC_BLE_LLD_Init(void) {}
