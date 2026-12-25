// =====================================================================
//  app/timing.h - response-time measurement (element E04).
//
//  Each task records how long its work took (microseconds, from micros()).
//  The monitor task prints min / avg / max every TIMING_REPORT_MS and resets.
//
//   sensor_read   : time to read DHT20 + soil over I2C
//   period        : real interval between two sensor samples (target 2000 ms)
//   sense_to_act  : new sample taken -> relays updated by the control task
//   cmd_to_act    : command received (Serial / MQTT) -> relays updated
//   control_exec  : CPU time of one control-loop iteration
// =====================================================================
#pragma once
#include <stdint.h>

namespace timing {

enum Metric : uint8_t { SENSOR_READ, PERIOD, SENSE_TO_ACT, CMD_TO_ACT, CONTROL_EXEC, M_COUNT };

void init();
void add(Metric m, uint32_t us);       // record one measurement
void report();                         // print and reset (called by the monitor task)

// timestamps handed from one task to another
extern volatile uint32_t sampleUs;     // set by sensor when a sample is published
extern volatile uint32_t commandUs;    // set by comms when a command is queued
extern volatile uint32_t missedTicks;  // sensor woke by timeout instead of the timer semaphore

}  // namespace timing
