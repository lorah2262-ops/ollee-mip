#!/bin/bash
# Ollee MIP firmware: our code + ST's transport layer for the wireless core (stm32-mw-wpan).
#   ./deps.sh                              once: fetches ST's code into .deps
#   ./build.sh                             -> ollee_v2.bin (flash it with Pulse MIP)
#   ./build.sh ollee_v2 -DFW_BUILD=123456  CI: the source's checksum, the revision in the watch's status
#   ./test.sh                              emulator tests (needs: pip install unicorn pillow)
set -e
cd "$(dirname "$0")"
OUT=${1:-ollee_v2}; shift || true
D=$(pwd)/.deps
W=${WPAN:-$D/wpan}; T=$W/interface/patterns/ble_thread
CM=${CMSIS_CORE:-$D/core/CMSIS/Core/Include}
DEV=${CMSIS_DEV:-$D/cmsis-device-wb/Include}
[ -d "$T" ] || { echo "ST's code is missing: run ./deps.sh first"; exit 1; }
INC="-I. -Iport -I$T -I$T/tl -I$T/shci -I$W -I$W/ble -I$W/ble/core -I$W/ble/core/auto -I$CM -I$DEV"
CF="-mcpu=cortex-m4 -mthumb -Os -ffreestanding -fno-builtin -nostdlib -ffunction-sections -fdata-sections -Wall -Wno-unused-function -Wno-address-of-packed-member -DSTM32WB55xx -DBLE_WB -DOLLEE_FW $INC $*"
O=build_$OUT; rm -rf $O; mkdir -p $O
SRC="startup.c main.c ble_app.c port/hw_ipcc.c port/stm_list.c port/osal.c
     $T/tl/tl_mbox.c $T/tl/shci_tl.c $T/tl/shci_tl_if.c $T/tl/hci_tl.c $T/tl/hci_tl_if.c $T/shci/shci.c
     $W/ble/core/auto/ble_gap_aci.c $W/ble/core/auto/ble_gatt_aci.c $W/ble/core/auto/ble_hal_aci.c $W/ble/core/auto/ble_hci_le.c $W/ble/core/auto/ble_l2cap_aci.c"
for f in $SRC; do arm-none-eabi-gcc $CF -c $f -o $O/$(basename $f .c).o; done
arm-none-eabi-gcc $CF -Wl,--gc-sections -Wl,--no-warn-rwx-segments -T link.ld -o $OUT.elf $O/*.o -lgcc
arm-none-eabi-objcopy -O binary -j .isr_vector -j .text -j .data -j .ota_tag $OUT.elf $OUT.bin
echo "built $OUT.bin ($(stat -c%s $OUT.bin) bytes)"
