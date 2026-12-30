# Firmware

An Arduino sketch for the ornament: [`led_ornament`](led_ornament/led_ornament.ino).

> **Not tested on a real board yet.** It compiles, and it has been run on a
> computer model of the board.

## Using the ornament

**Switching on** runs the LED test (about 20 seconds), then carries on with
whatever was showing last. A short press of FUNCTION skips the test. RESET and
opening the Serial Monitor do not run it. After switching off, wait a few
seconds before switching on again, or the test may be skipped.

| FUNCTION button | What it does |
|---|---|
| Short press | Next pattern, then the text, then auto, then pattern 1 |
| Long press | Dims slowly until you let go |
| Long press again within 5 seconds | Goes the other way: brighter, then dimmer |

At the dimmest setting, a long press always makes it brighter.

**Battery:** a battery picture shows for 2 seconds when USB is plugged in. When
the battery is low, the LEDs dim. When it is nearly empty, they switch off until
it is charged.

## Setting up the Arduino IDE

1. In **File > Preferences > Additional boards manager URLs**, add
   `https://mcudude.github.io/MiniCore/package_MCUdude_MiniCore_index.json`
2. In **Tools > Board > Boards Manager**, install **MiniCore**.
3. In **Tools**, choose:

| Setting | Value |
|---|---|
| Board | MiniCore > ATmega328 |
| Clock | External 8 MHz |
| BOD | BOD 2.7V |
| Variant | 328PB |
| Bootloader | Yes (UART0) |

## New board: load the bootloader once

A new chip is empty, so this is needed before USB uploads work.

1. Unplug USB and set the switch to OFF.
2. Connect a **3.3 V** programmer to the six BOOTLOADER pads. It must also power
   the board through the 3V3 pad. **5 V can damage the board.**
3. Choose your programmer in **Tools > Programmer**, then **Tools > Burn Bootloader**.

## Uploading the sketch

1. Plug in USB and set the switch to **ON**.
2. Open `led_ornament/led_ornament.ino`, choose the port and click **Upload**.

## Commands

Open the Serial Monitor at **9600 baud** with line ending **Newline**.

| Command | What it does |
|---|---|
| `text HELLO` | Scrolls this text (up to 80 characters, see below) |
| `pattern 3` | 1 tree, 2 snowflake, 3 turning snowflake, 4 star, 5 heart, 6 rain, 7 starlight, 8 snow, 9 twinkle, 10 swirl, 11 pinwheel, 12 beacon, 13 gears, 14 galaxy, 15 flower, 16 orbits, 17 globe, 18 ripples, 19 life |
| `auto` | The text, then each pattern in turn |
| `next` | Same as a short press of FUNCTION |
| `speed text 7`, `speed pattern 7` | 1 slow to 9 fast |
| `brightness 5` | 1 dim to 9 bright |
| `battery` | Battery voltage, or USB connected |
| `test` | Runs the LED test and prints how each LED is wired |
| `led 17` | Lights one LED |
| `help` | Lists the commands |

**Text limit:** the scrolling text can be up to **80 characters**, including
spaces. Anything past that is cut off without a warning. The limit is `MAX_TEXT`
in `led_ornament.ino`.

## License

For noncommercial use only, under the PolyForm Noncommercial License 1.0.0. See [LICENSE](LICENSE). The letters in `font5x7.h` come from the Adafruit
GFX Library and keep their own BSD license, which is at the top of that file.
