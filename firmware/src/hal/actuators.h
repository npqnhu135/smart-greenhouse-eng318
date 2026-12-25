// hal/actuators.h - the two outputs: pump and fan.
//
// Default (USE_I2C_RELAY 1): OhStem 4-channel relay on the I2C bus,
//   pump = RELAY_CH_PUMP (4), fan = RELAY_CH_FAN (3), as in the OhStem wiring guide.
// Fallback (USE_I2C_RELAY 0): two GPIO relay pins (PIN_PUMP, PIN_FAN).
// The tasks only call apply(); they do not know which backend is used.
#pragma once
#include "../core/types.h"

namespace actuators {
void begin();                    // find the relay, everything OFF (safe state)
void apply(const Outputs& out);  // writes only on change + a periodic refresh
void allOff();                   // emergency stop: always writes, even if the state looks unchanged
bool healthy();                  // false if the relay is missing or the last write failed
uint32_t errorCount();
}
