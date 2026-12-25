// =====================================================================
//  core/decider.h - the decision layer.
//  Phase 1: RuleDecider (thresholds with hysteresis).
//  Phase 2: TinyMLDecider (same interface), enabled with ENABLE_TINYML.
// =====================================================================
#pragma once
#include "types.h"

struct Thresholds {
  float soilDry = 60;      // soil below this -> needWater (19/12: bagged dry soil reads ~53%)
  float soilOk = 75;       // ...and needWater clears above this (hysteresis 15%)
  float fanOnTemp = 32;    // temp at/above this -> needAir
  float fanOffTemp = 30;
  float fanOnHum = 85;     // humidity at/above this -> needAir
  float fanOffHum = 78;
};

class Decider {
 public:
  virtual ~Decider() {}
  virtual Advice decide(const Reading& r) = 0;
  virtual const char* name() const = 0;
};

class RuleDecider : public Decider {
 public:
  explicit RuleDecider(const Thresholds& t = Thresholds()) : t_(t) {}
  Advice decide(const Reading& r) override;
  const char* name() const override { return "rules"; }
 private:
  Thresholds t_;
  Advice last_;            // hysteresis needs the previous advice
};

#ifdef ENABLE_TINYML
class TinyMLDecider : public Decider {
 public:
  Advice decide(const Reading& r) override;
  const char* name() const override { return "tinyml"; }
  float lastConfidence() const { return conf_; }
  uint8_t lastClass() const { return cls_; }
 private:
  float conf_ = 0;
  uint8_t cls_ = 0;
};
#endif
