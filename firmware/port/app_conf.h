/* minimal configuration for the ST WPAN transport layer as used by Ollee v2 */
#ifndef APP_CONF_H
#define APP_CONF_H
#include "stm32wbxx.h"
#define CFG_TLBLE_EVT_QUEUE_LENGTH  5
#define CFG_TLBLE_MOST_EVENT_PAYLOAD_SIZE 255
#define TL_BLE_EVENT_FRAME_SIZE (TL_EVT_HDR_SIZE + CFG_TLBLE_MOST_EVENT_PAYLOAD_SIZE)
#define CFG_BLE_NUM_GATT_ATTRIBUTES 68
#define CFG_BLE_NUM_GATT_SERVICES 8
#endif
