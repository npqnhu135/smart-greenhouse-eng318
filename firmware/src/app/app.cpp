#include "app.h"
#include <Arduino.h>
#include <freertos/semphr.h>

namespace app {

QueueHandle_t qReading, qCommand, qSimCmd;
TaskHandle_t hComms = nullptr;
TaskHandle_t hTask[T_COUNT] = {};
SemaphoreHandle_t semSample = nullptr;
volatile int8_t coreOf[T_COUNT] = {-1, -1, -1, -1};
volatile int8_t monitorCore = -1;

static SemaphoreHandle_t mtxState;
static Snapshot state;
static volatile uint32_t beats[T_COUNT];

void init() {
  qReading = xQueueCreate(1, sizeof(Reading));     // length 1 + xQueueOverwrite = mailbox
  qCommand = xQueueCreate(8, sizeof(Command));
  qSimCmd = xQueueCreate(4, sizeof(Command));
  mtxState = xSemaphoreCreateMutex();
  semSample = xSemaphoreCreateBinary();            // starts EMPTY: first take waits for the timer
  configASSERT(qReading && qCommand && qSimCmd && mtxState && semSample);
  for (int i = 0; i < T_COUNT; i++) beats[i] = millis();
}

void lockState() { xSemaphoreTake(mtxState, portMAX_DELAY); }
void unlockState() { xSemaphoreGive(mtxState); }
Snapshot& stateRef() { return state; }

Snapshot snapshot() {
  lockState();
  Snapshot copy = state;
  unlockState();
  return copy;
}

void heartbeat(TaskId id) { beats[id] = millis(); }
void noteCore(TaskId id) { coreOf[id] = (int8_t)xPortGetCoreID(); }
uint32_t lastBeat(TaskId id) { return beats[id]; }
const char* taskName(TaskId id) {
  static const char* names[T_COUNT] = {"sensor", "control", "display", "comms"};
  return names[id];
}

}  // namespace app
