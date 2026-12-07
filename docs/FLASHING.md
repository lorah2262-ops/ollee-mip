# Flashing the firmware (over Bluetooth)

The Ollee already has ST's **STM32WB BLE OTA bootloader**. It stays on the chip; updates only
replace the app above it (at `0x08007000`). The bootloader checks the image's magic word before
starting it, so an interrupted upload just leaves the watch in update mode: send it again.

**Before anything:** ask Ollee for the official firmware `.bin`, so you can go back the same way.

## 1. Get the firmware

Download `OlleeMIP-<version>.bin` from [Releases](https://github.com/lorah2262-ops/ollee-mip/releases), or build it
(`firmware/deps.sh`, then `firmware/build.sh` → `firmware/ollee_v2.bin`).

## 2. Put the watch in update mode

- **From this firmware:** hold **LIGHT + 24HR for 3 s**. (Or, with Bluetooth on, write
  `00 06 aa 55 4f 2e 02 21` to its Nordic UART RX.)
- **From the official firmware:** use Ollee's own update flow to get it into update mode, or
  send the same bytes above to its Nordic UART RX (the official app does it that way).

The watch restarts into the bootloader, which advertises as **`STM_OTA`** at the watch's
Bluetooth address **+ 1**.

## 3. Send the .bin

Any STM32WB OTA client works. The protocol, if you write your own (that's what I did, in a small
Android app):

| Step | What |
|---|---|
| connect | to `STM_OTA` (address + 1) |
| service | `0000fe20-cc7a-482a-984a-7f2ed5b3e58f` |
| 1 | enable indications on **FE23** `0000fe23-8e22-4541-9d4c-21edae82ed19` (the "upload finished" answer) |
| 2 | write **FE22** `0000fe22-8e22-4541-9d4c-21edae82ed19` = `02 00 70 00` (start, app at 0x7000) |
| 3 | stream the file to **FE24** `0000fe24-8e22-4541-9d4c-21edae82ed19` (write without response, chunks up to MTU − 3, in order) |
| 4 | write **FE22** = `07 00 70 00` (finish); FE23 indicates, the watch restarts into the new firmware |

ST's own phone apps (ST BLE Sensor / ST BLE Toolbox) have an STM32WB firmware-update screen that
speaks this protocol; I haven't tested them with this watch, so set the address to `0x7000` and
use them at your own risk.

## 4. After the update

The screen shows CASIO. Bluetooth comes back on by itself after an update if it was on before.
Set the time: hold MODE 3 s (see [USING.md](USING.md)), or let a phone app send `T`.

## Going back to the official firmware

Same steps, with Ollee's `.bin`: LIGHT + 24HR 3 s, then send it.
