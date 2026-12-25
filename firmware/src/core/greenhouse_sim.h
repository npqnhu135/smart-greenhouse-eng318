// =====================================================================
//  core/greenhouse_sim.h - a small model of the greenhouse, used to
//  generate realistic sensor data BEFORE the hardware is ready.
//
//  It is closed-loop: the pump raises soil moisture, the fan cools the air,
//  so the controller can be tested end to end with no sensors at all.
//  `speed` makes time run faster (10 = one real second is 10 sim seconds).
// =====================================================================
#pragma once
#include "types.h"

class GreenhouseSim {
 public:
  explicit GreenhouseSim(float speed = 10.0f, uint32_t seed = 1) : speed_(speed), seed_(seed) { reset(); }

  void reset();
  void step(float realDtSec, const Outputs& out);     // advance the model
  Reading read(uint32_t now);                          // sensor values with a little noise

  // Scenarios for the demo (dashboard buttons in simulation mode).
  void forceDry()   { soil_ = 22; }
  void forceHot()   { temp_ = 35; }
  void forceHumid() { hum_ = 90; }
  void failSensors(uint8_t readings) { failLeft_ = readings; }

  float simClockHours() const { return clockH_; }

 private:
  float noise();                                       // deterministic, -1..1
  float speed_;
  uint32_t seed_;
  float temp_ = 27, hum_ = 65, soil_ = 55, clockH_ = 11;
  uint8_t failLeft_ = 0;
};
