#include "sensor_source.h"
#include <Arduino.h>
#include "../config.h"
#include "../core/codecs.h"

// ---------------- simulation ----------------
Reading SimSensorSource::read(uint32_t now, const Outputs& out) {
  float dt = last_ ? (now - last_) / 1000.0f : 0.0f;
  last_ = now;
  sim_.step(dt, out);              // the model "feels" the pump and fan
  return sim_.read(now);
}

void SimSensorSource::simCommand(Command c) {
  switch (c) {
    case Command::SIM_DRY:   sim_.forceDry(); break;
    case Command::SIM_HOT:   sim_.forceHot(); break;
    case Command::SIM_HUMID: sim_.forceHumid(); break;
    case Command::SIM_FAULT: sim_.failSensors(4); break;   // 4 bad readings -> FAULT, then recovers
    case Command::SIM_RESET: sim_.reset(); break;
    default: break;
  }
}

// ---------------- real sensors ----------------
bool I2CSensorSource::begin() {
  bool dhtOk = dht_.begin();
#if SOIL_ON_ADS1115
  bool soilOk = adc_.begin();
  Serial.printf("[hal] DHT20 %s, ADS1115 %s\n", dhtOk ? "ok" : "MISSING", soilOk ? "ok" : "MISSING");
#else
  analogReadResolution(12);
  float v = 0;
  bool soilOk = readSoilVolts(&v);
  Serial.printf("[hal] DHT20 %s, soil probe on GPIO%d: %.2f V%s\n", dhtOk ? "ok" : "MISSING", PIN_SOIL_ADC, v,
                (v < 0.2f || v > 3.2f) ? "  <- looks unplugged" : "");
#endif
  return dhtOk && soilOk;
}

bool I2CSensorSource::readSoilVolts(float* v) {
#if SOIL_ON_ADS1115
  return adc_.readVolts(v);
#else
  uint32_t sum = 0;
  for (int i = 0; i < SOIL_SAMPLES; i++) sum += analogReadMilliVolts(PIN_SOIL_ADC);   // factory-calibrated mV
  *v = sum / (float)SOIL_SAMPLES / 1000.0f;
  return true;
#endif
}

Reading I2CSensorSource::read(uint32_t now, const Outputs&) {
  Reading r;
  r.ms = now;
  float t, h, v;
  if (dht_.read(&t, &h) && t > -40 && t < 85 && h >= 0 && h <= 100) {   // plausibility check
    r.temp = t; r.hum = h; r.tempOk = r.humOk = true;
  }
  if (readSoilVolts(&v) && v > 0.2f && v < 3.2f) {                       // ~0 V / ~3.3 V = wire off
    float soil = soilPercentFromVolts(v, SOIL_V_DRY, SOIL_V_WET);
    soilFiltered_ = soilFiltered_ < 0 ? soil : 0.7f * soilFiltered_ + 0.3f * soil;
    r.soil = soilFiltered_; r.soilOk = true;
  }
#if SOIL_DEBUG
  if (now - lastSoilLog_ >= 10000) {
    lastSoilLog_ = now;
    Serial.printf("[soil] raw=%.3f V -> %.0f%%  (calibrate: SOIL_V_DRY=%.2f in air, SOIL_V_WET=%.2f in water)\n",
                  v, r.soil, SOIL_V_DRY, SOIL_V_WET);
  }
#endif
  return r;
}

SensorSource* makeSensorSource() {
#ifdef SENSOR_SOURCE_I2C
  static I2CSensorSource src(ADDR_DHT20, ADDR_ADS1115);
#else
  static SimSensorSource src(SIM_SPEED);
#endif
  return &src;
}
