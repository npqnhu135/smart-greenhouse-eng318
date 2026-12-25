// =====================================================================
//  drivers/relay4ch.h - OhStem 4-channel I2C relay (Seeed-compatible protocol).
//
//  Why not use Seeed's Multi_Channel_Relay library directly?
//    1. Its begin() calls Wire.begin() with no pins, which re-initialises the bus
//       on the ESP32's default pins instead of the YoloUNO's SDA/SCL.
//    2. It talks to Wire directly, bypassing the bus mutex, so a relay write
//       could collide with the LCD or DHT20 running in another task.
//    3. getChannelState() only returns a variable in RAM: it never asks the module.
//  This driver sends exactly the same bytes (see core/codecs.h) but goes through
//  i2c_bus, retries failed writes and can find the module at 0x11 or 0x12.
//
//  IMPORTANT: the relay board has its own microcontroller. When the ESP32 resets,
//  the relays KEEP their last state, so begin() always switches everything OFF.
// =====================================================================
#pragma once
#include <stdint.h>

class Relay4ch {
 public:
  explicit Relay4ch(uint8_t preferredAddr) : preferred_(preferredAddr) {}

  bool begin();                       // find the module, read its firmware version, all channels OFF
  bool write(uint8_t mask);           // bit0 = channel 1 ... bit3 = channel 4; retries 3 times
  bool setChannel(int channel, bool on);   // convenience for tests: changes one channel
  bool allOff() { return write(0); }

  bool present() const { return present_; }
  uint8_t address() const { return addr_; }
  uint8_t mask() const { return mask_; }   // last mask the module ACKed
  int firmware() const { return fw_; }     // -1 if it could not be read

 private:
  bool tryAddress(uint8_t a);
  uint8_t preferred_;
  uint8_t addr_ = 0;
  uint8_t mask_ = 0;
  int fw_ = -1;
  bool present_ = false;
};
