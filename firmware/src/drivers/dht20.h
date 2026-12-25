// drivers/dht20.h - DHT20 temperature + humidity sensor, I2C address 0x38.
#pragma once
#include <stdint.h>

class DHT20Sensor {
 public:
  explicit DHT20Sensor(uint8_t addr) : addr_(addr) {}
  bool begin();                                  // checks the calibration bit, initialises if needed
  bool read(float* tempC, float* humPct);        // trigger, wait 80 ms, read 7 bytes, check CRC
 private:
  uint8_t addr_;
};
