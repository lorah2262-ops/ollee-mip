# Hardware: putting the MIP screen on the Ollee board

> ⚠️ At your own risk. Fine-pitch soldering on a watch board. If you're not confident, do what I
> did: I had a local phone-repair technician do the soldering, with this page as the brief.

## Parts

| Part | Notes |
|---|---|
| Ollee Watch | its board (STM32WB55: the CPU + Bluetooth) is what we reuse |
| **JDI LPM009M360A** | 0.9" colour memory-in-pixel LCD, 72 × 144, 8 colours (1 bit per R, G, B), SPI, no backlight. Get a spare: the glass is thin, my first one cracked |
| Casio F-91W case | the screen sits behind the F-91W window; 131 × 71 pixels of it show (the firmware draws into exactly that window) |
| Thin enamelled wire (~0.1 mm / 38 AWG) or a small FPC breakout | for the 7 connections |
| Kapton tape | to insulate and hold the wires and the screen's flex |
| CR20xx coin cell | as in the stock watch; the screen runs straight from it |

## The connections

The firmware drives the screen with plain GPIO (bit-banged SPI, slow enough for the panel). These
are the 7 wires:

| Screen pin (LPM009M360A) | Goes to | Ollee MCU pin | Notes |
|---|---|---|---|
| **SCLK** (serial clock) | the pad routed to PB3 | PB3 | |
| **SI** (serial data in) | the pad routed to PB5 | PB5 | |
| **SCS** (chip select, active high) | the pad routed to PB4 | PB4 | |
| **EXTCOMIN** (COM inversion) | the pad routed to PB7 | PB7 | toggled once a second; the firmware also sends the COM bit over SPI, so EXTMODE high or low both work |
| **DISP** (display on) | **CN1 pad 14**, on its own | PC12 | keep it on its own pad: don't bridge it to a neighbour |
| **VDD** (and VDDA if your flex has both) | **VBT** (the battery +) | – | alone, straight to the battery rail |
| **VSS** (and VSSA) | GND | – | |

Check the screen's pin numbers on the flex against the LPM009M360A datasheet; pin numbering
differs between flex breakouts. The MCU pins are what the firmware uses
([main.c](../firmware/main.c), top of the file), so if you're unsure which pad is which, check
continuity from the pad to the MCU pin with a multimeter.

> **Pad numbers wanted.** The Ollee pad for DISP (CN1 pad 14) and VDD (VBT) are confirmed on my
> watch. For SCLK, SI, SCS and EXTCOMIN, find the pads with a continuity check to PB3, PB5, PB4 and
> PB7. If you map them, open an issue or a pull request with photos and I'll add them here.

The buttons stay as they are: MODE (PD0), LIGHT (PD1), ALARM/24HR (PE4), pressed = high. The
Ollee's LED stays on the board but the firmware never lights it: light can't get through the MIP
screen.

## Tips

- **Remove the stock display first** and clean the pads. Tin the pads, then tack each wire.
- **Short wires, insulated.** Lay them flat and cover them with Kapton so the case back doesn't
  short them.
- **Don't press on the glass.** The screen is a thin glass sandwich; support it from below when
  you close the case. A thin foam pad behind it helps.
- **Test before closing.** Flash the firmware (next page) with the case open: the screen should
  show the Casio face within a second of power-up.
- **Dim?** MIP screens reflect room light, they don't glow. They look best in daylight or under a
  lamp. Seen through the F-91W's window they look darker than bare; that's normal.
- **SWD didn't work for me** (the debug pins never answered), so I never used a cable. Bluetooth
  updates do everything, including going back to the official firmware.

## Power

The screen's VDD runs from the coin cell directly. The firmware keeps it cheap: the panel only
gets the lines that changed, about once a minute, and holds the picture with no power to the pixels
(memory-in-pixel). The COM inversion once a second is the only regular work. The watch reads its
battery from the CPU's internal reference and shows it on the INFO face.
