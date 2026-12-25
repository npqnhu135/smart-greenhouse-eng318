// Host unit tests for the portable core (no ESP32 needed).
//   cd firmware/test/host && make        (or: make tinyml  to include the phase-2 model)
#include <cmath>
#include <cstdio>
#include <cstring>
#include "../../src/core/codecs.h"
#include "../../src/core/controller.h"
#include "../../src/core/decider.h"
#include "../../src/core/greenhouse_sim.h"
#include "../../src/core/types.h"

static int fails = 0, checks = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { fails++; printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static Reading R(float t, float h, float s) { Reading r; r.temp = t; r.hum = h; r.soil = s; r.tempOk = r.humOk = r.soilOk = true; return r; }

static void testRules() {
  printf("rule decider (hysteresis)\n");
  RuleDecider d;
  CHECK(!d.decide(R(26, 60, 80)).needWater);
  CHECK(d.decide(R(26, 60, 59)).needWater);      // below 60 -> water
  CHECK(d.decide(R(26, 60, 70)).needWater);      // still inside the band -> keeps asking
  CHECK(!d.decide(R(26, 60, 76)).needWater);     // above 75 -> clears
  CHECK(d.decide(R(33, 60, 50)).needAir);        // hot
  CHECK(d.decide(R(31, 60, 50)).needAir);        // 31 is inside the band -> fan stays on
  CHECK(!d.decide(R(29, 60, 50)).needAir);       // cool and dry -> off
  CHECK(d.decide(R(26, 88, 50)).needAir);        // humid
}

static void testIrrigation() {
  printf("controller: irrigation cycle\n");
  Controller c;
  Advice water; water.needWater = true;
  c.onReading(R(26, 60, 25), water, 0);
  CHECK(c.irrigation() == Irrigation::WATERING && c.outputs().pump);
  c.tick(4999); CHECK(c.outputs().pump);
  c.tick(5000); CHECK(c.irrigation() == Irrigation::SOAKING && !c.outputs().pump);
  c.onReading(R(26, 60, 25), water, 10000);       // still dry while soaking: must not water
  CHECK(c.irrigation() == Irrigation::SOAKING && !c.outputs().pump);
  c.tick(35000); CHECK(c.irrigation() == Irrigation::IDLE);
  c.onReading(R(26, 60, 25), water, 36000);
  CHECK(c.irrigation() == Irrigation::WATERING);
  CHECK(c.waterings() == 2);
}

static void testFaultAndManual() {
  printf("controller: fault + manual\n");
  Controller c;
  Advice none, air; air.needAir = true;
  c.onReading(R(33, 60, 50), air, 0);
  CHECK(c.outputs().fan && c.climate() == Climate::FAN_ON);
  Reading bad;                                     // all *Ok false
  c.onReading(bad, none, 1000); c.onReading(bad, none, 2000);
  CHECK(c.mode() == SysMode::AUTO);                // 2 bad readings: not yet
  c.onReading(bad, none, 3000);
  CHECK(c.mode() == SysMode::FAULT && !c.outputs().fan && !c.outputs().pump);
  c.onCommand(Command::MANUAL, 3500); CHECK(c.mode() == SysMode::FAULT);   // can't leave FAULT by command
  c.onReading(R(26, 60, 50), none, 4000); CHECK(c.mode() == SysMode::AUTO);

  c.onCommand(Command::PUMP_ON, 5000); CHECK(!c.outputs().pump);          // ignored in AUTO
  c.onCommand(Command::MANUAL, 5000); CHECK(c.mode() == SysMode::MANUAL);
  c.onCommand(Command::PUMP_ON, 6000); CHECK(c.outputs().pump);
  c.tick(6000 + 14999); CHECK(c.outputs().pump);
  c.tick(6000 + 15000); CHECK(!c.outputs().pump);                          // safety timeout
  c.onCommand(Command::FAN_ON, 22000); CHECK(c.outputs().fan);
  c.onCommand(Command::AUTO, 23000); CHECK(c.mode() == SysMode::AUTO && !c.outputs().fan);
}

static void testCodecs() {
  printf("I2C codecs (DHT20, ADS1115) + telemetry\n");
  // Build a DHT20 frame for 25.0 C / 50.0 %RH the way the sensor sends it.
  uint32_t h = 524288, t = 393216;
  uint8_t raw[7] = {0x1C, (uint8_t)(h >> 12), (uint8_t)(h >> 4), (uint8_t)(((h & 0xF) << 4) | (t >> 16)), (uint8_t)(t >> 8), (uint8_t)t, 0};
  raw[6] = dht20Crc8(raw, 6);
  float tc = 0, hp = 0;
  CHECK(dht20Decode(raw, &tc, &hp));
  CHECK(std::fabs(tc - 25.0f) < 0.01f && std::fabs(hp - 50.0f) < 0.01f);
  raw[6] ^= 0x01; CHECK(!dht20Decode(raw, &tc, &hp));     // bad CRC rejected
  raw[6] ^= 0x01; raw[0] |= 0x80; CHECK(!dht20Decode(raw, &tc, &hp));   // busy rejected
  CHECK(dht20Crc8((const uint8_t*)"\x00", 1) == 0xAC);    // known value for poly 0x31 / init 0xFF

  CHECK(std::fabs(ads1115ToVolts(16384) - 2.048f) < 1e-4f);
  CHECK(std::fabs(soilPercentFromVolts(2.6f, 2.6f, 1.2f) - 0) < 1e-3f);
  CHECK(std::fabs(soilPercentFromVolts(1.9f, 2.6f, 1.2f) - 50) < 1e-3f);
  CHECK(soilPercentFromVolts(3.0f, 2.6f, 1.2f) == 0 && soilPercentFromVolts(1.0f, 2.6f, 1.2f) == 100);

  Snapshot s; s.reading = R(27.5f, 61.2f, 44.0f); s.out.pump = true;
  char buf[512];
  int n = formatTelemetry(buf, sizeof buf, s, 123);
  CHECK(n > 0 && n < (int)sizeof buf && buf[0] == '{' && strstr(buf, "\"pump\":1"));
  FILE* f = fopen("telemetry_sample.json", "w"); if (f) { fputs(buf, f); fclose(f); }
  CHECK(parseCommand("pump_on") == Command::PUMP_ON && parseCommand("nope") == Command::NONE);
}

static void testRelayProtocol() {
  printf("I2C relay protocol (Seeed / OhStem 4-channel)\n");
  CHECK(relayChannelBit(1) == 0x01 && relayChannelBit(3) == 0x04 && relayChannelBit(4) == 0x08);
  CHECK(relayChannelBit(0) == 0 && relayChannelBit(9) == 0);            // out of range -> no bit
  Outputs o;
  CHECK(relayMaskFor(o, 4, 3) == 0x00);                                  // everything off
  o.pump = true;
  CHECK(relayMaskFor(o, 4, 3) == 0x08);                                  // pump = channel 4 = bit3
  o.fan = true;
  CHECK(relayMaskFor(o, 4, 3) == 0x0C);                                  // pump + fan
  o.pump = false;
  CHECK(relayMaskFor(o, 4, 3) == 0x04);                                  // fan = channel 3 = bit2
  CHECK(RELAY_CMD_CHANNEL_CTRL == 0x10 && RELAY_CMD_READ_FW == 0x13);    // same bytes as the Seeed library

  Snapshot s; s.relayOk = false;
  char buf[512];
  formatTelemetry(buf, sizeof buf, s, 1);
  CHECK(strstr(buf, "\"relay_ok\":0") != nullptr);
}

static void testClosedLoop() {
  printf("closed loop: simulator + rules + controller, 10 sim hours\n");
  GreenhouseSim sim(10.0f, 7);
  RuleDecider dec;
  Controller ctl;
  float minSoilAfterFirstWater = 100, maxTempFanOff = 0;
  bool watered = false; int fanOnSamples = 0;
  for (int i = 0; i < 7200; i++) {                       // 0.5 s real steps, 1 real hour
    uint32_t now = i * 500;
    sim.step(0.5f, ctl.outputs());
    if (i % 4 == 0) {                                    // sensor task reads every 2 s
      Reading r = sim.read(now);
      ctl.onReading(r, dec.decide(r), now);
      if (watered) minSoilAfterFirstWater = std::fmin(minSoilAfterFirstWater, r.soil);
      if (ctl.outputs().fan) fanOnSamples++; else maxTempFanOff = std::fmax(maxTempFanOff, r.temp);
    }
    ctl.tick(now);
    if (ctl.waterings() > 0) watered = true;
  }
  printf("  waterings=%lu  min soil after first watering=%.1f%%  fan-on samples=%d  max temp with fan off=%.1fC\n",
         (unsigned long)ctl.waterings(), minSoilAfterFirstWater, fanOnSamples, maxTempFanOff);
  CHECK(ctl.waterings() >= 1);
  CHECK(minSoilAfterFirstWater > 20);                    // the plant never gets very dry
  CHECK(fanOnSamples > 0);                               // the afternoon heat turned the fan on
  CHECK(maxTempFanOff < 32.5f);
}

#ifdef ENABLE_TINYML
#include "../../src/core/tinyml.h"
static void testTinyML() {
  printf("phase 2: TinyML decider\n");
  TinyMLDecider d;
  CHECK(d.decide(R(26, 60, 15)).needWater);
  CHECK(d.decide(R(35, 55, 70)).needAir);
  Advice a = d.decide(R(25, 60, 65));
  CHECK(!a.needWater && !a.needAir);
}
#endif

int main() {
  testRules();
  testIrrigation();
  testFaultAndManual();
  testCodecs();
  testRelayProtocol();
  testClosedLoop();
#ifdef ENABLE_TINYML
  testTinyML();
#endif
  printf("\n%d/%d checks passed\n", checks - fails, checks);
  return fails ? 1 : 0;
}
