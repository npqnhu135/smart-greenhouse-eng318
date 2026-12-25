#include "actuators.h"
#include <Arduino.h>
#include "../config.h"

#if USE_I2C_RELAY
// ===================== I2C relay backend =====================
#include "../core/codecs.h"
#include "../drivers/i2c_bus.h"
#include "../drivers/relay4ch.h"

static Relay4ch relay(ADDR_RELAY);
static uint8_t lastMask = 0xFF;          // 0xFF = "unknown", forces the next write
static uint32_t lastWrite = 0, lastProbe = 0, lastLog = 0;
static bool lastOk = false;
static uint32_t errors = 0;

static void logRateLimited(const char* msg) {
  uint32_t now = millis();
  if (now - lastLog > 10000 || lastLog == 0) { lastLog = now; Serial.println(msg); }
}

namespace actuators {

void begin() {
  i2c::Lock lock;                        // apply() is called from two tasks (control + monitor)
  lastProbe = millis();
  if (relay.begin()) {
    lastMask = 0; lastOk = true; lastWrite = millis();
    Serial.printf("[relay] 4-channel relay at 0x%02X, firmware %d, all OFF (pump=CH%d fan=CH%d)\n",
                  relay.address(), relay.firmware(), RELAY_CH_PUMP, RELAY_CH_FAN);
  } else {
    lastOk = false;
    Serial.println("[relay] NOT FOUND at 0x11/0x12 - check the Grove cable (I2C1) and the relay's 12V jack");
  }
}

void apply(const Outputs& o) {
  i2c::Lock lock;
  if (!lock.ok()) return;                // bus busy for 200 ms: try again on the next call (100 ms)
  uint32_t now = millis();

  if (!relay.present()) {                // module missing: look for it again every 5 s
    if (now - lastProbe < 5000) return;
    lastProbe = now;
    if (!relay.begin()) { logRateLimited("[relay] still missing"); return; }
    Serial.printf("[relay] found again at 0x%02X\n", relay.address());
    lastMask = 0xFF;
  }

  uint8_t mask = relayMaskFor(o, RELAY_CH_PUMP, RELAY_CH_FAN);
  // Write on change, and re-send the same state every RELAY_REFRESH_MS: if the relay board
  // browned out (pump inrush on the 12V side) it would come back with everything off.
  if (mask == lastMask && now - lastWrite < RELAY_REFRESH_MS) return;

  if (relay.write(mask)) {
    lastMask = mask; lastWrite = now; lastOk = true;
  } else {
    errors++; lastOk = false; lastMask = 0xFF;   // unknown state: retry on the next call
    logRateLimited("[relay] I2C write failed (3 tries)");
    if (errors % 20 == 0) relay.begin();         // many failures in a row: search the bus again
  }
}

void allOff() {
  i2c::Lock lock;
  if (relay.present() && relay.allOff()) { lastMask = 0; lastWrite = millis(); }
}

bool healthy() { return relay.present() && lastOk; }
uint32_t errorCount() { return errors; }

}  // namespace actuators

#else
// ===================== GPIO relay backend (old wiring) =====================
static void drive(int pin, bool on) {
#if RELAY_ACTIVE_LOW
  digitalWrite(pin, on ? LOW : HIGH);
#else
  digitalWrite(pin, on ? HIGH : LOW);
#endif
}

namespace actuators {
void begin() {
  drive(PIN_PUMP, false); drive(PIN_FAN, false);   // set level before enabling the output
  pinMode(PIN_PUMP, OUTPUT);
  pinMode(PIN_FAN, OUTPUT);
}
void apply(const Outputs& o) { drive(PIN_PUMP, o.pump); drive(PIN_FAN, o.fan); }
void allOff() { apply(Outputs()); }
bool healthy() { return true; }
uint32_t errorCount() { return 0; }
}  // namespace actuators
#endif
