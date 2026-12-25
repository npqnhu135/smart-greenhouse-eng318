// =====================================================================
//  drivers/i2c_bus.h - the shared I2C bus (element E09).
//
//  Three devices share the same two wires (SDA/SCL), each with its own address.
//  Several tasks use the bus (sensor task: DHT20 + ADS1115, display task: LCD),
//  so every transfer takes a FreeRTOS mutex first -> no two transfers overlap.
// =====================================================================
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace i2c {

bool begin(int sda, int scl, uint32_t freqHz);
int scan(uint8_t* found, int maxFound);                  // prints and returns every address that ACKs
bool probe(uint8_t addr);                                // is a device answering at addr?

bool write(uint8_t addr, const uint8_t* data, size_t len);
bool read(uint8_t addr, uint8_t* data, size_t len);
bool writeRead(uint8_t addr, const uint8_t* tx, size_t txLen, uint8_t* rx, size_t rxLen);  // register read

// Hold the bus for a multi-step transaction (e.g. an LCD command = several writes).
class Lock {
 public:
  Lock();
  ~Lock();
  bool ok() const { return ok_; }
 private:
  bool ok_;
};

uint32_t errorCount();

}  // namespace i2c
