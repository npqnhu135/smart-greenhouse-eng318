#include "greenhouse_sim.h"
#include <math.h>

void GreenhouseSim::reset() { temp_ = 27; hum_ = 65; soil_ = 55; clockH_ = 11; failLeft_ = 0; }

float GreenhouseSim::noise() {
  seed_ = seed_ * 1664525u + 1013904223u;                 // LCG: same numbers every run
  return ((seed_ >> 8) & 0xFFFF) / 32767.5f - 1.0f;
}

static float approach(float v, float target, float dt, float tau) { return v + (target - v) * (1 - expf(-dt / tau)); }

void GreenhouseSim::step(float realDt, const Outputs& out) {
  const float dt = realDt * speed_;                      // simulated seconds
  clockH_ = fmodf(clockH_ + dt / 3600.0f, 24.0f);

  // Air temperature follows a day cycle (peak 15:00); the fan pulls it down.
  float dayTemp = 27.0f + 6.0f * sinf((clockH_ - 9.0f) / 24.0f * 2.0f * 3.14159265f);
  float tempTarget = out.fan ? dayTemp - 4.0f : dayTemp;
  temp_ = approach(temp_, tempTarget, dt, out.fan ? 240.0f : 900.0f);

  // Humidity goes down as it gets warmer; watering raises it, the fan lowers it.
  float humTarget = 70.0f - 1.6f * (temp_ - 27.0f) + (out.pump ? 12.0f : 0.0f) - (out.fan ? 10.0f : 0.0f);
  hum_ = approach(hum_, humTarget, dt, 600.0f);

  // Soil dries faster when it is warm; the pump wets it quickly.
  float evap = 0.008f * (1.0f + (temp_ - 25.0f) / 12.0f);   // % per sim second
  soil_ += (out.pump ? 0.6f : 0.0f) * dt - evap * dt;
  if (soil_ < 0) soil_ = 0;
  if (soil_ > 100) soil_ = 100;
  if (hum_ > 100) hum_ = 100;
}

Reading GreenhouseSim::read(uint32_t now) {
  Reading r;
  r.ms = now;
  if (failLeft_ > 0) { failLeft_--; return r; }          // all *Ok flags stay false
  r.temp = temp_ + 0.15f * noise();
  r.hum = hum_ + 0.6f * noise();
  r.soil = soil_ + 0.4f * noise();
  if (r.soil < 0) r.soil = 0;
  if (r.soil > 100) r.soil = 100;
  if (r.hum > 100) r.hum = 100;
  r.tempOk = r.humOk = r.soilOk = true;
  return r;
}
