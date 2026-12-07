# Ollee MIP: a colour memory-in-pixel screen in the Ollee Watch

| | | |
|---|---|---|
| ![In a Casio F-84W case](docs/img/watch-f84w.jpg) | ![In a Casio F-91W case](docs/img/watch-f91w.jpg) | ![The board with the screen wired on](docs/img/wiring-4.jpg) |

![The 31 built-in faces](docs/faces.png)

### [▶ Try all the faces in your browser](https://lorah2262-ops.github.io/ollee-mip/) · [⚡ Flash your watch from the browser](https://lorah2262-ops.github.io/ollee-mip/flash.html)

This is my mod of the [Ollee Watch](https://www.olleewatch.com/): I swapped its segment LCD for a
**JDI LPM009M360A** colour memory-in-pixel screen (72 × 144, 8 colours, readable in sunlight), put it
in a Casio F-91W / F-84W case and wrote a whole new firmware for it from scratch.

A lot of you asked how I did it, so I'm sharing all of it, free and open: the parts and the exact
wiring with photos, the firmware and its full source, and a page that flashes it to your watch
straight from your phone's browser. Build one, make your own faces, and show me what you make!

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
- **Updates over Bluetooth**, no cable and no app: the [flash page](https://lorah2262-ops.github.io/ollee-mip/flash.html)
  sends the firmware from Chrome and sets the time.

The watch works on its own: faces, stopwatch, timers, alarms and games all run on the watch, and the
time can be set from the flash page or with the buttons. Notifications, music and the rest need a
phone app; the Bluetooth protocol is fully documented, so you can build one.

## Guides

| | |
|---|---|
| 🔧 [**Hardware: what to solder**](docs/HARDWARE.md) | Parts, the screen's signals, where they go on the Ollee board, tips |
| 📲 [**Flashing the firmware**](docs/FLASHING.md) | One page in Chrome: update mode, flash, set the time |
| ⌚ [**Using the watch**](docs/USING.md) | Buttons, faces, setting the time, timers, alarms, games |
| 💻 [**Firmware: build, test, protocol**](firmware/README.md) | Building from source, the emulator tests, the Bluetooth protocol |

## Download

The [flash page](https://lorah2262-ops.github.io/ollee-mip/flash.html) has the latest built in. The `.bin` is also on
[Releases](https://github.com/lorah2262-ops/ollee-mip/releases), or build it yourself (`firmware/deps.sh` then
`firmware/build.sh`, needs `gcc-arm-none-eabi`).

## Credits

- Ollee Watch by Ollee. Thanks to Gregor for help with the board and the update process.
- ST's wireless transport layer (`stm32-mw-wpan`, fetched by `deps.sh`, under ST's licence) and
  the files in `firmware/port/` that are adapted from it (ST's notices kept).
- Faces, art and firmware: Gyle Bugaoan.

## Licence

My code and art: [MIT](LICENSE). ST's code stays under ST's own licence.
