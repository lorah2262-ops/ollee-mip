# Ollee MIP: a colour memory-in-pixel screen in the Ollee Watch

| | | |
|---|---|---|
| ![In a Casio F-84W case](docs/img/watch-f84w.jpg) | ![In a Casio F-91W case](docs/img/watch-f91w.jpg) | ![The board with the screen wired on](docs/img/wiring-4.jpg) |

![The 31 built-in faces](docs/faces.png)

**[Try the faces in your browser →](https://lorah2262-ops.github.io/ollee-mip/)** (the watch's own drawing code, built for the web)

This is my mod of the [Ollee Watch](https://www.olleewatch.com/): I took its board out of the stock
segment LCD setup, soldered on a **JDI LPM009M360A** colour MIP screen (72 × 144, 8 colours, no
backlight, readable in sunlight), put it in a Casio F-91W (or F-84W) case and wrote new firmware for it
from scratch.

People keep asking how, so here's everything: what to solder, how to flash it, and the source.

> ⚠️ **This is a hardware mod at your own risk.** You will open your watch, desolder/solder on a
> small board and replace the official firmware. It can void your warranty and you can break the
> watch or the screen (I cracked the glass of my first screen). Nothing here is made or supported by
> Ollee. Ask Ollee for a copy of the **official firmware** before you start, so you can go back.

## What you get

- **31 faces** in 8 colours: Casio, Bold, Timeline, Analog, Info, Card Time, Tic Mint / Red /
  Globe, Glyphs, F-91W, Pulse, Stopwatch, Timer, Alarm, Games (video poker, blackjack, hi-lo, golf,
  and a 3D chess game), Data Bank, and 14 art faces (Vector, Camcorder, Night Drive, Disc, Desktop,
  Offline, CRT, Atelier, Lucky, Moon, Night Sky, Bloom, Stamp, Chess) + up to 8 faces of your own.
- **Months on a coin cell**: the watch sleeps (Stop 2) between seconds; most faces redraw once a
  minute; seconds only show for a minute after a press. At rest a face costs a few thousand CPU
  instructions a second.
- **Bluetooth** like the Ollee firmware: hold 24HR 3 s to switch it on, again to switch it off.
  A phone app can set the time and send notifications, music, maps turns, weather, timers, QR
  codes, faces… over a documented protocol ([firmware/README.md](firmware/README.md#the-protocol)).
- **Updates over Bluetooth** (ST's STM32WB OTA bootloader, which the Ollee already has). No cable.

My phone app for it (Pulse) is personal and not public yet, so **without an app the watch works
standalone**: set the time with the buttons, use the faces, stopwatch, timers, alarms and games.
The protocol is open, so you can write your own app.

## Guides

| | |
|---|---|
| 🔧 [**Hardware: what to solder**](docs/HARDWARE.md) | Parts, the screen's signals, where they go on the Ollee board, tips |
| 📲 [**Flashing the firmware**](docs/FLASHING.md) | Getting the watch into update mode and sending the .bin over Bluetooth |
| ⌚ [**Using the watch**](docs/USING.md) | Buttons, faces, setting the time, timers, alarms, games |
| 💻 [**Firmware: build, test, protocol**](firmware/README.md) | Building from source, the emulator tests, the Bluetooth protocol |

## Download

Get `OlleeMIP-<version>.bin` from [Releases](https://github.com/lorah2262-ops/ollee-mip/releases). Or build it yourself
(`firmware/deps.sh` then `firmware/build.sh`, needs `gcc-arm-none-eabi`).

## Credits

- Ollee Watch by Ollee. Thanks to Gregor for help with the board and the update process.
- ST's wireless transport layer (`stm32-mw-wpan`, fetched by `deps.sh`, under ST's licence) and
  the files in `firmware/port/` that are adapted from it (ST's notices kept).
- Faces, art and firmware: Gyle Bugaoan.

## Licence

My code and art: [MIT](LICENSE). ST's code stays under ST's own licence.
