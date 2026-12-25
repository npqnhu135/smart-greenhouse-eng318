#include "types.h"
#include <string.h>

const char* modeName(SysMode m) {
  switch (m) { case SysMode::AUTO: return "AUTO"; case SysMode::MANUAL: return "MANUAL"; default: return "FAULT"; }
}
const char* irrigationName(Irrigation s) {
  switch (s) { case Irrigation::IDLE: return "IDLE"; case Irrigation::WATERING: return "WATERING"; default: return "SOAKING"; }
}
const char* climateName(Climate s) { return s == Climate::FAN_ON ? "FAN_ON" : "FAN_OFF"; }

Command parseCommand(const char* t) {
  static const struct { const char* text; Command cmd; } table[] = {
    {"auto", Command::AUTO}, {"manual", Command::MANUAL},
    {"pump_on", Command::PUMP_ON}, {"pump_off", Command::PUMP_OFF},
    {"fan_on", Command::FAN_ON}, {"fan_off", Command::FAN_OFF},
    {"sim_dry", Command::SIM_DRY}, {"sim_hot", Command::SIM_HOT}, {"sim_humid", Command::SIM_HUMID},
    {"sim_fault", Command::SIM_FAULT}, {"sim_reset", Command::SIM_RESET},
  };
  for (auto& e : table) if (strcmp(t, e.text) == 0) return e.cmd;
  return Command::NONE;
}
