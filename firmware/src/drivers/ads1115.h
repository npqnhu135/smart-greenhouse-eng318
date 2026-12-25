// drivers/ads1115.h - ADS1115 16-bit ADC, I2C address 0x48.
// The capacitive soil probe gives an analog voltage; the ADS1115 turns it into
// a number and sends it over I2C, so the soil sensor joins the same bus.
#pragma once
#include <stdint.h>

class ADS1115 {
 public:
  explicit ADS1115(uint8_t addr) : addr_(addr) {}
  bool begin();                              // checks the chip answers
  bool readVolts(float* volts);              // single-shot conversion on AIN0
 private:
  bool writeReg(uint8_t reg, uint16_t value);
  bool readReg(uint8_t reg, uint16_t* value);
  uint8_t addr_;
};
