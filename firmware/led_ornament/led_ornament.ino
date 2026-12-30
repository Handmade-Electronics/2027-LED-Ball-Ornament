/*
  2027 LED Ball Ornament, board revision 5

  Shows patterns and scrolling text on 137 LEDs.

  Arduino IDE settings (needs the MiniCore boards, see firmware/README.md)
    Board:           ATmega328
    Variant:         328PB
    Clock:           External 8 MHz
    Serial Monitor:  9600 baud, line ending "Newline"

  FUNCTION button
    short press   next pattern, then the text, then "auto", then pattern 1
    long press    dims slowly until you let go. Press long again within
                  5 seconds to go the other way.

  Switching the power on runs the LED test, then carries on with whatever was
  showing last. A short press skips the test.

  Type "help" in the Serial Monitor for the commands. The scrolling text can be
  up to 80 characters, including spaces (see MAX_TEXT).

  Copyright (c) 2026 Handmade Electronics. Noncommercial use only:
  PolyForm Noncommercial License 1.0.0, see firmware/LICENSE.
*/

#include <EEPROM.h>
#include <avr/sleep.h>
#include <avr/wdt.h>
#include "led_map.h"
#include "led_driver.h"
#include "font5x7.h"
#include "shapes.h"

// Must stay above the first function: the Arduino IDE adds function
// declarations there, and some of them use Mode.
enum Mode : uint8_t { MODE_AUTO, MODE_TEXT, MODE_PATTERN, MODE_TEST, MODE_LED };

const char DEFAULT_TEXT[] = "HAPPY HOLIDAYS 2027";

const uint8_t BUTTON_PIN = 2;            // FUNCTION button, low when pressed
const uint8_t BATTERY_PIN = A0;          // half of the supply voltage
const uint8_t FULL = 255;                // brightest level, 0 is off

// All display times are counted in ticks of 1/80 second.
const uint32_t TICK_US = 12500;
const uint8_t TICKS_PER_SECOND = 80;
const uint16_t AUTO_PATTERN_TICKS = 10 * TICKS_PER_SECOND;
const uint8_t TEST_LED_TICKS = 8;        // 0.1 seconds per LED
const uint8_t TEST_LINE_TICKS = 12;      // per row and column
const uint16_t TEST_ALL_TICKS = 2 * TICKS_PER_SECOND;

const uint8_t PATTERN_COUNT = 19;
const uint8_t DEFAULT_SPEED = 7;         // for text and for patterns
// Ticks per column of text at speeds 1 to 9.
const uint8_t SPEED_TICKS[9] = {18, 16, 14, 12, 10, 8, 7, 5, 4};
// Ticks per step of each pattern at speed 7. Other speeds scale these.
const uint8_t PATTERN_PACE[PATTERN_COUNT] = {
  3,    // tree
  3,    // snowflake
  3,    // turning snowflake
  3,    // star
  3,    // heart
  3,    // rain
  3,    // starlight
  12,   // snow: one row down
  3,    // twinkle
  3,    // swirl
  3,    // pinwheel
  3,    // beacon
  3,    // gears
  3,    // galaxy
  3,    // flower
  3,    // orbits
  3,    // globe
  3,    // ripples
  3,    // life
};

// Brightness. The dimmest setting is still clearly lit.
const uint8_t DIMMEST = 45;
const uint8_t BRIGHTEST = 255;
const uint8_t DEFAULT_BRIGHTNESS = 160;
const uint8_t LOW_BATTERY_BRIGHTNESS = 80;

// Button times in milliseconds.
const uint8_t DEBOUNCE_MS = 25;
const uint16_t LONG_PRESS_MS = 500;
const uint16_t REVERSE_MS = 5000;        // time to press again and reverse
const uint8_t DIM_STEP_MS = 19;          // 4 seconds from brightest to dimmest

// Supply voltages in millivolts. Fine-tune these on a real board: compare the
// "battery" command with a multimeter.
const uint16_t USB_ON_MV = 4400;         // above this, USB is plugged in
const uint16_t USB_OFF_MV = 4300;        // below this, it is running on battery
const uint16_t BATTERY_LOW_MV = 3550;    // dim the LEDs
const uint16_t BATTERY_EMPTY_MV = 3400;  // switch off and sleep
const uint16_t BATTERY_OK_MV = 3700;     // charged enough to start again
const uint8_t LOW_SECONDS = 5;           // how long it must stay low

// ---------------------------------------------------------------- Settings

// The longest scrolling text, in characters, including spaces. Anything typed
// past this is cut off. Each extra character uses 2 bytes of RAM and 1 byte of
// EEPROM. Keep it at 240 or less, because the code counts characters in bytes.
const uint8_t MAX_TEXT = 80;
const uint16_t SETTINGS_MARK = 0x2705;   // tells saved settings from a blank memory

struct Settings {
  uint16_t mark;
  Mode mode;
  uint8_t pattern;                       // 0 to PATTERN_COUNT - 1
  uint8_t textSpeed;                     // 1 to 9
  uint8_t patternSpeed;                  // 1 to 9
  uint8_t brightness;                    // DIMMEST to BRIGHTEST
  char text[MAX_TEXT + 1];
};

Settings settings;

void saveSettings() {
  EEPROM.put(0, settings);               // only writes bytes that changed
}

bool validSpeed(int speed) {
  return speed >= 1 && speed <= 9;
}

void loadSettings() {
  EEPROM.get(0, settings);
  settings.text[MAX_TEXT] = '\0';
  if (settings.mark == SETTINGS_MARK && settings.mode <= MODE_PATTERN &&
      settings.pattern < PATTERN_COUNT && validSpeed(settings.textSpeed) &&
      validSpeed(settings.patternSpeed) && settings.brightness >= DIMMEST) {
    return;
  }
  settings.mark = SETTINGS_MARK;
  settings.mode = MODE_AUTO;
  settings.pattern = 0;
  settings.textSpeed = DEFAULT_SPEED;
  settings.patternSpeed = DEFAULT_SPEED;
  settings.brightness = DEFAULT_BRIGHTNESS;
  strcpy(settings.text, DEFAULT_TEXT);
}

// ----------------------------------------------------------------- Display

uint8_t canvas[SIZE][SIZE];              // draw here with 0 to FULL, then call show()
bool batteryLow = false;
bool brightnessChanged = false;          // the picture must be sent again
uint16_t ticks = 0;
uint16_t lastShow = 0;

void updateTicks() {
  static uint32_t last = 0;
  while (micros() - last >= TICK_US) {
    last += TICK_US;
    ticks++;
  }
}

// The eye notices small changes in dim light most. This makes equal steps in
// level look about equal: full * (level / 255) to the power of 2.
uint8_t eyeLevel(uint8_t level) {
  if (level == 0) return 0;
  uint8_t value = (uint16_t(level) * level + 254) / 255;
  return value;
}

uint8_t currentBrightness() {
  if (batteryLow && settings.brightness > LOW_BATTERY_BRIGHTNESS) {
    return LOW_BATTERY_BRIGHTNESS;
  }
  return settings.brightness;
}

// Sends the canvas to the LEDs.
void show() {
  uint8_t values[CHIP_LEDS];
  memset(values, 0, sizeof(values));
  uint16_t brightness = currentBrightness();
  uint8_t led = 0;
  for (uint8_t y = 0; y < SIZE; y++) {
    uint8_t width = pgm_read_byte(&rowWidth[y]);
    uint8_t left = (SIZE - width) / 2;
    for (uint8_t x = left; x < left + width; x++) {
      uint8_t level = (canvas[y][x] * brightness + 254) / 255;
      values[pgm_read_byte(&ledRegister[led++])] = eyeLevel(level);
    }
  }
  showOnLedChip(values);
  lastShow = ticks;
  brightnessChanged = false;
}

void clearCanvas() {
  memset(canvas, 0, sizeof(canvas));
}

void setPixel(int8_t x, int8_t y, uint8_t level = FULL) {
  if (x >= 0 && x < SIZE && y >= 0 && y < SIZE) canvas[y][x] = level;
}

// led is 1 to 137, numbered as on the board.
void setLed(uint8_t led) {
  led--;
  for (uint8_t y = 0; y < SIZE; y++) {
    uint8_t width = pgm_read_byte(&rowWidth[y]);
    if (led < width) {
      setPixel((SIZE - width) / 2 + led, y);
      return;
    }
    led -= width;
  }
}

void drawPicture(const uint16_t *picture, uint8_t level) {
  for (uint8_t y = 0; y < SIZE; y++) {
    uint16_t row = pgm_read_word(&picture[y]);
    for (uint8_t x = 0; x < SIZE; x++) {
      canvas[y][x] = row & (0x1000 >> x) ? level : 0;
    }
  }
}

// ---------------------------------------------------------- Scrolling text

const uint8_t CHAR_WIDTH = 6;            // 5 columns and a gap
const uint8_t TEXT_TOP = 3;              // the letters use rows 3 to 9
int16_t scrollPosition;

uint8_t textColumn(int16_t column) {
  if (column < 0) return 0;
  uint8_t index = column / CHAR_WIDTH;
  uint8_t part = column % CHAR_WIDTH;
  if (index >= strlen(settings.text) || part == CHAR_WIDTH - 1) return 0;
  char c = settings.text[index];
  if (c < ' ' || c > '~') c = '?';
  return pgm_read_byte(&font5x7[c - ' '][part]);
}

// Moves the text one column left. Returns true when it has scrolled away.
bool stepText() {
  clearCanvas();
  for (uint8_t x = 0; x < SIZE; x++) {
    uint8_t bits = textColumn(scrollPosition + x);
    for (uint8_t y = 0; y < 8; y++) {
      if (bits & (1 << y)) setPixel(x, TEXT_TOP + y);
    }
  }
  show();
  scrollPosition++;
  if (scrollPosition <= int16_t(strlen(settings.text)) * CHAR_WIDTH) return false;
  scrollPosition = -int16_t(SIZE);
  return true;
}

// ---------------------------------------------------------------- Patterns

uint16_t patternStep;

// One fade from dark to full and back while phase goes from 0 to 255.
uint8_t fadeLevel(uint8_t phase) {
  return phase < 128 ? phase * 2 : (255 - phase) * 2;
}

// A different number for each LED, scrambled but the same every time.
uint8_t scramble(uint8_t i) {
  i = i * 167 + 13;
  i ^= i >> 3;
  i *= 29;
  return i ^ (i >> 4);
}

// Rings of light spread out from the middle.
void patternRipples() {
  for (uint8_t y = 0; y < SIZE; y++) {
    for (uint8_t x = 0; x < SIZE; x++) {
      uint8_t distance = pgm_read_byte(&distanceOf[y * SIZE + x]);
      canvas[y][x] = fadeLevel(distance * 2 - patternStep * 4);
    }
  }
}

// One raindrop per column, each with a fading tail and its own speed.
// Positions are in 1/16 of a row, so slow and fast drops both move evenly.
void patternRain() {
  const int16_t ROW = 16;
  const int16_t TAIL = 5 * ROW;
  static int16_t drop[SIZE];             // above the screen while negative
  static uint8_t dropSpeed[SIZE];
  for (uint8_t x = 0; x < SIZE; x++) {
    if (patternStep == 0 || drop[x] >= SIZE * ROW + TAIL) {
      drop[x] = -random(12 * ROW);       // a new drop after a random wait
      dropSpeed[x] = random(6, 14);
    }
    drop[x] += dropSpeed[x];
    for (uint8_t y = 0; y < SIZE; y++) {
      int16_t behind = drop[x] - y * ROW;
      bool lit = behind >= 0 && behind < TAIL;
      canvas[y][x] = lit ? FULL - behind * 3 : 0;
    }
  }
}

// Every LED fades in and out at its own time and speed.
void patternStarlight() {
  for (uint8_t i = 0; i < SIZE * SIZE; i++) {
    uint8_t mix = scramble(i);
    canvas[i / SIZE][i % SIZE] = fadeLevel(mix + patternStep * (1 + (mix >> 3) % 4));
  }
}

// Snowflakes fall, one row per step.
void patternSnow() {
  memmove(canvas[1], canvas[0], (SIZE - 1) * SIZE);
  memset(canvas[0], 0, SIZE);
  setPixel(random(SIZE), 0, random(120, 256));
  if (random(2)) setPixel(random(SIZE), 0, random(120, 256));
}

// Random LEDs flash up and fade away.
void patternTwinkle() {
  for (uint8_t y = 0; y < SIZE; y++) {
    for (uint8_t x = 0; x < SIZE; x++) canvas[y][x] = canvas[y][x] * 15 / 16;
  }
  setPixel(random(SIZE), random(SIZE));
  if (random(16) == 0) setPixel(random(SIZE), random(SIZE));  // now and then, a second one
}

// A snowflake glows and dims, but never goes dark.
void patternSnowflake() {
  drawPicture(snowflakePicture, 95 + fadeLevel(patternStep * 2) / 8 * 5);
}

// The snowflake from the pattern above turns around the center LED in small, crisp
// steps. There is no fading between them, because that would blur the arms.
void patternTurningFlake() {
  uint8_t picture = patternStep / 12 % 8;
  for (uint8_t i = 0; i < SIZE * SIZE; i++) {
    uint8_t half = i <= 84 ? i : 168 - i;
    uint8_t level = pgm_read_byte(&turningFlake[picture][half / 2]);
    if (half % 2) level >>= 4;
    canvas[i / SIZE][i % SIZE] = (level & 15) * 17;
  }
}

// A softly lit tree with twinkling lights and a bright star on top.
void patternTree() {
  for (uint8_t y = 0; y < SIZE; y++) {
    uint16_t row = pgm_read_word(&treePicture[y]);
    for (uint8_t x = 0; x < SIZE; x++) {
      uint8_t level = 0;
      if (row & (0x1000 >> x)) {
        level = 90;
        uint8_t mix = scramble(y * SIZE + x);
        if (y > 0 && y < 11 && mix % 4 == 0) {
          uint8_t light = fadeLevel(mix + patternStep * (2 + (mix >> 4) % 3));
          if (light > level) level = light;
        }
      }
      canvas[y][x] = level;
    }
  }
  setPixel(6, 0);
}

// Two arms of light turn around the middle.
void patternSwirl() {
  for (uint8_t y = 0; y < SIZE; y++) {
    for (uint8_t x = 0; x < SIZE; x++) {
      uint8_t angle = pgm_read_byte(&angleOf[y * SIZE + x]);
      uint8_t distance = pgm_read_byte(&distanceOf[y * SIZE + x]);
      canvas[y][x] = fadeLevel(angle * 2 + distance * 2 - patternStep * 4);
    }
  }
}

// Quick rise, long fade: what a moving edge leaves behind.
uint8_t tailLevel(uint8_t phase) {
  return phase < 224 ? phase + phase / 8 : (255 - phase) * 8;
}

// Four curved blades spin around the center LED, each with a fading tail.
void patternPinwheel() {
  for (uint8_t y = 0; y < SIZE; y++) {
    for (uint8_t x = 0; x < SIZE; x++) {
      uint8_t angle = pgm_read_byte(&angleOf[y * SIZE + x]);
      uint8_t distance = pgm_read_byte(&distanceOf[y * SIZE + x]);
      canvas[y][x] = tailLevel(angle * 4 + distance - patternStep * 6);
    }
  }
  setPixel(6, 6);
}

// One beam sweeps around like a lighthouse.
void patternBeacon() {
  for (uint8_t y = 0; y < SIZE; y++) {
    for (uint8_t x = 0; x < SIZE; x++) {
      uint8_t angle = pgm_read_byte(&angleOf[y * SIZE + x]);
      canvas[y][x] = tailLevel(angle - patternStep * 4);
    }
  }
  setPixel(6, 6);
}

// A three-bladed wheel turns one way, the six-bladed ring around it the other way.
void patternGears() {
  for (uint8_t y = 0; y < SIZE; y++) {
    for (uint8_t x = 0; x < SIZE; x++) {
      uint8_t angle = pgm_read_byte(&angleOf[y * SIZE + x]);
      uint8_t distance = pgm_read_byte(&distanceOf[y * SIZE + x]);
      canvas[y][x] = distance < 56 ? fadeLevel(angle * 3 - patternStep * 5)
                                   : fadeLevel(angle * 6 + patternStep * 5);
    }
  }
  setPixel(6, 6);
}

// Two arms wind up into a spiral, straighten out and wind the other way.
void patternGalaxy() {
  int8_t twist = int16_t(fadeLevel(patternStep)) - 127;
  for (uint8_t y = 0; y < SIZE; y++) {
    for (uint8_t x = 0; x < SIZE; x++) {
      uint8_t angle = pgm_read_byte(&angleOf[y * SIZE + x]);
      uint8_t distance = pgm_read_byte(&distanceOf[y * SIZE + x]);
      canvas[y][x] = fadeLevel(angle * 2 + (int16_t(distance) * twist >> 5) - patternStep * 4);
    }
  }
  setPixel(6, 6);
}

// Six-petaled rings bloom out from the middle and slowly turn.
void patternFlower() {
  for (uint8_t y = 0; y < SIZE; y++) {
    for (uint8_t x = 0; x < SIZE; x++) {
      uint8_t angle = pgm_read_byte(&angleOf[y * SIZE + x]);
      uint8_t distance = pgm_read_byte(&distanceOf[y * SIZE + x]);
      uint8_t petal = fadeLevel(angle * 6 - patternStep * 3) / 2;
      canvas[y][x] = fadeLevel(distance * 2 + petal - patternStep * 4);
    }
  }
}

// Rings of light circle the center LED. Neighboring rings run in opposite directions.
void patternOrbits() {
  for (uint8_t y = 0; y < SIZE; y++) {
    for (uint8_t x = 0; x < SIZE; x++) {
      uint8_t angle = pgm_read_byte(&angleOf[y * SIZE + x]);
      uint8_t distance = pgm_read_byte(&distanceOf[y * SIZE + x]);
      uint8_t ring = (distance + 8) / 16;
      uint8_t move = patternStep * (9 - ring);
      canvas[y][x] = tailLevel((ring & 1 ? angle : -angle) + ring * 90 - move);
    }
  }
  setPixel(6, 6);
}

// Heart-shaped rings bloom out from the center LED.
void patternHeart() {
  for (uint8_t i = 0; i < SIZE * SIZE; i++) {
    uint8_t size = pgm_read_byte(&heartOf[i]);
    canvas[i / SIZE][i % SIZE] = tailLevel(size * 2 - patternStep * 4);
  }
}

// Slanted stripes run around the ball, so the ornament seems to turn.
void patternGlobe() {
  for (uint8_t y = 0; y < SIZE; y++) {
    for (uint8_t x = 0; x < SIZE; x++) {
      uint8_t turn = pgm_read_byte(&turnOf[y * SIZE + x]);
      canvas[y][x] = fadeLevel(turn * 4 + y * 14 - patternStep * 4);
    }
  }
}

// A star on the center LED. Its straight and slanted rays take turns growing.
void patternStar() {
  uint8_t pulse = fadeLevel(patternStep * 3);
  for (uint8_t y = 0; y < SIZE; y++) {
    for (uint8_t x = 0; x < SIZE; x++) {
      uint8_t across = abs(x - 6);
      uint8_t down = abs(y - 6);
      uint8_t shorter = min(across, down);
      uint8_t longer = max(across, down);
      int16_t straight = 255 - shorter * 90 - longer * (22 + (255 - pulse) / 6);
      int16_t slanted = 255 - (longer - shorter) * 90 - longer * (28 + pulse / 6);
      uint8_t distance = pgm_read_byte(&distanceOf[y * SIZE + x]);
      int16_t level = fadeLevel(distance * 2 - patternStep * 4) / 5;
      if (straight > level) level = straight;
      if (slanted > level) level = slanted;
      canvas[y][x] = level;
    }
  }
}

// Conway's Game of Life. New cells fade in and dying cells fade out. It starts
// again from random cells when nothing new happens.
uint16_t lifeCells[SIZE];                      // one bit per LED
uint16_t lifeBefore[SIZE];
uint8_t lifeAge;
const uint8_t bitsIn[8] PROGMEM = {0, 1, 1, 2, 1, 2, 2, 3};

void nextGeneration() {
  bool restart = patternStep == 0 || lifeAge >= 60;
  bool repeats = true;
  uint16_t next[SIZE];
  for (uint8_t y = 0; y < SIZE; y++) {
    uint8_t left = (SIZE - pgm_read_byte(&rowWidth[y])) / 2;
    uint16_t row = 0;
    // Three rows, moved along so that the cell and its neighbors are bits 0 to 2.
    uint16_t above = y ? lifeCells[y - 1] << 1 >> left : 0;
    uint16_t here = lifeCells[y] << 1 >> left;
    uint16_t below = y < SIZE - 1 ? lifeCells[y + 1] << 1 >> left : 0;
    uint16_t bit = 1 << left;
    for (uint8_t x = left; x < SIZE - left; x++) {
      bool alive;
      if (restart) {
        alive = random(5) < 2;
      } else {
        // The cell and its 8 neighbors.
        uint8_t count = pgm_read_byte(&bitsIn[above & 7]) + pgm_read_byte(&bitsIn[here & 7]) +
                        pgm_read_byte(&bitsIn[below & 7]);
        alive = count == 3 || (count == 4 && (here & 2));
      }
      if (alive) row |= bit;
      above >>= 1;
      here >>= 1;
      below >>= 1;
      bit <<= 1;
    }
    next[y] = row;
    if (row != lifeBefore[y]) repeats = false;
  }
  memcpy(lifeBefore, lifeCells, sizeof(next));
  memcpy(lifeCells, next, sizeof(next));
  if (restart) lifeAge = 0;
  else if (repeats && lifeAge < 57) lifeAge = 57;  // show it a little longer
  else lifeAge++;
}

void patternLife() {
  if (patternStep % 20 == 0) nextGeneration();
  for (uint8_t y = 0; y < SIZE; y++) {
    for (uint8_t x = 0; x < SIZE; x++) {
      uint8_t level = canvas[y][x];
      if (lifeCells[y] >> x & 1) level += (255 - level + 3) / 4;
      else level -= (level + 7) / 8;
      canvas[y][x] = level;
    }
  }
}

void stepPattern() {
  switch (settings.pattern) {
    case 0: patternTree(); break;
    case 1: patternSnowflake(); break;
    case 2: patternTurningFlake(); break;
    case 3: patternStar(); break;
    case 4: patternHeart(); break;
    case 5: patternRain(); break;
    case 6: patternStarlight(); break;
    case 7: patternSnow(); break;
    case 8: patternTwinkle(); break;
    case 9: patternSwirl(); break;
    case 10: patternPinwheel(); break;
    case 11: patternBeacon(); break;
    case 12: patternGears(); break;
    case 13: patternGalaxy(); break;
    case 14: patternFlower(); break;
    case 15: patternOrbits(); break;
    case 16: patternGlobe(); break;
    case 17: patternRipples(); break;
    case 18: patternLife(); break;
  }
  patternStep++;
  show();
}

// ---------------------------------------------------------------- LED test

uint8_t testStep;                        // the LEDs, then rows, columns, all on

// Prints how an LED is wired, to help find a bad joint.
void printLed(uint8_t led) {
  uint8_t reg = pgm_read_byte(&ledRegister[led - 1]);
  uint8_t cathode = reg / 16 + 1;
  uint8_t anode = reg % 8 + 1;
  if (anode >= cathode) anode++;
  const char matrix = reg % 16 < 8 ? 'A' : 'B';
  Serial.print(F("LED D"));
  Serial.print(led);
  Serial.print(F(": + on C"));
  Serial.print(matrix);
  Serial.print(anode);
  Serial.print(F(", - on C"));
  Serial.print(matrix);
  Serial.println(cathode);
}

// Shows one test step and returns how many ticks to hold it. Returns 0 at the end.
uint16_t stepTest() {
  uint8_t step = testStep++;
  clearCanvas();
  if (step < LED_COUNT) {
    setLed(step + 1);
    show();
    printLed(step + 1);
    return TEST_LED_TICKS;
  }
  step -= LED_COUNT;
  if (step < SIZE) {
    if (step == 0) Serial.println(F("Rows, top to bottom"));
    for (uint8_t x = 0; x < SIZE; x++) setPixel(x, step);
    show();
    return TEST_LINE_TICKS;
  }
  step -= SIZE;
  if (step < SIZE) {
    if (step == 0) Serial.println(F("Columns, left to right"));
    for (uint8_t y = 0; y < SIZE; y++) setPixel(step, y);
    show();
    return TEST_LINE_TICKS;
  }
  if (step == SIZE) {
    Serial.println(F("All LEDs on"));
    memset(canvas, FULL, sizeof(canvas));
    show();
    return TEST_ALL_TICKS;
  }
  Serial.println(F("Test finished"));
  return 0;
}

// ---------------------------------------------------------- Choosing a mode

Mode mode;
bool autoShowsText;
uint16_t autoStarted;
uint16_t lastStep;
uint16_t stepTime;                       // ticks until the next step
bool batteryPictureShown = false;
uint16_t batteryPictureStarted;

void startMode(Mode newMode) {
  mode = newMode;
  clearCanvas();
  scrollPosition = -int16_t(SIZE);
  patternStep = 0;
  testStep = 0;
  autoShowsText = true;
  stepTime = 0;
  batteryPictureShown = false;
}

uint16_t textTime() {
  return SPEED_TICKS[settings.textSpeed - 1];
}

uint16_t patternTime() {
  uint16_t pace = PATTERN_PACE[settings.pattern];
  uint16_t time = pace * SPEED_TICKS[settings.patternSpeed - 1] / SPEED_TICKS[7 - 1];
  return time ? time : 1;
}

// Text, then a pattern, then the text again and the next pattern.
void stepAuto() {
  if (!autoShowsText && uint16_t(ticks - autoStarted) >= AUTO_PATTERN_TICKS) {
    settings.pattern = (settings.pattern + 1) % PATTERN_COUNT;
    autoShowsText = true;
  }
  if (autoShowsText) {
    stepTime = textTime();
    if (stepText()) {
      autoShowsText = false;
      autoStarted = ticks;
      patternStep = 0;
      clearCanvas();
    }
  } else {
    stepTime = patternTime();
    stepPattern();
  }
}

void showBatteryPicture() {
  if (mode == MODE_TEST || mode == MODE_LED) return;
  uint8_t saved[SIZE][SIZE];             // snow and twinkle build on the last picture
  memcpy(saved, canvas, sizeof(canvas));
  drawPicture(batteryPicture, FULL);
  show();
  memcpy(canvas, saved, sizeof(canvas));
  batteryPictureShown = true;
  batteryPictureStarted = ticks;
}

void updateDisplay() {
  if (batteryPictureShown) {
    if (uint16_t(ticks - batteryPictureStarted) < 2 * TICKS_PER_SECOND) return;
    batteryPictureShown = false;
    autoStarted += 2 * TICKS_PER_SECOND;
  }
  if (uint16_t(ticks - lastStep) < stepTime) {
    // Between slow steps, still show a change of brightness smoothly.
    if (brightnessChanged && uint16_t(ticks - lastShow) >= 2) show();
    return;
  }
  lastStep = ticks;
  switch (mode) {
    case MODE_AUTO: stepAuto(); break;
    case MODE_TEXT: stepTime = textTime(); stepText(); break;
    case MODE_PATTERN: stepTime = patternTime(); stepPattern(); break;
    case MODE_LED: if (brightnessChanged) show(); break;
    case MODE_TEST:
      stepTime = stepTest();
      if (stepTime == 0) startMode(settings.mode);
      break;
  }
}

void useMode(Mode newMode) {
  settings.mode = newMode;
  saveSettings();
  startMode(newMode);
}

// ---------------------------------------------------------- FUNCTION button

// Pattern 1 to the last, then the text, then auto, then pattern 1 again.
void showNext() {
  if (mode == MODE_TEST || mode == MODE_LED) {
    startMode(settings.mode);            // just end the test
  } else if (settings.mode == MODE_PATTERN && settings.pattern < PATTERN_COUNT - 1) {
    settings.pattern++;
    useMode(MODE_PATTERN);
  } else if (settings.mode == MODE_PATTERN) {
    useMode(MODE_TEXT);
  } else if (settings.mode == MODE_TEXT) {
    useMode(MODE_AUTO);
  } else {
    settings.pattern = 0;
    useMode(MODE_PATTERN);
  }
}

void changeBrightness(int8_t direction) {
  if (direction < 0 && settings.brightness > DIMMEST) settings.brightness--;
  if (direction > 0 && settings.brightness < BRIGHTEST) settings.brightness++;
  brightnessChanged = true;
}

void updateButton() {
  static bool pressed = false;
  static bool dimming = false;           // this press has become a long press
  static bool dimmedBefore = false;
  static int8_t direction = -1;
  static uint32_t lastChange = 0;
  static uint32_t pressStart = 0;
  static uint32_t lastDimmingEnd = 0;
  static uint32_t lastDimStep = 0;

  uint32_t now = millis();
  bool down = digitalRead(BUTTON_PIN) == LOW;

  if (down != pressed && now - lastChange >= DEBOUNCE_MS) {
    pressed = down;
    lastChange = now;
    if (pressed) {
      pressStart = now;
    } else if (dimming) {
      dimming = false;
      dimmedBefore = true;
      lastDimmingEnd = now;
      saveSettings();
    } else {
      showNext();
    }
  }

  if (pressed && !dimming && now - pressStart >= LONG_PRESS_MS) {
    dimming = true;
    lastDimStep = now;
    bool reverse = dimmedBefore && pressStart - lastDimmingEnd <= REVERSE_MS;
    direction = reverse ? -direction : -1;
    // At the end of the range, go the only way that is left.
    if (settings.brightness <= DIMMEST) direction = 1;
    if (settings.brightness >= BRIGHTEST) direction = -1;
  }
  while (dimming && now - lastDimStep >= DIM_STEP_MS) {
    lastDimStep += DIM_STEP_MS;
    changeBrightness(direction);
  }
}

// ----------------------------------------------------------------- Battery

bool usbConnected = false;

// The supply voltage in millivolts. On battery this is the battery voltage.
uint16_t supplyMillivolts() {
  uint16_t sum = 0;
  for (uint8_t i = 0; i < 8; i++) sum += analogRead(BATTERY_PIN);
  return sum * 825UL / 1023;             // 3.3 V x 2 (R8, R9) / 8 readings
}

// Wakes the chip from sleep. Being called is all it has to do.
ISR(WDT_vect) {}

void sleepEightSeconds() {
  noInterrupts();
  wdt_reset();
  MCUSR &= ~_BV(WDRF);
  WDTCSR = _BV(WDCE) | _BV(WDE);
  WDTCSR = _BV(WDIE) | _BV(WDP3) | _BV(WDP0);  // interrupt after 8 seconds
  uint8_t adc = ADCSRA;
  ADCSRA = 0;                            // the ADC would keep using power
  set_sleep_mode(SLEEP_MODE_PWR_DOWN);
  sleep_enable();
  interrupts();
  sleep_cpu();
  sleep_disable();
  wdt_disable();
  ADCSRA = adc;
}

// Switches the LEDs off and sleeps until USB is plugged in or the battery is
// charged. This keeps the battery from being drained too far.
void waitForCharge() {
  Serial.println(F("Battery empty. Sleeping until it is charged."));
  Serial.flush();
  stopLedChip();
  do {
    sleepEightSeconds();
    delay(5);                            // let the voltage reading settle
  } while (supplyMillivolts() < BATTERY_OK_MV);
  batteryLow = false;
  startLedChip();
  startMode(settings.mode);
}

void updateBattery() {
  static uint32_t lastCheck = 0;
  static uint8_t lowSeconds = 0;
  static uint8_t emptySeconds = 0;
  if (millis() - lastCheck < 1000) return;
  lastCheck = millis();

  uint16_t mv = supplyMillivolts();
  if (!usbConnected && mv > USB_ON_MV) {
    usbConnected = true;
    batteryLow = false;
    brightnessChanged = true;
    showBatteryPicture();
  } else if (usbConnected && mv < USB_OFF_MV) {
    usbConnected = false;
  }

  lowSeconds = mv < BATTERY_LOW_MV ? lowSeconds + 1 : 0;
  emptySeconds = mv < BATTERY_EMPTY_MV ? emptySeconds + 1 : 0;
  if (emptySeconds >= LOW_SECONDS) {
    lowSeconds = emptySeconds = 0;
    waitForCharge();
  } else if (lowSeconds >= LOW_SECONDS) {
    lowSeconds = LOW_SECONDS;
    if (!batteryLow) brightnessChanged = true;
    batteryLow = true;                   // stays dim until USB is plugged in
  }
}

// ---------------------------------------------------------------- Commands

void printHelp() {
  Serial.println(F("text HELLO        scroll this text (up to 80 characters)"));
  Serial.println(F("pattern 3         1 tree, 2 snowflake, 3 turning snowflake, 4 star, 5 heart,"));
  Serial.println(F("                  6 rain, 7 starlight, 8 snow, 9 twinkle, 10 swirl,"));
  Serial.println(F("                  11 pinwheel, 12 beacon, 13 gears, 14 galaxy, 15 flower,"));
  Serial.println(F("                  16 orbits, 17 globe, 18 ripples, 19 life"));
  Serial.println(F("auto              text, then each pattern in turn"));
  Serial.println(F("next              same as a short press of FUNCTION"));
  Serial.println(F("speed text 7      1 slow to 9 fast"));
  Serial.println(F("speed pattern 7   1 slow to 9 fast"));
  Serial.println(F("brightness 5      1 dim to 9 bright"));
  Serial.println(F("battery           battery voltage, or USB connected"));
  Serial.println(F("test              check every LED"));
  Serial.println(F("led 17            light one LED"));
}

// Takes "text 7" or "pattern 7". Just "7" sets both.
bool setSpeed(const char *value) {
  bool forText = !strncasecmp_P(value, PSTR("text "), 5);
  bool forPatterns = !strncasecmp_P(value, PSTR("pattern "), 8);
  const char *number = strrchr(value, ' ');
  int speed = atoi(number ? number + 1 : value);
  if (!validSpeed(speed)) return false;
  if (!forText && !forPatterns) {
    if (number) return false;            // some other word
    forText = forPatterns = true;
  }
  if (forText) settings.textSpeed = speed;
  if (forPatterns) settings.patternSpeed = speed;
  return true;
}

void printBattery() {
  uint16_t mv = supplyMillivolts();
  if (usbConnected) {
    Serial.print(F("USB connected, supply "));
  } else {
    Serial.print(F("Battery "));
  }
  Serial.print(mv / 1000);
  Serial.print('.');
  if (mv % 1000 < 100) Serial.print('0');
  Serial.print(mv % 1000 / 10);
  Serial.println(F(" V"));
}

void runCommand(char *line) {
  char *value = strchr(line, ' ');
  if (value) *value++ = '\0';
  else value = line + strlen(line);
  int number = atoi(value);

  if (!strcasecmp_P(line, PSTR("text")) && *value) {
    strncpy(settings.text, value, MAX_TEXT);
    settings.text[MAX_TEXT] = '\0';
    useMode(MODE_TEXT);
  } else if (!strcasecmp_P(line, PSTR("pattern")) && number >= 1 && number <= PATTERN_COUNT) {
    settings.pattern = number - 1;
    useMode(MODE_PATTERN);
  } else if (!strcasecmp_P(line, PSTR("next"))) {
    showNext();
  } else if (!strcasecmp_P(line, PSTR("auto"))) {
    useMode(MODE_AUTO);
  } else if (!strcasecmp_P(line, PSTR("speed")) && setSpeed(value)) {
    saveSettings();
  } else if (!strcasecmp_P(line, PSTR("brightness")) && validSpeed(number)) {
    settings.brightness = DIMMEST + (number - 1) * (BRIGHTEST - DIMMEST) / 8;
    brightnessChanged = true;
    saveSettings();
  } else if (!strcasecmp_P(line, PSTR("battery"))) {
    printBattery();
    return;
  } else if (!strcasecmp_P(line, PSTR("test"))) {
    startMode(MODE_TEST);
  } else if (!strcasecmp_P(line, PSTR("led")) && number >= 1 && number <= LED_COUNT) {
    startMode(MODE_LED);
    setLed(number);
    show();
    printLed(number);
    return;
  } else if (!strcasecmp_P(line, PSTR("help"))) {
    printHelp();
    return;
  } else {
    Serial.println(F("Command not understood."));
    printHelp();
    return;
  }
  Serial.println(F("OK"));
}

void readSerial() {
  static char line[MAX_TEXT + 6];        // "text " and the longest text
  static uint8_t length = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      line[length] = '\0';
      if (length) runCommand(line);
      length = 0;
    } else if (length < sizeof(line) - 1) {
      line[length++] = c;
    }
  }
}

// ------------------------------------------------------------------- Main

// The .noinit section is not cleared when the program starts. A reset leaves
// this value in place, but it is lost when the power goes off. That is how the
// program tells the RESET button or the Serial Monitor from switching on.
uint32_t runningMark __attribute__((section(".noinit")));
const uint32_t RUNNING = 0x2027BA11;

bool wasReset() {
  bool reset = runningMark == RUNNING;
  runningMark = RUNNING;
  return reset;
}

// If the LED chip stops answering, say so and try again every 2 seconds.
void checkLedChip() {
  static uint32_t lastTry = 0;
  if (ledChipFound || millis() - lastTry < 2000) return;
  lastTry = millis();
  Serial.println(F("The LED chip (U5) does not answer. Trying again."));
  if (startLedChip()) startMode(mode);
}

void setup() {
  // Pins that are not connected would waste power if they were left floating.
  PORTB |= 0x3F;
  PORTC |= 0x0E;
  PORTD |= _BV(3) | _BV(5) | _BV(6) | _BV(7);
  PORTE |= 0x0F;
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  Serial.begin(9600);
  Serial.println(F("2027 LED Ball Ornament. Type help for commands."));
  bool reset = wasReset();
  loadSettings();
  uint32_t seed = 0;                     // noise in the last bit of each reading
  for (uint8_t i = 0; i < 32; i++) seed = (seed << 1) ^ analogRead(BATTERY_PIN);
  randomSeed(seed);
  usbConnected = supplyMillivolts() > USB_ON_MV;
  startLedChip();
  startMode(reset ? settings.mode : MODE_TEST);
}

void loop() {
  updateTicks();
  readSerial();
  updateButton();
  updateBattery();
  checkLedChip();
  updateDisplay();
}
