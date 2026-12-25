// tasks/task_monitor.cpp - software watchdog + health report (highest priority).
// Each task calls app::heartbeat(). If one stays silent for WATCHDOG_TIMEOUT_MS,
// the outputs are switched off and the board restarts. Every 30 s it prints
// free heap, I2C errors and each task's unused stack (uxTaskGetStackHighWaterMark).
#include <Arduino.h>
#include "../app/app.h"
#include "../app/timing.h"
#include "../config.h"
#include "../drivers/i2c_bus.h"
#include "../hal/actuators.h"

void taskMonitor(void*) {
  app::monitorCore = (int8_t)xPortGetCoreID();
  uint32_t lastReport = 0, lastTiming = millis();
  for (;;) {
    uint32_t now = millis();
    for (int i = 0; i < app::T_COUNT; i++) {
      app::TaskId id = (app::TaskId)i;
      if (now - app::lastBeat(id) > WATCHDOG_TIMEOUT_MS) {
        Serial.printf("[monitor] task '%s' stuck for %lu ms -> outputs OFF, restarting\n", app::taskName(id),
                      (unsigned long)(now - app::lastBeat(id)));
        actuators::allOff();                  // safe state first (I2C relay keeps its state across a reset)
        delay(200);
        ESP.restart();
      }
    }
    if (now - lastReport > 30000) {
      lastReport = now;
      Serial.printf("[monitor] heap=%lu i2c_errors=%lu relay=%s relay_errors=%lu stack free:",
                    (unsigned long)ESP.getFreeHeap(), (unsigned long)i2c::errorCount(),
                    actuators::healthy() ? "ok" : "ERROR", (unsigned long)actuators::errorCount());
      for (int i = 0; i < app::T_COUNT; i++)
        Serial.printf(" %s=%u", app::taskName((app::TaskId)i), (unsigned)uxTaskGetStackHighWaterMark(app::hTask[i]));
      Serial.println("");
      Serial.printf("[cores] sensor=%d control=%d comms=%d display=%d monitor=%d (pinned=%d)\n", app::coreOf[0],
                    app::coreOf[1], app::coreOf[3], app::coreOf[2], app::monitorCore, PIN_TASKS_TO_CORES);
    }
    if (now - lastTiming >= TIMING_REPORT_MS) { lastTiming = now; timing::report(); }
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}
