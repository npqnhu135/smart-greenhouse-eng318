// =====================================================================
//  core/types.h - data types shared by every layer.
//  Plain C++ (no Arduino, no FreeRTOS) so the core can be unit-tested on a PC.
// =====================================================================
#pragma once
#include <stdint.h>

// One sample of the three inputs in scope: soil moisture, air temperature, air humidity.
struct Reading {
  float temp = 0;      // deg C   (DHT20 over I2C)
  float hum = 0;       // % RH    (DHT20 over I2C)
  float soil = 0;      // %       (capacitive probe -> ADS1115 ADC over I2C)
  bool tempOk = false;
  bool humOk = false;
  bool soilOk = false;
  uint32_t ms = 0;     // time of the sample
};
inline bool readingValid(const Reading& r) { return r.tempOk && r.humOk && r.soilOk; }

// What the decision layer advises (rules in phase 1, TinyML in phase 2).
struct Advice {
  bool needWater = false;
  bool needAir = false;     // too hot or too humid -> run the fan
};

// The two outputs in scope (I2C relay: pump = channel 4, fan = channel 3, see config.h).
struct Outputs {
  bool pump = false;
  bool fan = false;
};

enum class SysMode : uint8_t { AUTO, MANUAL, FAULT };
enum class Irrigation : uint8_t { IDLE, WATERING, SOAKING };
enum class Climate : uint8_t { FAN_OFF, FAN_ON };

// Commands from the dashboard (via MQTT). SIM_* only act in simulation mode.
enum class Command : uint8_t {
  NONE, AUTO, MANUAL, PUMP_ON, PUMP_OFF, FAN_ON, FAN_OFF,
  SIM_DRY, SIM_HOT, SIM_HUMID, SIM_FAULT, SIM_RESET
};

// Everything the display and the MQTT task need, copied under a mutex.
struct Snapshot {
  Reading reading;
  Advice advice;
  Outputs out;
  SysMode mode = SysMode::AUTO;
  Irrigation irrigation = Irrigation::IDLE;
  Climate climate = Climate::FAN_OFF;
  uint32_t waterings = 0;
  uint32_t sensorErrors = 0;
  bool simulated = true;
  bool relayOk = true;      // the I2C relay module answered the last write
  bool wifi = false;
  bool mqtt = false;
  const char* decider = "rules";
};

const char* modeName(SysMode m);
const char* irrigationName(Irrigation s);
const char* climateName(Climate s);
Command parseCommand(const char* text);     // "pump_on" -> Command::PUMP_ON, unknown -> NONE
