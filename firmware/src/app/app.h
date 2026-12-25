// =====================================================================
//  app/app.h - how the tasks talk to each other (elements E05, E06, E07).
//
//   sensor task --qReading (mailbox, latest only)--> control task
//   comms task  --qCommand (FIFO, 8)-------------->  control task
//   comms task  --qSimCmd  (FIFO, 4)-------------->  sensor task
//   control task --notify--> comms task (state changed: publish an event now)
//   everyone reads the shared Snapshot through app::snapshot() (mutex inside)
//   every task calls app::heartbeat() -> monitor task (software watchdog)
//   sample timer --semSample (BINARY semaphore)--> sensor task   (element E02)
//
//   Mutex vs binary semaphore, both used here:
//     mutex  (mtxState, i2c lock) = protects SHARED DATA, taken and given by the same task
//     binary (semSample)          = SIGNALS AN EVENT: the timer gives it, the sensor task takes it
// =====================================================================
#pragma once
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include "../core/types.h"

namespace app {

enum TaskId : uint8_t { T_SENSOR, T_CONTROL, T_DISPLAY, T_COMMS, T_COUNT };

extern QueueHandle_t qReading;
extern QueueHandle_t qCommand;
extern QueueHandle_t qSimCmd;
extern TaskHandle_t hComms;
extern TaskHandle_t hTask[T_COUNT];
extern SemaphoreHandle_t semSample;            // binary: "time to take a sample"
extern volatile int8_t coreOf[T_COUNT];        // which CPU core each task runs on (A02)
extern volatile int8_t monitorCore;

void init();                                    // create queues + mutex

Snapshot snapshot();                            // a consistent copy
template <class F> void update(F f);            // modify under the mutex

void heartbeat(TaskId id);
void noteCore(TaskId id);                       // call at task start
uint32_t lastBeat(TaskId id);
const char* taskName(TaskId id);

// --- implementation detail for update() ---
void lockState();
void unlockState();
Snapshot& stateRef();
template <class F> void update(F f) { lockState(); f(stateRef()); unlockState(); }

}  // namespace app

// Task entry points (tasks/*.cpp)
void taskSensor(void*);
void taskControl(void*);
void taskDisplay(void*);
void taskComms(void*);
void taskMonitor(void*);
