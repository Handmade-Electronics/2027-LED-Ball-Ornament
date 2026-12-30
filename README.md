# 2027 LED Ball Ornament

A battery-powered, USB-C rechargeable ornament with 137 white LEDs.

| Front | Back |
|---|---|
| ![3D render of the front, showing the LED grid](images/front.png) | ![3D render of the back, showing the electronics and USB-C port](images/back.png) |

> **Status: rev 5, PCB prototype on order.** This board has not been built or
> tested yet, so I don't recommend ordering your own until it has been.
> The firmware is written, but has only been tested on a computer model of the board.

## Light patterns

[![Animation of the 18 light patterns on the round ornament](images/patterns.gif)](https://handmade-electronics.github.io/2027-LED-Ball-Ornament/)

**[Open the live preview](https://handmade-electronics.github.io/2027-LED-Ball-Ornament/)** to see each
pattern large and change its speed. This is a computer animation, not a video of a real board.

## Hardware

| Function | Part |
|---|---|
| Microcontroller | ATmega328PB at 8 MHz |
| LED driver | IS31FL3731 (not the IS31FL3731C), I2C address 0x74 |
| LEDs | 137 white, 0805 |
| Battery | 450 mAh single-cell Li-Po, size 503030 (nominally 5 x 30 x 30 mm) |
| Battery charger | TP4057, about 100 mA |
| 3.3 V regulator | HT7333-A |
| USB to serial | CH340N |

- **Switch ON:** the LEDs run from USB when it's plugged in (while the battery charges), and from the battery when it isn't.
- **Switch OFF:** the LEDs stay dark, but the battery still charges when USB is plugged in.
- The switch must be ON to upload code.
- Has a reset button and a function button.
- Has six programming pads for loading the bootloader with a 3.3 V programmer.

## Folders

- [`hardware/`](hardware): KiCad 10 schematic, two-layer board, footprint and 3D models
- [`firmware/`](firmware): Arduino code, with setup and upload instructions
- [`images/`](images): pictures of the board and its light patterns
- [`docs/`](docs): the live preview page

To view the design, open `hardware/2027-ornament.kicad_pro` in KiCad 10 or newer.

## License

Copyright © 2026 Handmade Electronics

**You're welcome to make this ornament for yourself as a hobby project. Selling it, or using
these files commercially, is not allowed.** For commercial use, contact Handmade Electronics
at [owner@handmade-electronics.com](mailto:owner@handmade-electronics.com) for permission.

- **Hardware and pictures:** [CC BY-NC-SA 4.0](hardware/LICENSE)
- **Firmware:** [PolyForm Noncommercial 1.0.0](firmware/LICENSE), except the font, which has its own BSD license

The STEP models in `hardware/3d` come from other authors, including the KiCad
library. They keep their own licenses, which are listed at the top of each file.
