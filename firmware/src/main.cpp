// =====================================================================
//  Smart Greenhouse v2 - ESP32-S3 firmware entry point.
//  Inputs: soil moisture, temperature, humidity.  Outputs: pump, fan (I2C relay), LCD.
//  See ARCHITECTURE.md for the layer and task diagrams.
// =====================================================================
#include <Arduino.h>
#include "app/app.h"
#include "app/timing.h"
#include "config.h"
#include "drivers/i2c_bus.h"

// Boot check: name each expected device, so a missing cable is obvious in the log.
static bool has(const uint8_t* f, int n, uint8_t a) { for (int i = 0; i < n; i++) if (f[i] == a) return true; return false; }
static void checkExpectedDevices(const uint8_t* f, int n) {
  Serial.println("[i2c] expected devices:");
  bool relay = has(f, n, ADDR_RELAY) || has(f, n, 0x11) || has(f, n, 0x12);
  Serial.printf("[i2c]   relay 4ch (0x11/0x12) : %s\n", relay ? "OK" : "MISSING  <- pump/fan cannot switch");
  Serial.printf("[i2c]   DHT20 (0x38)          : %s\n", has(f, n, ADDR_DHT20) ? "OK" : "MISSING");
  const uint8_t lcd[] = LCD_ADDR_CANDIDATES;
  bool lcdOk = false;
  for (uint8_t a : lcd) lcdOk |= has(f, n, a);
  Serial.printf("[i2c]   LCD1602 backpack      : %s\n", lcdOk ? "OK" : "MISSING (runs without it)");
#if SOIL_ON_ADS1115
  Serial.printf("[i2c]   ADS1115 (0x48)        : %s\n", has(f, n, ADDR_ADS1115) ? "OK" : "MISSING");
#endif
}

void setup() {
  Serial.begin(115200);
  delay(1500);                                    // time to open the serial monitor
  Serial.println("\n=== Smart Greenhouse v2 ===");
#ifdef SENSOR_SOURCE_I2C
  Serial.println(SOIL_ON_ADS1115 ? "sensor source: DHT20 (I2C) + soil via ADS1115"
                                  : "sensor source: DHT20 (I2C) + soil on A0");
#else
  Serial.println("sensor source: SIMULATION");
#endif
#ifdef ENABLE_TINYML
  Serial.println("decider: TinyML (phase 2)");
#else
  Serial.println("decider: rules (phase 1)");
#endif

  i2c::begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_FREQ_HZ);
  Serial.printf("I2C on SDA=GPIO%d SCL=GPIO%d\n", PIN_I2C_SDA, PIN_I2C_SCL);
  uint8_t found[16];
  int n = i2c::scan(found, 16);                   // shows every device on the bus at boot
  checkExpectedDevices(found, n < 16 ? n : 16);

  app::init();
  timing::init();
  // A02: pin each task to a core (see config.h). With PIN_TASKS_TO_CORES 0 the
  // scheduler may run any task on either core (tskNO_AFFINITY).
#if PIN_TASKS_TO_CORES
  const BaseType_t rt = CORE_RT, sys = CORE_SYS;
#else
  const BaseType_t rt = tskNO_AFFINITY, sys = tskNO_AFFINITY;
#endif
  xTaskCreatePinnedToCore(taskSensor,  "sensor",  STACK_MEDIUM, nullptr, PRIO_SENSOR,  &app::hTask[app::T_SENSOR],  rt);
  xTaskCreatePinnedToCore(taskControl, "control", STACK_MEDIUM, nullptr, PRIO_CONTROL, &app::hTask[app::T_CONTROL], rt);
  xTaskCreatePinnedToCore(taskDisplay, "display", STACK_SMALL,  nullptr, PRIO_DISPLAY, &app::hTask[app::T_DISPLAY], sys);
  xTaskCreatePinnedToCore(taskComms,   "comms",   STACK_LARGE,  nullptr, PRIO_COMMS,   &app::hTask[app::T_COMMS],   sys);
  app::hComms = app::hTask[app::T_COMMS];
  xTaskCreatePinnedToCore(taskMonitor, "monitor", STACK_SMALL,  nullptr, PRIO_MONITOR, nullptr, sys);
  Serial.printf("tasks: sensor+control -> core %d, comms+display+monitor -> core %d (pinned=%d)\n",
                (int)CORE_RT, (int)CORE_SYS, PIN_TASKS_TO_CORES);
}

void loop() { vTaskDelete(nullptr); }            // everything runs in tasks
