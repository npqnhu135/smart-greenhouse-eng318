// =====================================================================
//  core/controller.h - the state machines (element E03).
//
//  System mode:  AUTO <-> MANUAL, any -> FAULT (sensor failed N times) -> back
//  Irrigation:   IDLE -> WATERING (pump, waterMs) -> SOAKING (soakMs) -> IDLE
//  Climate:      FAN_OFF <-> FAN_ON (follows Advice.needAir)
//
//  Pure logic: time is passed in, no Arduino calls, so it is unit-tested on a PC.
// =====================================================================
#pragma once
#include "types.h"

struct ControlConfig {
  uint32_t waterMs = 5000;          // one irrigation pulse
  uint32_t soakMs = 30000;          // wait for water to soak in before deciding again
  uint32_t manualPumpMaxMs = 15000; // safety limit in MANUAL
  uint8_t failLimit = 3;            // consecutive bad readings -> FAULT
};

class Controller {
 public:
  explicit Controller(const ControlConfig& c = ControlConfig()) : cfg_(c) {}

  void onReading(const Reading& r, const Advice& a, uint32_t now);
  void onCommand(Command c, uint32_t now);
  void tick(uint32_t now);                 // call often: handles the timers

  Outputs outputs() const { return out_; }
  SysMode mode() const { return mode_; }
  Irrigation irrigation() const { return irr_; }
  Climate climate() const { return cli_; }
  uint32_t waterings() const { return waterings_; }
  uint32_t sensorErrors() const { return errors_; }
  bool takeChanged() { bool c = changed_; changed_ = false; return c; }   // true once after any change

 private:
  void setMode(SysMode m, uint32_t now);
  void setIrrigation(Irrigation s, uint32_t now);
  void setOutputs(bool pump, bool fan);

  ControlConfig cfg_;
  SysMode mode_ = SysMode::AUTO;
  SysMode beforeFault_ = SysMode::AUTO;
  Irrigation irr_ = Irrigation::IDLE;
  Climate cli_ = Climate::FAN_OFF;
  Outputs out_;
  uint32_t irrSince_ = 0, manualPumpSince_ = 0;
  uint8_t badInRow_ = 0;
  uint32_t errors_ = 0, waterings_ = 0;
  bool changed_ = true;
};
