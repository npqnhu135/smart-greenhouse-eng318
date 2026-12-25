#include "decider.h"

Advice RuleDecider::decide(const Reading& r) {
  Advice a = last_;
  if (r.soilOk) {
    if (r.soil < t_.soilDry) a.needWater = true;
    else if (r.soil >= t_.soilOk) a.needWater = false;
  }
  if (r.tempOk && r.humOk) {
    bool hot = r.temp >= t_.fanOnTemp, humid = r.hum >= t_.fanOnHum;
    bool calm = r.temp <= t_.fanOffTemp && r.hum <= t_.fanOffHum;
    if (hot || humid) a.needAir = true;
    else if (calm) a.needAir = false;
  }
  last_ = a;
  return a;
}

#ifdef ENABLE_TINYML
#include "tinyml.h"
Advice TinyMLDecider::decide(const Reading& r) {
  float probs[3];
  cls_ = tinymlPredict(r.temp, r.hum, r.soil, probs);
  conf_ = probs[cls_];
  Advice a;
  a.needWater = (cls_ == AI_NEED_WATER);
  a.needAir = (cls_ == AI_NEED_AIR);
  return a;
}
#endif
