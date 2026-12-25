// =====================================================================
//  hal/sensor_source.h - the Hardware Abstraction Layer for inputs.
//
//  The rest of the program only sees "a SensorSource that gives a Reading".
//  Two implementations, chosen at build time:
//    SimSensorSource - greenhouse model, no hardware        (pio run -e sim)
//    I2CSensorSource - DHT20 on the I2C bus + soil probe    (pio run -e hw)
//                      soil: YoloUNO A0 (default) or an ADS1115 (SOIL_ON_ADS1115 1)
//  Switching from simulation to hardware changes nothing above this layer.
// =====================================================================
#pragma once
#include "../core/greenhouse_sim.h"
#include "../core/types.h"
#include "../drivers/ads1115.h"
#include "../drivers/dht20.h"

class SensorSource {
 public:
  virtual ~SensorSource() {}
  virtual bool begin() = 0;
  virtual Reading read(uint32_t now, const Outputs& out) = 0;   // outputs: only the sim uses them
  virtual void simCommand(Command) {}                            // demo scenarios, sim only
  virtual bool simulated() const = 0;
};

class SimSensorSource : public SensorSource {
 public:
  explicit SimSensorSource(float speed) : sim_(speed, 42) {}
  bool begin() override { return true; }
  Reading read(uint32_t now, const Outputs& out) override;
  void simCommand(Command c) override;
  bool simulated() const override { return true; }
 private:
  GreenhouseSim sim_;
  uint32_t last_ = 0;
};

class I2CSensorSource : public SensorSource {
 public:
  I2CSensorSource(uint8_t dhtAddr, uint8_t adcAddr) : dht_(dhtAddr), adc_(adcAddr) {}
  bool begin() override;
  Reading read(uint32_t now, const Outputs& out) override;
  bool simulated() const override { return false; }
 private:
  bool readSoilVolts(float* v);   // A0 or ADS1115, depending on config.h
  DHT20Sensor dht_;
  ADS1115 adc_;
  uint32_t lastSoilLog_ = 0;
  float soilFiltered_ = -1;     // simple moving average (EMA) against noise
};

SensorSource* makeSensorSource();   // picks the one selected in config.h / platformio.ini
