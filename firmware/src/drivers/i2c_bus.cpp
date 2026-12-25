#include "i2c_bus.h"
#include <Arduino.h>
#include <Wire.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

namespace i2c {

static SemaphoreHandle_t mtx = nullptr;   // recursive: a Lock holder may call write()/read()
static volatile uint32_t errors = 0;

bool begin(int sda, int scl, uint32_t freqHz) {
  mtx = xSemaphoreCreateRecursiveMutex();
  return Wire.begin(sda, scl, freqHz);
}

Lock::Lock() { ok_ = xSemaphoreTakeRecursive(mtx, pdMS_TO_TICKS(200)) == pdTRUE; }
Lock::~Lock() { if (ok_) xSemaphoreGiveRecursive(mtx); }

bool probe(uint8_t addr) {
  Lock l;
  if (!l.ok()) return false;
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

int scan(uint8_t* found, int maxFound) {
  int n = 0;
  Serial.println("[i2c] scanning 0x08..0x77");
  for (uint8_t a = 0x08; a < 0x78; a++) {
    if (probe(a)) {
      Serial.printf("[i2c]   device at 0x%02X\n", a);
      if (n < maxFound) found[n] = a;
      n++;
    }
  }
  if (n == 0) Serial.println("[i2c]   nothing found - check SDA/SCL wiring and 3.3V");
  return n;
}

bool write(uint8_t addr, const uint8_t* data, size_t len) {
  Lock l;
  if (!l.ok()) { errors++; return false; }
  Wire.beginTransmission(addr);
  Wire.write(data, len);
  bool ok = Wire.endTransmission() == 0;
  if (!ok) errors++;
  return ok;
}

bool read(uint8_t addr, uint8_t* data, size_t len) {
  Lock l;
  if (!l.ok()) { errors++; return false; }
  size_t got = Wire.requestFrom(addr, (uint8_t)len);
  for (size_t i = 0; i < got && i < len; i++) data[i] = Wire.read();
  bool ok = got == len;
  if (!ok) errors++;
  return ok;
}

bool writeRead(uint8_t addr, const uint8_t* tx, size_t txLen, uint8_t* rx, size_t rxLen) {
  Lock l;                                       // one lock for both halves
  if (!l.ok()) { errors++; return false; }
  Wire.beginTransmission(addr);
  Wire.write(tx, txLen);
  if (Wire.endTransmission(false) != 0) { errors++; return false; }   // repeated start
  return read(addr, rx, rxLen);
}

uint32_t errorCount() { return errors; }

}  // namespace i2c
