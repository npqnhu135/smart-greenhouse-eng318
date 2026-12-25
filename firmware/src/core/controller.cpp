#include "controller.h"

void Controller::setOutputs(bool pump, bool fan) {
  if (pump != out_.pump || fan != out_.fan) changed_ = true;
  out_.pump = pump;
  out_.fan = fan;
  cli_ = fan ? Climate::FAN_ON : Climate::FAN_OFF;
}

void Controller::setIrrigation(Irrigation s, uint32_t now) {
  if (s == Irrigation::WATERING && irr_ != Irrigation::WATERING) waterings_++;
  if (s != irr_) changed_ = true;
  irr_ = s;
  irrSince_ = now;
  setOutputs(s == Irrigation::WATERING, out_.fan);
}

void Controller::setMode(SysMode m, uint32_t now) {
  if (m == mode_) return;
  if (m == SysMode::FAULT) beforeFault_ = mode_;
  mode_ = m;
  changed_ = true;
  // Every mode change starts from a safe state: both outputs off, irrigation idle.
  irr_ = Irrigation::IDLE;
  irrSince_ = now;
  setOutputs(false, false);
}

void Controller::onReading(const Reading& r, const Advice& a, uint32_t now) {
  if (!readingValid(r)) {
    errors_++;
    if (++badInRow_ >= cfg_.failLimit) setMode(SysMode::FAULT, now);
    return;
  }
  badInRow_ = 0;
  if (mode_ == SysMode::FAULT) setMode(beforeFault_, now);
  if (mode_ != SysMode::AUTO) return;

  // Irrigation: start a pulse only from IDLE, never while soaking.
  if (irr_ == Irrigation::IDLE && a.needWater) setIrrigation(Irrigation::WATERING, now);
  // Climate: the fan simply follows the advice (the decider has the hysteresis).
  setOutputs(out_.pump, a.needAir);
}

void Controller::onCommand(Command c, uint32_t now) {
  switch (c) {
    case Command::AUTO:   if (mode_ != SysMode::FAULT) setMode(SysMode::AUTO, now); return;
    case Command::MANUAL: if (mode_ != SysMode::FAULT) setMode(SysMode::MANUAL, now); return;
    default: break;
  }
  if (mode_ != SysMode::MANUAL) return;           // device commands only in MANUAL
  switch (c) {
    case Command::PUMP_ON:  if (!out_.pump) manualPumpSince_ = now; setOutputs(true, out_.fan); break;
    case Command::PUMP_OFF: setOutputs(false, out_.fan); break;
    case Command::FAN_ON:   setOutputs(out_.pump, true); break;
    case Command::FAN_OFF:  setOutputs(out_.pump, false); break;
    default: break;
  }
}

void Controller::tick(uint32_t now) {
  if (mode_ == SysMode::AUTO) {
    if (irr_ == Irrigation::WATERING && now - irrSince_ >= cfg_.waterMs) setIrrigation(Irrigation::SOAKING, now);
    else if (irr_ == Irrigation::SOAKING && now - irrSince_ >= cfg_.soakMs) setIrrigation(Irrigation::IDLE, now);
  } else if (mode_ == SysMode::MANUAL) {
    if (out_.pump && now - manualPumpSince_ >= cfg_.manualPumpMaxMs) setOutputs(false, out_.fan);   // safety
  }
}
