#include "relay4ch.h"
#include <Arduino.h>
#include "../core/codecs.h"
#include "i2c_bus.h"

bool Relay4ch::tryAddress(uint8_t a) {
  if (!i2c::probe(a)) return false;
  addr_ = a;
  // Firmware version: write the command, STOP, then read one byte (same as the Seeed library;
  // the relay's MCU does not expect a repeated start).
  i2c::Lock lock;
  uint8_t cmd = RELAY_CMD_READ_FW, v = 0xFF;
  fw_ = (i2c::write(a, &cmd, 1) && i2c::read(a, &v, 1)) ? v : -1;
  return true;
}

bool Relay4ch::begin() {
  present_ = false;
  // Try the configured address first, then the two factory defaults.
  const uint8_t candidates[] = {preferred_, 0x11, 0x12};
  for (uint8_t a : candidates) {
    if (tryAddress(a)) { present_ = true; break; }
  }
  if (!present_) return false;
  if (addr_ != preferred_)
    Serial.printf("[relay] found at 0x%02X (config says 0x%02X) - update ADDR_RELAY\n", addr_, preferred_);
  return allOff();              // safe state: relays keep their state across an ESP32 reset
}

bool Relay4ch::write(uint8_t mask) {
  if (!present_) return false;
  uint8_t frame[2] = {RELAY_CMD_CHANNEL_CTRL, mask};
  for (int attempt = 0; attempt < 3; attempt++) {
    if (i2c::write(addr_, frame, sizeof frame)) { mask_ = mask; return true; }
    delay(5);                   // short pause, then retry (noise from the pump motor can corrupt a transfer)
  }
  return false;
}

bool Relay4ch::setChannel(int channel, bool on) {
  uint8_t bit = relayChannelBit(channel);
  if (!bit) return false;
  return write(on ? (mask_ | bit) : (mask_ & ~bit));
}
