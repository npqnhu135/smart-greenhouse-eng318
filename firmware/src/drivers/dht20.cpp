#include "dht20.h"
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "../core/codecs.h"
#include "i2c_bus.h"

bool DHT20Sensor::begin() {
  vTaskDelay(pdMS_TO_TICKS(100));                // sensor needs 100 ms after power-up
  uint8_t status = 0;
  const uint8_t getStatus = 0x71;
  if (!i2c::writeRead(addr_, &getStatus, 1, &status, 1)) return false;
  if ((status & 0x18) != 0x18) {                 // not calibrated: send the init command
    const uint8_t init[3] = {0xBE, 0x08, 0x00};
    i2c::write(addr_, init, 3);
    vTaskDelay(pdMS_TO_TICKS(10));
  }
  return true;
}

bool DHT20Sensor::read(float* tempC, float* humPct) {
  const uint8_t trigger[3] = {0xAC, 0x33, 0x00};
  if (!i2c::write(addr_, trigger, 3)) return false;
  vTaskDelay(pdMS_TO_TICKS(80));                 // measurement time; other tasks run meanwhile
  uint8_t raw[7];
  if (!i2c::read(addr_, raw, 7)) return false;
  return dht20Decode(raw, tempC, humPct);
}
