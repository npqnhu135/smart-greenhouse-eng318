// =====================================================================
//  i2c_bringup.ino - FIRST hardware test for the Smart Greenhouse (YoloUNO / ESP32-S3).
//  Arduino IDE: board "ESP32S3 Dev Module", Tools > USB CDC On Boot: Enabled, 115200 baud.
//
//  It checks the I2C bus and lets you click the relay channels by hand, before you
//  flash the full FreeRTOS firmware. Type a command in the Serial Monitor + Enter:
//    s        scan the I2C bus and name the devices it knows
//    1..4     toggle relay channel 1..4   (OhStem guide: 2 = lamp, 3 = fan, 4 = pump)
//    a / o    all channels ON / all OFF
//    c        cycle: each channel ON for 1 s, one after the other
//    v        read the relay firmware version
//    t        read the DHT20 (temperature + humidity)
//    m        read the soil probe on A0 (raw voltage, for calibration)
//
//  The relay protocol is the same as Seeed's Multi_Channel_Relay library:
//    write {0x10, mask}  -> bit0 = CH1 ... bit3 = CH4, 1 = ON
//    write {0x13}, read 1 byte -> firmware version
// =====================================================================
#include <Wire.h>

#define PIN_SDA       11       // YoloUNO SDA / SCL (same 4 Grove I2C ports)
#define PIN_SCL       12
#define PIN_SOIL      1        // YoloUNO A0 = GPIO1
#define ADDR_DHT20    0x38

uint8_t relayAddr = 0;         // found by the scan (0x11 or 0x12)
uint8_t relayMask = 0;

bool ack(uint8_t a) { Wire.beginTransmission(a); return Wire.endTransmission() == 0; }

const char* nameOf(uint8_t a) {
  if (a == 0x11 || a == 0x12) return "4-channel relay";
  if (a == 0x38) return "DHT20 temperature/humidity";
  if (a == 0x10) return "VEML6040 light sensor";
  if (a == 0x48) return "ADS1115 ADC";
  if ((a >= 0x20 && a <= 0x27) || (a >= 0x39 && a <= 0x3F)) return "LCD1602 backpack (PCF8574)";
  return "?";
}

void scan() {
  Serial.printf("Scanning I2C on SDA=%d SCL=%d ...\n", PIN_SDA, PIN_SCL);
  int n = 0;
  for (uint8_t a = 0x08; a < 0x78; a++) {
    if (!ack(a)) continue;
    Serial.printf("  0x%02X  %s\n", a, nameOf(a));
    if ((a == 0x11 || a == 0x12) && !relayAddr) relayAddr = a;
    n++;
  }
  if (!n) Serial.println("  nothing - check the Grove cables, 3.3V and the SDA/SCL pins above");
  Serial.printf("Relay: %s\n", relayAddr ? "found" : "NOT FOUND (pump/fan cannot work)");
}

bool relayWrite(uint8_t mask) {
  if (!relayAddr) { Serial.println("no relay - run 's' first"); return false; }
  Wire.beginTransmission(relayAddr);
  Wire.write(0x10);
  Wire.write(mask);
  bool ok = Wire.endTransmission() == 0;
  if (ok) relayMask = mask;
  Serial.printf("relay 0x%02X <- mask 0x%02X : %s   [CH1=%d CH2=%d CH3=%d CH4=%d]\n", relayAddr, mask,
                ok ? "OK" : "NO ACK", mask & 1, (mask >> 1) & 1, (mask >> 2) & 1, (mask >> 3) & 1);
  return ok;
}

void relayVersion() {
  if (!relayAddr) { Serial.println("no relay - run 's' first"); return; }
  Wire.beginTransmission(relayAddr);
  Wire.write(0x13);
  Wire.endTransmission();
  if (Wire.requestFrom(relayAddr, (uint8_t)1) == 1) Serial.printf("relay firmware: 0x%02X\n", Wire.read());
  else Serial.println("relay firmware: no answer");
}

void readDht20() {
  const uint8_t cmd[3] = {0xAC, 0x33, 0x00};
  Wire.beginTransmission(ADDR_DHT20);
  Wire.write(cmd, 3);
  if (Wire.endTransmission() != 0) { Serial.println("DHT20: no ACK"); return; }
  delay(90);
  uint8_t b[7] = {0};
  if (Wire.requestFrom((uint8_t)ADDR_DHT20, (uint8_t)7) != 7) { Serial.println("DHT20: short read"); return; }
  for (int i = 0; i < 7; i++) b[i] = Wire.read();
  uint32_t h = ((uint32_t)b[1] << 12) | ((uint32_t)b[2] << 4) | (b[3] >> 4);
  uint32_t t = (((uint32_t)b[3] & 0x0F) << 16) | ((uint32_t)b[4] << 8) | b[5];
  Serial.printf("DHT20: %.1f C, %.0f %%RH\n", t * 200.0f / 1048576.0f - 50.0f, h * 100.0f / 1048576.0f);
}

void readSoil() {
  uint32_t mv = 0;
  for (int i = 0; i < 16; i++) mv += analogReadMilliVolts(PIN_SOIL);
  Serial.printf("soil probe: %.3f V  (write this down in air -> SOIL_V_DRY, in water -> SOIL_V_WET)\n", mv / 16000.0f);
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println("\n=== Smart Greenhouse - I2C bring-up ===");
  Wire.begin(PIN_SDA, PIN_SCL, 100000);
  scan();
  if (relayAddr) relayWrite(0);            // the relay keeps its old state across an ESP32 reset
  Serial.println("commands: s 1 2 3 4 a o c v t m");
}

void loop() {
  if (!Serial.available()) return;
  char c = Serial.read();
  switch (c) {
    case 's': relayAddr = 0; scan(); break;
    case '1': case '2': case '3': case '4': relayWrite(relayMask ^ (1 << (c - '1'))); break;
    case 'a': relayWrite(0x0F); break;
    case 'o': relayWrite(0x00); break;
    case 'c':
      for (int ch = 0; ch < 4; ch++) { relayWrite(1 << ch); delay(1000); }
      relayWrite(0);
      break;
    case 'v': relayVersion(); break;
    case 't': readDht20(); break;
    case 'm': readSoil(); break;
    default: break;                       // ignore Enter / spaces
  }
}
