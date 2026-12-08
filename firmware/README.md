# Firmware

Plain C on the STM32WB55 (Cortex-M4 + the Bluetooth core), no RTOS, no HAL: registers,
ST's transport layer for the radio core, and a framebuffer the faces draw into.

| File | What |
|---|---|
| `main.c` | clocks, RTC, sleep (Stop 2), buttons, the screen driver, battery, the main loop |
| `ble_app.c` | Bluetooth: advertising as `Ollee MIP`, Nordic UART service, connection parameters |
| `faces.c` | the faces and the drawing helpers (shared with the browser emulator) |
| `faces39.c`, `art39_data.h`, `art39/` | the art faces; their pictures are painted on the PC by `art39/` and LZ77-packed |
| `chess39.c` | the 3D chess game (rules, the watch's player, the 2.5D renderer) |
| `pulse_ui.c` | the PULSE face's screens: menu, notifications, music, macros, Ask AI, camera, maps, QR wallet |
| `tools38.c` | stopwatch, timers, alarms, games, data bank |
| `gamecards_data.h`, `cardtime/export_games.py` | the games' cards: Card Time's public-domain deck (Vector Playing Cards) at Card Time's size |
| `custom.c` | your own faces (a small block format, see the top of the file) and the MODE order |
| `cardtime/`, `cardtime_data.h` | Card Time's card art and its generators |
| `port/` | glue for ST's transport layer (adapted from ST's files) |
| `link.ld`, `startup.c` | memory map: the app at `0x08007000` above the OTA bootloader |
| `emu_v2.py`, `test_*.py` | an emulator (Unicorn) with a mock radio core, and the tests |

## Build

```
cd firmware
./deps.sh          # once: ST's stm32-mw-wpan and CMSIS at pinned versions, into .deps
./build.sh         # -> ollee_v2.bin (copy it to docs/OlleeMIP.bin for the flash page)
./build-wasm.sh    # optional: the faces as WebAssembly for docs/ (needs clang + wasm-ld)
```

Needs `gcc-arm-none-eabi` (and `git` for `deps.sh`).

## Test

```
pip install unicorn pillow
./test.sh          # everything (~25 min)
./test.sh quick    # the 3.0, 3.8 and 3.9 suites
```

The emulator runs the real firmware image with a mock wireless core, buttons, an RTC and a phone,
counts instructions and sleep, and saves the screens as PNGs. The tests check the faces, the
protocol, timers and alarms, the games, Bluetooth staying alive through busy work, and the battery
budgets (e.g. every art face costs less at rest than CASIO).

## Power, in short

- Stop 2 between seconds, woken by the RTC's 1 Hz tick (the screen's COM inversion needs it) or a
  button; with Bluetooth on it also sleeps between radio events (ST's semaphore handshake).
- A face is redrawn once a minute; seconds only for a minute after a press; only the screen lines
  that changed are sent; still screens (menus, notifications, the QR wallet, games) only on a press.
- While something moves, short sleeps between frames instead of spinning.
- Bluetooth: slow advertising after a minute alone, a relaxed connection (50-100 ms, latency 9).
- The LED is never lit (it can't shine through the MIP).

## The protocol (Nordic UART: write to RX, the watch answers on TX)

The watch handles one write at a time and answers each, so the phone sends the next only after
the answer. Long writes go in pieces: `+`piece (answer `OK +`) ... then `=`last piece (640 bytes
at most; 1600 since 3.4). Text is ASCII; the watch shows it in capitals.

| Phone writes | Watch does | Answer |
|---|---|---|
| `T` yy mo dd hh mm ss | sets the clock (yy = year - 2000) | `OK T` |
| `B` | Bluetooth off (and stays off) | `OK B` |
| `00 06 aa 55 4f 2e 02 21` | update mode (ST's BLE_Ota bootloader) | `OK U` |
| `S` | status | `S\|ver\|rev\|mV\|pct\|face\|24h\|clock\|unread\|faces\|ownSum\|awakeLast\|awakeNow\|hourSecs\|secAlways\|qrSum\|own0\|timeSum\|dataSum` (3.3: ownSum = checksum of your own faces + the MODE order; 3.6: ms awake in the last whole hour (-1 none yet), ms awake this hour, seconds into this hour, seconds mode; 3.7: the QR wallet's checksum; 3.8: your own faces' first id (32), the timers' + alarms' settings checksum (0 = never set: the app sends its own), the data bank's checksum) |
| `L` n / `F` n / `H` 0-1 / `Z` / `X` | face name / show face / 12-24 h / find me / forget messages | `L\|n\|NAME` / `OK F` ... |
| `N` h m flags app `1F` title `1F` body [`1F` group] | notification (h > 23: now). flags bit 0 silent, bits 4-6 colour (0 = by app) | `OK N` unread |
| `M` state pos16 dur16 app `1F` title `1F` artist | now playing (state 0 none, 1 paused, 2 playing; seconds) | `OK M` |
| `G` kind dist24 next etaH etaM rem16 street | navigation step (kind: 0 straight, 1 right, 2 left, 3/4 slight R/L, 5/6 sharp R/L, 7 U-turn, 8 roundabout, 9 arrive; next 255 = none; rem in 100 m) | `OK G` |
| `g` | navigation over | `OK g` |
| `K` names (`1F` between) / `C` names | macros / camera presets (12 at most) | `OK K n` |
| `Q` text / `A` text | Ask AI: the question heard / the answer (480 chars) | `OK Q` / `OK A` |
| `W` text | a short message on the watch | `OK W` |
| `P` slot face-file | 3.3: your own face 0-7 (face id 32 + slot since 3.8, 16 + slot before; see `custom.c` for the file; 232 bytes, 1500 since 3.4); `F`/`L` take 32-39 (16-23 before) | `OK P` slot / `ERR P` |
| `p` slot | 3.3: delete your own face (the watch leaves it for Casio if it was showing) | `OK p` |
| `R` ids... | 3.3: the faces MODE goes through, in order (56 at most since 3.9, 32 before; the others are left out; empty = all) | `OK R` n |
| `U` slot n col nameLen name labelLen label bits | 3.7: a QR code in a wallet slot (0-3): n squares a side (21-69), bits row by row, first square in the top bit; `U` slot 0 deletes | `OK U` / `ERR U` |
| `J` `t` n hh mm ss name | 3.8: timer n (0-2): its length and name (7 characters) | `OK J` timeSum |
| `J` `a` n h m days on label | 3.8: alarm n (0-3): days bit 0 = Monday .. bit 6 = Sunday, 0 = once; label 7 characters | `OK J` timeSum |
| `j` `t` n / `j` `a` n | 3.8: read a timer / an alarm as the watch has it (set on the watch) | `j\|t\|n\|len\|name` / `j\|a\|n\|h\|m\|days\|on\|label` |
| `Y` total n title `1F` value `1F` line `1F` line `1F` tag | 3.8: data bank entry n of total (40 at most); `Y` 0 empties it | `OK Y` n / `ERR Y` |
| `D` 0/1 | 3.6: seconds on demand (0, the default) or always (1); kept over a restart | `OK D` |
| `V` key text | 3.5: a line from the phone for DATA pieces: 0 weather (first character the icon: 1 sun, 2 cloud, 3 rain, 4 storm), 1 next event, 3 phone battery, 4 a second battery (any device) (2, now playing, is the music's title); 23 characters | `OK V` / `ERR V` |

The watch also sends its own lines on TX, starting with `!`:

| Watch sends | Meaning |
|---|---|
| `!M\|p` `!M\|n` `!M\|b` `!M\|?` | play/pause, next, previous, send now playing |
| `!K\|n` `!K\|?` | run macro n, send the macro list |
| `!C\|n` `!C\|?` | snap with camera preset n (then send `Q`/`A`), send the presets |
| `!A\|v` | ask by voice: listen on the phone, then send `Q` and `A` |
| `!G\|?` | send the navigation state (`G` or `g`) |
| `!T\|t\|n` `!T\|a\|n` | 3.8: timer n / alarm n went off (only sent while linked) |

