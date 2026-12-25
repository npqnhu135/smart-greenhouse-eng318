#include "codecs.h"
#include "types.h"
#include <stdio.h>

uint8_t dht20Crc8(const uint8_t* data, size_t len) {
  uint8_t crc = 0xFF;
  for (size_t i = 0; i < len; i++) {
    crc ^= data[i];
    for (int b = 0; b < 8; b++) crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x31) : (uint8_t)(crc << 1);
  }
  return crc;
}

bool dht20Decode(const uint8_t raw[7], float* tempC, float* humPct) {
  if (raw[0] & 0x80) return false;                         // still measuring
  if (dht20Crc8(raw, 6) != raw[6]) return false;           // corrupted transfer
  uint32_t h = ((uint32_t)raw[1] << 12) | ((uint32_t)raw[2] << 4) | (raw[3] >> 4);
  uint32_t t = (((uint32_t)raw[3] & 0x0F) << 16) | ((uint32_t)raw[4] << 8) | raw[5];
  *humPct = h * 100.0f / 1048576.0f;
  *tempC = t * 200.0f / 1048576.0f - 50.0f;
  return true;
}

float ads1115ToVolts(int16_t raw) { return raw * 4.096f / 32768.0f; }

float soilPercentFromVolts(float v, float vDry, float vWet) {
  float p = (vDry - v) * 100.0f / (vDry - vWet);
  return p < 0 ? 0 : (p > 100 ? 100 : p);
}

uint8_t relayChannelBit(int channel) { return (channel >= 1 && channel <= 8) ? (uint8_t)(1u << (channel - 1)) : 0; }

uint8_t relayMaskFor(const Outputs& out, int chPump, int chFan) {
  uint8_t m = 0;
  if (out.pump) m |= relayChannelBit(chPump);
  if (out.fan) m |= relayChannelBit(chFan);
  return m;
}

int formatTelemetry(char* buf, size_t size, const Snapshot& s, uint32_t uptimeS) {
  const Reading& r = s.reading;
  return snprintf(buf, size,
      "{\"temp\":%.2f,\"hum\":%.2f,\"soil\":%.1f,\"valid\":%d,"
      "\"need_water\":%d,\"need_air\":%d,\"decider\":\"%s\","
      "\"mode\":\"%s\",\"irrigation\":\"%s\",\"climate\":\"%s\","
      "\"pump\":%d,\"fan\":%d,\"waterings\":%lu,\"sensor_errors\":%lu,"
      "\"relay_ok\":%d,\"source\":\"%s\",\"uptime\":%lu}",
      r.temp, r.hum, r.soil, readingValid(r) ? 1 : 0,
      s.advice.needWater ? 1 : 0, s.advice.needAir ? 1 : 0, s.decider,
      modeName(s.mode), irrigationName(s.irrigation), climateName(s.climate),
      s.out.pump ? 1 : 0, s.out.fan ? 1 : 0, (unsigned long)s.waterings, (unsigned long)s.sensorErrors,
      s.relayOk ? 1 : 0, s.simulated ? "sim" : "i2c", (unsigned long)uptimeS);
}
