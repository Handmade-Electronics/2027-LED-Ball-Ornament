# 2027 LED Ball Ornament

A battery-powered, USB-C rechargeable ornament with 137 white LEDs.

| Front | Back |
|---|---|
| ![3D render of the front, showing the LED grid](images/front.png) | ![3D render of the back, showing the electronics and USB-C port](images/back.png) |

> **Status: rev 4 PCB prototype on order.** This board has not been built or
> tested yet, so I don't recommend ordering your own until it has been.
> The firmware is still to come.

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

- Runs from USB while the battery charges, and switches over automatically.
- Has an on/off switch, a reset button and a function button.
- Has six programming pads for loading the bootloader with a 3.3 V programmer.

## Folders

- [`hardware/`](hardware): KiCad 10 schematic, two-layer board, footprint and 3D models
- [`firmware/`](firmware): code (coming later)
- [`images/`](images): pictures of the board

To view the design, open `hardware/2027-ornament.kicad_pro` in KiCad 10 or newer.

## License

Copyright © 2026 Handmade Electronics

**You're welcome to make this ornament for yourself as a hobby project. Selling it, or using
these files commercially, is not allowed.** For commercial use, contact Handmade Electronics
at [owner@handmade-electronics.com](mailto:owner@handmade-electronics.com) for permission.

- **Hardware and pictures:** [CC BY-NC-SA 4.0](hardware/LICENSE)
- **Firmware:** [PolyForm Noncommercial 1.0.0](firmware/LICENSE)

The STEP models in `hardware/3d` come from other authors, including the KiCad
library. They keep their own licenses, which are listed at the top of each file.
