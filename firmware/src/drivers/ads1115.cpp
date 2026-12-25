#include "ads1115.h"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "../core/codecs.h"
#include "i2c_bus.h"

static const uint8_t REG_CONVERSION = 0x00, REG_CONFIG = 0x01;

bool ADS1115::writeReg(uint8_t reg, uint16_t v) {
  uint8_t buf[3] = {reg, (uint8_t)(v >> 8), (uint8_t)v};
  return i2c::write(addr_, buf, 3);
}

bool ADS1115::readReg(uint8_t reg, uint16_t* v) {
  uint8_t rx[2];
  if (!i2c::writeRead(addr_, &reg, 1, rx, 2)) return false;
  *v = ((uint16_t)rx[0] << 8) | rx[1];
  return true;
}

bool ADS1115::begin() { return i2c::probe(addr_); }

bool ADS1115::readVolts(float* volts) {
  if (!writeReg(REG_CONFIG, ADS1115_CONFIG_AIN0)) return false;   // start a conversion
  vTaskDelay(pdMS_TO_TICKS(9));                                    // 128 SPS -> 7.8 ms
  uint16_t cfg = 0;
  for (int i = 0; i < 5; i++) {                                    // wait for "conversion done" bit
    if (!readReg(REG_CONFIG, &cfg)) return false;
    if (cfg & 0x8000) break;
    vTaskDelay(pdMS_TO_TICKS(2));
  }
  uint16_t raw = 0;
  if (!readReg(REG_CONVERSION, &raw)) return false;
  *volts = ads1115ToVolts((int16_t)raw);
  return true;
}
