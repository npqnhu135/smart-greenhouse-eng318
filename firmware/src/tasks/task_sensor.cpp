// tasks/task_sensor.cpp - reads the 3 inputs every 2 s.
//
// Element E02 (binary semaphore): a hardware-backed periodic timer (esp_timer)
// GIVES app::semSample every SENSOR_PERIOD_MS; this task blocks on TAKE.
// The timer callback does no I2C work itself - it only signals, so the slow
// sensor read runs in task context (deferred processing).
// If the timer ever stops, the take times out after 2 periods and the task
// reads anyway (counted as a "missed tick"), so the system never stalls.
#include <Arduino.h>
#include <esp_timer.h>
#include "../app/app.h"
#include "../app/timing.h"
#include "../config.h"
#include "../hal/sensor_source.h"

static void onSampleTimer(void*) { xSemaphoreGive(app::semSample); }   // signal only

static bool startSampleTimer() {
  esp_timer_create_args_t args = {};
  args.callback = &onSampleTimer;
  args.name = "sample";
  esp_timer_handle_t h = nullptr;
  if (esp_timer_create(&args, &h) != ESP_OK) return false;
  return esp_timer_start_periodic(h, (uint64_t)SENSOR_PERIOD_MS * 1000ULL) == ESP_OK;
}

void taskSensor(void*) {
  app::noteCore(app::T_SENSOR);
  SensorSource* src = makeSensorSource();
  bool ok = src->begin();
  app::update([&](Snapshot& s) { s.simulated = src->simulated(); });
  Serial.printf("[sensor] source=%s begin=%s core=%d\n", src->simulated() ? "SIM" : "I2C", ok ? "ok" : "FAILED",
                (int)xPortGetCoreID());
  bool timerOk = startSampleTimer();
  Serial.printf("[sensor] sample timer %s -> binary semaphore every %d ms\n", timerOk ? "started" : "FAILED",
                SENSOR_PERIOD_MS);

  uint32_t lastSampleUs = 0;
  bool first = true;                         // take the first sample at once
  for (;;) {
    if (!first && xSemaphoreTake(app::semSample, pdMS_TO_TICKS(2 * SENSOR_PERIOD_MS)) != pdTRUE)
      timing::missedTicks = timing::missedTicks + 1;                 // timer did not fire: read anyway
    first = false;

    Command c;
    while (xQueueReceive(app::qSimCmd, &c, 0) == pdTRUE) src->simCommand(c);   // demo scenarios

    uint32_t t0 = micros();
    if (lastSampleUs) timing::add(timing::PERIOD, t0 - lastSampleUs);
    lastSampleUs = t0;

    Outputs out = app::snapshot().out;
    Reading r = src->read(millis(), out);
    uint32_t t1 = micros();
    timing::add(timing::SENSOR_READ, t1 - t0);

    timing::sampleUs = t1;
    xQueueOverwrite(app::qReading, &r);      // mailbox: control always gets the newest sample

    app::heartbeat(app::T_SENSOR);
  }
}
