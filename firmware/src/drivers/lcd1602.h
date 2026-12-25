// drivers/lcd1602.h - 16x2 character LCD through a PCF8574 I2C backpack (0x27 or 0x3F).
// Written on top of i2c_bus so the LCD shares the bus mutex with the sensors.
#pragma once
#include <stdint.h>

class LCD1602 {
 public:
  explicit LCD1602(uint8_t addr) : addr_(addr) {}
  bool begin();
  void printLine(uint8_t row, const char* text);   // pads/cuts to 16 characters
 private:
  void command(uint8_t c);
  void data(uint8_t d);
  void send(uint8_t value, uint8_t mode);
  void write4(uint8_t nibble);
  uint8_t addr_;
  bool ok_ = false;
};
