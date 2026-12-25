// tasks/task_display.cpp - LCD1602 on the shared I2C bus, lowest priority.
//   line 1: "T27.4 H61 S44%"     line 2: "AUTO  IDLE  F0"
//   line 1 becomes "RELAY I2C ERROR" / "SENSOR FAULT" when something is wrong
#include <Arduino.h>
#include "../app/app.h"
#include "../config.h"
#include "../drivers/i2c_bus.h"
#include "../drivers/lcd1602.h"

void taskDisplay(void*) {
  app::noteCore(app::T_DISPLAY);
  // The LCD backpack address depends on the module (0x27, 0x3F, OhStem boards often 0x21).
  const uint8_t candidates[] = LCD_ADDR_CANDIDATES;
  uint8_t addr = ADDR_LCD;
  for (uint8_t a : candidates) if (i2c::probe(a)) { addr = a; break; }
  LCD1602 lcd(addr);
  bool hasLcd = lcd.begin();
  Serial.printf("[display] LCD at 0x%02X %s\n", addr, hasLcd ? "ok" : "not found (Serial only)");
  if (hasLcd && addr != ADDR_LCD) Serial.printf("[display] tip: set ADDR_LCD to 0x%02X in config.h\n", addr);

  char l1[17], l2[17];
  for (;;) {
    Snapshot s = app::snapshot();
    if (!s.relayOk) snprintf(l1, sizeof l1, "RELAY I2C ERROR");
    else if (s.mode == SysMode::FAULT) snprintf(l1, sizeof l1, "SENSOR FAULT");
    else snprintf(l1, sizeof l1, "T%.1f H%.0f S%.0f%%", s.reading.temp, s.reading.hum, s.reading.soil);
    snprintf(l2, sizeof l2, "%-6s%-6sF%d%s", modeName(s.mode),
             s.irrigation == Irrigation::WATERING ? "WATER" : irrigationName(s.irrigation),
             s.out.fan ? 1 : 0, s.simulated ? " S" : "");
    if (hasLcd) { lcd.printLine(0, l1); lcd.printLine(1, l2); }
    app::heartbeat(app::T_DISPLAY);
    vTaskDelay(pdMS_TO_TICKS(DISPLAY_PERIOD_MS));
  }
}
