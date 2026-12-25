// =====================================================================
//  core/codecs.h - byte-level decoding for the I2C devices, kept pure so
//  the protocol math is unit-tested without hardware.
// =====================================================================
#pragma once
#include <stdint.h>
#include <stddef.h>

// ---- DHT20 / AHT20 (I2C 0x38) ----
// Measurement: write {0xAC, 0x33, 0x00}, wait >= 80 ms, read 7 bytes:
//   [0] status (bit7 = busy), [1..5] 20-bit humidity + 20-bit temperature, [6] CRC-8
uint8_t dht20Crc8(const uint8_t* data, size_t len);               // poly 0x31, init 0xFF
bool dht20Decode(const uint8_t raw[7], float* tempC, float* humPct); // false if busy or CRC mismatch

// ---- ADS1115 16-bit ADC (I2C 0x48) ----
// Single-shot AIN0 vs GND, +-4.096 V, 128 SPS, comparator off.
static const uint16_t ADS1115_CONFIG_AIN0 = 0xC383;
float ads1115ToVolts(int16_t raw);                                  // LSB = 4.096 V / 32768
float soilPercentFromVolts(float v, float vDry, float vWet);        // capacitive probe: dry = high voltage

// ---- 4-channel I2C relay (OhStem / Seeed Grove, I2C 0x11 or 0x12) ----
// Same protocol as Seeed's Multi_Channel_Relay library:
//   set channels : write {0x10, mask}   bit0 = channel 1 ... bit3 = channel 4, 1 = ON
//   firmware ver : write {0x13}, then read 1 byte
// The module has no "read channel state" command: the state we know is the last mask we wrote.
static const uint8_t RELAY_CMD_CHANNEL_CTRL = 0x10;
static const uint8_t RELAY_CMD_SAVE_ADDR    = 0x11;
static const uint8_t RELAY_CMD_READ_ADDR    = 0x12;
static const uint8_t RELAY_CMD_READ_FW      = 0x13;
uint8_t relayChannelBit(int channel);                              // 1..8 -> bit, anything else -> 0
struct Outputs;
uint8_t relayMaskFor(const Outputs& out, int chPump, int chFan);   // outputs -> mask for channelCtrl

// ---- JSON telemetry (the MQTT payload) ----
struct Snapshot;
int formatTelemetry(char* buf, size_t size, const Snapshot& s, uint32_t uptimeS);
