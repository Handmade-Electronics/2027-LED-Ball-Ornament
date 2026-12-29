// Sends data over I2C. Every wait has a time limit, so a bad solder joint on
// SDA or SCL cannot freeze the program.
#pragma once
#include <Arduino.h>

// The ATmega328PB has two I2C ports. This is the first one, on PC4 and PC5.
void i2cBegin() {
  TWSR0 = 0;
  TWBR0 = (F_CPU / 400000 - 16) / 2;     // 400 kHz
  TWCR0 = _BV(TWEN);
}

// Starts one step and checks its result. A byte takes about 25 microseconds.
bool i2cStep(uint8_t control, uint8_t expected) {
  TWCR0 = _BV(TWINT) | _BV(TWEN) | control;
  for (uint16_t tries = 1000; !(TWCR0 & _BV(TWINT)); tries--) {
    if (tries == 0) return false;
  }
  return (TWSR0 & 0xF8) == expected;
}

bool i2cByte(uint8_t value, uint8_t expected) {
  TWDR0 = value;
  return i2cStep(0, expected);
}

// Writes count bytes to one register and the ones after it.
bool i2cWrite(uint8_t address, uint8_t reg, const uint8_t *data, uint8_t count) {
  bool ok = i2cStep(_BV(TWSTA), 0x08) &&       // start sent
            i2cByte(address << 1, 0x18) &&     // the chip answered
            i2cByte(reg, 0x28);                // byte accepted
  while (ok && count--) ok = i2cByte(*data++, 0x28);
  TWCR0 = _BV(TWINT) | _BV(TWEN) | _BV(TWSTO);
  for (uint16_t tries = 1000; (TWCR0 & _BV(TWSTO)) && tries; tries--) {}
  if (!ok) TWCR0 = 0;                          // let go of the lines
  if (!ok) TWCR0 = _BV(TWEN);
  return ok;
}
