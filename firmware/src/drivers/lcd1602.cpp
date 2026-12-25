#include "lcd1602.h"
#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "i2c_bus.h"

// PCF8574 pins -> LCD:  P0=RS  P1=RW  P2=EN  P3=backlight  P4..P7=D4..D7
static const uint8_t RS = 0x01, EN = 0x04, BACKLIGHT = 0x08;

void LCD1602::write4(uint8_t nibble) {
  uint8_t b[2] = {(uint8_t)(nibble | EN | BACKLIGHT), (uint8_t)((nibble | BACKLIGHT) & ~EN)};  // pulse EN
  i2c::write(addr_, b, 2);
}
void LCD1602::send(uint8_t v, uint8_t mode) { write4((v & 0xF0) | mode); write4(((v << 4) & 0xF0) | mode); }
void LCD1602::command(uint8_t c) { send(c, 0); }
void LCD1602::data(uint8_t d) { send(d, RS); }

bool LCD1602::begin() {
  if (!i2c::probe(addr_)) return false;
  i2c::Lock lock;                                  // keep the bus for the whole init sequence
  vTaskDelay(pdMS_TO_TICKS(50));
  write4(0x30); vTaskDelay(pdMS_TO_TICKS(5));      // HD44780 "wake up" x3, then 4-bit mode
  write4(0x30); vTaskDelay(pdMS_TO_TICKS(1));
  write4(0x30);
  write4(0x20);
  command(0x28);                                   // 4-bit, 2 lines, 5x8 font
  command(0x0C);                                   // display on, no cursor
  command(0x06);                                   // move right after each char
  command(0x01); vTaskDelay(pdMS_TO_TICKS(2));     // clear
  ok_ = true;
  return true;
}

void LCD1602::printLine(uint8_t row, const char* text) {
  if (!ok_) return;
  i2c::Lock lock;                                  // one line = 17 bus writes, keep them together
  command(0x80 | (row ? 0x40 : 0x00));
  int i = 0;
  for (; i < 16 && text[i]; i++) data((uint8_t)text[i]);
  for (; i < 16; i++) data(' ');
}
