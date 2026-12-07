# Hardware: putting the MIP screen on the Ollee board

> ⚠️ At your own risk. Fine-pitch soldering on a watch board. If you're not confident, do what I
> did: I had a local phone-repair technician do the soldering, with this page as the brief.

## Parts

| Part | Notes |
|---|---|
| Ollee Watch | its board (STM32WB55: the CPU + Bluetooth) is what we reuse |
| **JDI LPM009M360A** | 0.9" colour memory-in-pixel LCD, 72 × 144, 8 colours (1 bit per R, G, B), SPI, no backlight. Get a spare: the glass is thin, my first one cracked |
| Casio F-91W or F-84W case | the screen sits behind the window; 131 × 71 pixels of it show (the firmware draws into exactly that window) |
| Thin enamelled copper wire (~0.1 mm) | for the connections (7 wires; 5 and 6 can share one) |
| Kapton tape | to insulate and hold the wires and the screen's flex |
| CR20xx coin cell | as in the stock watch; the screen runs straight from it |

## The connections

The LPM009M360A's flex ends in a tail of **8 gold fingers**. Hold it with the gold contacts facing
you: finger 1 is on the left.

![The screen's flex tail: 8 fingers](img/screen-flex.jpg)

Each finger goes to a pad on **CN1**, the row of gold pads along the top edge of the Ollee board
(where the stock display was connected):

| MIP finger | Signal | Solder to | Ollee MCU pin |
|---|---|---|---|
| 1 | **SCLK** (serial clock) | CN1 pad 13 | PB3 |
| 2 | **SI** (serial data in) | CN1 pad 11 | PB5 |
| 3 | **SCS** (chip select) | CN1 pad 12 | PB4 |
| 4 | **EXTCOMIN** (COM inversion) | CN1 pad 10 | PB7 |
| 5 | **DISP** (display on) | **VBT** | – |
| 6 | **VDD** | **VBT** | – |
| 7 | NC | nothing | – |
| 8 | **GND** | GND | – |

![The board: CN1 is the row of pads at the top, VBT and GND are labelled above it](img/board.jpg)

- **DISP and VDD both go to VBT** (the battery +), so the screen is simply always on. Fingers 5
  and 6 can share one jumper; that short is intended.
- **Check which end of CN1 is pad 1** before you solder: with a multimeter, pad 13 has continuity
  to the STM32's PB3, pad 11 to PB5, pad 12 to PB4, pad 10 to PB7.
- The firmware drives the screen with plain GPIO (bit-banged SPI, slow enough for the panel) and
  flips EXTCOMIN once a second; it also sends the COM bit over SPI, so it works whichever COM mode
  the panel is in.

The buttons stay as they are: MODE (PD0), LIGHT (PD1), ALARM/24HR (PE4), pressed = high. The
Ollee's LED stays on the board but the firmware never lights it: light can't get through the MIP
screen.

## How mine looks

Thin enamelled copper wire from each finger to its pad, the wires laid over tape so nothing
touches the board:

| | |
|---|---|
| ![](img/wiring-1.jpg) | ![](img/wiring-2.jpg) |
| ![](img/wiring-3.jpg) | ![](img/wiring-4.jpg) |

First light, before closing the case:

| | |
|---|---|
| ![](img/first-light.jpg) | ![](img/first-light-2.jpg) |

## Tips

- **Take the stock display off first** and clean the CN1 pads. Tin the pads, then tack each wire.
- **Short wires, insulated.** Lay them flat and cover them with Kapton so the case back doesn't
  short them.
- **Don't press on the glass, and don't bend the flex at the glass.** The screen is a thin glass
  sandwich. My first one chipped at the corner and its flex tore where it leaves the glass:

  | | |
  |---|---|
  | ![](img/cracked-glass.jpg) | ![](img/cracked-flex.jpg) |

  Support it from below when you close the case; a thin foam pad behind it helps.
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
