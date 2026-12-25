#include "timing.h"
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <string.h>
#include "../config.h"

namespace timing {

volatile uint32_t sampleUs = 0, commandUs = 0, missedTicks = 0;

struct Stat { uint32_t n, min, max; uint64_t sum; };
static Stat st[M_COUNT];
static SemaphoreHandle_t mtx;
static const char* names[M_COUNT] = {"sensor_read", "period", "sense_to_act", "cmd_to_act", "control_exec"};

static void clear() { for (auto& x : st) { x.n = 0; x.min = 0xFFFFFFFF; x.max = 0; x.sum = 0; } }

void init() { mtx = xSemaphoreCreateMutex(); clear(); }

void add(Metric m, uint32_t us) {
  if (!mtx || xSemaphoreTake(mtx, pdMS_TO_TICKS(5)) != pdTRUE) return;   // never block a task for stats
  Stat& x = st[m];
  x.n++; x.sum += us;
  if (us < x.min) x.min = us;
  if (us > x.max) x.max = us;
  xSemaphoreGive(mtx);
}

void report() {
  Stat copy[M_COUNT];
  if (xSemaphoreTake(mtx, pdMS_TO_TICKS(50)) != pdTRUE) return;
  memcpy(copy, st, sizeof copy);
  clear();
  xSemaphoreGive(mtx);
  Serial.printf("[timing] last %lu s (ms: min / avg / max, n):\n", (unsigned long)(TIMING_REPORT_MS / 1000));
  for (int i = 0; i < M_COUNT; i++) {
    const Stat& x = copy[i];
    if (!x.n) { Serial.printf("[timing]   %-13s -\n", names[i]); continue; }
    Serial.printf("[timing]   %-13s %8.2f / %8.2f / %8.2f  n=%lu\n", names[i], x.min / 1000.0,
                  (double)x.sum / x.n / 1000.0, x.max / 1000.0, (unsigned long)x.n);
  }
  Serial.printf("[timing]   missed sensor ticks: %lu\n", (unsigned long)missedTicks);
}

}  // namespace timing
