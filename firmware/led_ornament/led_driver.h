// Driver for the IS31FL3731 LED chip (U5).
//
// The chip has eight pages of memory, each holding one full picture. A new
// picture is written to a page that is not being shown, and then the chip is
// told to show that page. This keeps half-drawn pictures off the LEDs.
#pragma once
#include <Arduino.h>
#include "i2c.h"
#include "led_map.h"

const uint8_t LED_ON_PIN = 4;            // SDB of the LED chip, high = running
const uint8_t LED_CHIP = 0x74;           // I2C address

const uint8_t REG_PAGE = 0xFD;           // chooses the page to read or write
const uint8_t PAGE_FUNCTION = 0x0B;      // the page with the chip's settings
const uint8_t REG_PICTURE = 0x01;        // on that page: the picture to show
const uint8_t REG_RUN = 0x0A;            // on that page: 0 = stopped, 1 = running
const uint8_t REG_BRIGHTNESS = 0x24;     // on a picture page: the first LED
const uint8_t CHIP_LEDS = 144;           // the chip can drive 144, the board has 137

bool ledChipFound = false;
uint8_t shownPage = 0;

bool writeRegisters(uint8_t first, const uint8_t *data, uint8_t count) {
  return i2cWrite(LED_CHIP, first, data, count);
}

bool writeRegister(uint8_t reg, uint8_t value) {
  return writeRegisters(reg, &value, 1);
}

// Prepares the chip with every LED dark. Returns false if it does not answer.
bool startLedChip() {
  pinMode(LED_ON_PIN, OUTPUT);
  digitalWrite(LED_ON_PIN, HIGH);
  delay(1);
  i2cBegin();

  // Only switch on positions that have an LED. The datasheet warns that
  // missing LEDs left switched on disturb the others.
  uint8_t start[REG_BRIGHTNESS + CHIP_LEDS];
  memset(start, 0, sizeof(start));       // no blinking, brightness 0
  for (uint8_t i = 0; i < LED_COUNT; i++) {
    uint8_t reg = pgm_read_byte(&ledRegister[i]);
    start[reg / 8] |= 1 << (reg % 8);
  }

  ledChipFound = writeRegister(REG_PAGE, PAGE_FUNCTION);
  for (uint8_t reg = 0; reg <= 0x0C && ledChipFound; reg++) {
    ledChipFound = writeRegister(reg, 0);  // stopped, picture mode, no audio
  }
  for (uint8_t page = 0; page < 2 && ledChipFound; page++) {
    ledChipFound = writeRegister(REG_PAGE, page) &&
                   writeRegisters(0, start, sizeof(start));
  }
  ledChipFound = ledChipFound && writeRegister(REG_PAGE, PAGE_FUNCTION) &&
                 writeRegister(REG_RUN, 1);
  shownPage = 0;
  return ledChipFound;
}

// values holds one brightness for each of the chip's 144 positions.
void showOnLedChip(const uint8_t *values) {
  if (!ledChipFound) return;
  uint8_t page = shownPage ^ 1;
  ledChipFound = writeRegister(REG_PAGE, page) &&
                 writeRegisters(REG_BRIGHTNESS, values, CHIP_LEDS) &&
                 writeRegister(REG_PAGE, PAGE_FUNCTION) &&
                 writeRegister(REG_PICTURE, page);
  if (ledChipFound) shownPage = page;
}

void stopLedChip() {
  digitalWrite(LED_ON_PIN, LOW);
  ledChipFound = false;
}
