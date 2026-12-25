// tasks/task_control.cpp - decision + state machines + outputs.
// Event-driven: wakes on a new reading or a command, and every 100 ms for the timers.
#include <Arduino.h>
#include "../app/app.h"
#include "../app/timing.h"
#include "../config.h"
#include "../core/controller.h"
#include "../core/decider.h"
#include "../hal/actuators.h"

static Decider* makeDecider() {
#ifdef ENABLE_TINYML
  static TinyMLDecider d;      // phase 2
#else
  static RuleDecider d;        // phase 1
#endif
  return &d;
}

void taskControl(void*) {
  app::noteCore(app::T_CONTROL);
  Serial.printf("[control] core=%d\n", (int)xPortGetCoreID());
  actuators::begin();
  Decider* decider = makeDecider();
  Controller ctl;
  Advice advice;
  Reading last;
  bool lastRelayOk = true;

  for (;;) {
    Reading r;
    bool gotReading = xQueueReceive(app::qReading, &r, pdMS_TO_TICKS(100)) == pdTRUE;
    uint32_t tStart = micros();                 // E04: work starts here
    uint32_t sampleUs = timing::sampleUs, commandUs = timing::commandUs;
    uint32_t now = millis();
    if (gotReading) {
      if (readingValid(r)) advice = decider->decide(r);
      ctl.onReading(r, advice, now);
      last = r;
    }
    Command c;
    bool gotCommand = false;
    while (xQueueReceive(app::qCommand, &c, 0) == pdTRUE) { ctl.onCommand(c, now); gotCommand = true; }
    ctl.tick(now);

    Outputs out = ctl.outputs();
    actuators::apply(out);
    uint32_t tDone = micros();                  // relays updated
    if (gotReading) timing::add(timing::SENSE_TO_ACT, tDone - sampleUs);
    if (gotCommand && commandUs) { timing::add(timing::CMD_TO_ACT, tDone - commandUs); timing::commandUs = 0; }
    if (gotReading || gotCommand) timing::add(timing::CONTROL_EXEC, tDone - tStart);

    bool changed = ctl.takeChanged();
    bool relayOk = actuators::healthy();
    if (relayOk != lastRelayOk) { lastRelayOk = relayOk; changed = true; }   // tell the dashboard at once
    app::update([&](Snapshot& s) {
      s.reading = last; s.advice = advice; s.out = out;
      s.mode = ctl.mode(); s.irrigation = ctl.irrigation(); s.climate = ctl.climate();
      s.waterings = ctl.waterings(); s.sensorErrors = ctl.sensorErrors(); s.decider = decider->name();
      s.relayOk = actuators::healthy();
    });
    if (changed) {
      Serial.printf("[control] mode=%s irrigation=%s fan=%s pump=%d\n", modeName(ctl.mode()),
                    irrigationName(ctl.irrigation()), climateName(ctl.climate()), out.pump);
      if (app::hComms) xTaskNotifyGive(app::hComms);   // ask comms to publish an event now
    }
    app::heartbeat(app::T_CONTROL);
  }
}
