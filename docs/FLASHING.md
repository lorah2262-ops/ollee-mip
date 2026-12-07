# Flashing the firmware (over Bluetooth)

The Ollee already has ST's **STM32WB BLE OTA bootloader**. It stays on the chip; updates only
replace the app above it (at `0x08007000`). The bootloader checks the image's magic word before
starting it, so an interrupted upload just leaves the watch in update mode: send it again.

**Before anything:** ask Ollee for the official firmware `.bin`, so you can go back the same way.

## The easy way: the flash page

Open **[lorah2262-ops.github.io/ollee-mip/flash.html](https://lorah2262-ops.github.io/ollee-mip/flash.html)**
in **Chrome on Android** (or Chrome / Edge on a computer with Bluetooth; on iPhone use the Bluefy
browser). The latest firmware is already on the page.

1. On the watch, switch Bluetooth on (on the official firmware: the way you'd pair it; on this
   firmware: hold 24HR 3 s), or put it in update mode (this firmware: hold LIGHT + 24HR 3 s).
2. Tap **Connect and flash**, pick the watch. The page asks it for update mode and the watch
   restarts into its bootloader.
3. Tap **Connect to STM_OTA**, pick `STM_OTA`. The upload takes a few minutes; keep the phone
   close and the screen on.
4. The watch restarts into the new firmware. Tap **Send this phone's time**.

To go back to the official firmware, choose Ollee's `.bin` with **Use another .bin**.

## By hand: put the watch in update mode

- **From this firmware:** hold **LIGHT + 24HR for 3 s**. (Or, with Bluetooth on, write
  `00 06 aa 55 4f 2e 02 21` to its Nordic UART RX.)
- **From the official firmware:** send the same bytes to its Nordic UART RX (that's how the
  official app starts an update).

The watch restarts into the bootloader, which advertises as **`STM_OTA`** at the watch's
Bluetooth address **+ 1**.

## By hand: send the .bin

Any STM32WB OTA client works. The protocol (what the flash page does):

| Step | What |
|---|---|
| connect | to `STM_OTA` (address + 1) |
| service | `0000fe20-cc7a-482a-984a-7f2ed5b3e58f` |
| 1 | enable indications on **FE23** `0000fe23-8e22-4541-9d4c-21edae82ed19` (the "upload finished" answer) |
| 2 | write **FE22** `0000fe22-8e22-4541-9d4c-21edae82ed19` = `02 00 70 00` (start, app at 0x7000) |
| 3 | stream the file to **FE24** `0000fe24-8e22-4541-9d4c-21edae82ed19` (write without response, 20-byte chunks, in order) |
| 4 | write **FE22** = `07 00 70 00` (finish); FE23 indicates, the watch restarts into the new firmware |

ST's own phone apps (ST BLE Sensor / ST BLE Toolbox) have an STM32WB firmware-update screen that
speaks this protocol; I haven't tested them with this watch, so set the address to `0x7000` and
use them at your own risk.

## After the update

The screen shows CASIO. Bluetooth comes back on by itself after an update if it was on before.
Set the time: hold MODE 3 s (see [USING.md](USING.md)), or let a phone app send `T`.

## Going back to the official firmware

Same steps, with Ollee's `.bin`: LIGHT + 24HR 3 s, then send it.
