// =====================================================================
//  config.h - every setting the team may need to change, in one place.
// =====================================================================
#pragma once

// ---------- Build mode (set by platformio.ini: -e sim / -e hw) ----------
#if !defined(SENSOR_SOURCE_SIM) && !defined(SENSOR_SOURCE_I2C)
#define SENSOR_SOURCE_SIM
#endif
#ifndef SIM_SPEED
#define SIM_SPEED 10.0f            // simulation: 1 real second = 10 greenhouse seconds
#endif

// ---------- Wi-Fi / MQTT (leave WIFI_SSID empty to run offline: telemetry goes to Serial) ----------
#define WIFI_SSID     ""
#define WIFI_PASS     ""
#define MQTT_HOST     "192.168.1.50"   // Raspberry Pi address
#define MQTT_PORT     1883
#define MQTT_CLIENT   "greenhouse-esp32"
#define TOPIC_TELEMETRY "greenhouse/telemetry"   // every 2 s
#define TOPIC_EVENT     "greenhouse/event"       // on every state change
#define TOPIC_ONLINE    "greenhouse/online"      // retained, Last Will = "0"
#define TOPIC_CMD       "greenhouse/cmd"         // from the dashboard

// ---------- I2C bus (one bus: the 4 Grove I2C ports of the YoloUNO are the same SDA/SCL) ----------
// OhStem wiring guide:  relay -> I2C1, (VEML6040 -> I2C2, not used), LCD -> I2C3, DHT20 -> I2C4
#define PIN_I2C_SDA   11      // YoloUNO SDA/SCL - the boot log prints them; change if your scan finds nothing
#define PIN_I2C_SCL   12
#define I2C_FREQ_HZ   100000
#define ADDR_DHT20    0x38    // temperature + humidity
#define ADDR_RELAY    0x11    // 4-channel relay (Seeed protocol). Driver also tries 0x12.
#define ADDR_LCD      0x21    // preferred LCD1602 address; the display task also tries the list below
#define LCD_ADDR_CANDIDATES {0x27, 0x21, 0x3F, 0x20, 0x22, 0x23, 0x24, 0x25, 0x26, 0x3E}  // never 0x38 (DHT20)
#define ADDR_ADS1115  0x48    // only if SOIL_ON_ADS1115 = 1


// ---------- Soil probe ----------
// OhStem wiring: the capacitive probe goes to the YoloUNO's own analog port A0.
// Set SOIL_ON_ADS1115 to 1 only if you put an ADS1115 ADC module in between.
#define SOIL_ON_ADS1115 0
#define PIN_SOIL_ADC  1       // YoloUNO A0 = GPIO1 = ADC1_CH0 (ADC1 keeps working while Wi-Fi is on)
#define SOIL_SAMPLES  16      // average of N readings per sample
#define SOIL_DEBUG    1       // print the raw probe voltage every 10 s -> use it to calibrate
// Calibration (measure yours with SOIL_DEBUG: probe in air = dry, probe in a glass of water = wet)
#define SOIL_V_DRY    2.01f   // measured 19/12: probe in air ~2.00-2.02 V
#define SOIL_V_WET    0.71f   // measured 19/12: probe in water, settled ~0.71 V

// ---------- Outputs ----------
// OhStem 4-channel I2C relay. Each channel outputs the relay's own 9-24V supply on its +/- terminals,
// so the 12V adapter must be plugged into the relay's jack or nothing will switch.
#define USE_I2C_RELAY   1
#define RELAY_CH_PUMP   4     // bơm thật ở CH4 (đã đổi lại từ 1 sau khi test). OhStem guide: lamp = 2, fan = 3, pump = 4
#define RELAY_CH_FAN    3
#define RELAY_CH_LAMP   2     // reserved (light control is outside the reduced scope)
#define RELAY_REFRESH_MS 5000 // re-send the current state this often (recovers from a relay brown-out)
// Old wiring (USE_I2C_RELAY 0): relays on two GPIO pins
#define PIN_PUMP      7
#define PIN_FAN       8
#define RELAY_ACTIVE_LOW 1    // most relay boards switch on with LOW

// ---------- Timing ----------
#define SENSOR_PERIOD_MS   2000
#define DISPLAY_PERIOD_MS  1000
#define WATCHDOG_TIMEOUT_MS 10000   // a task silent this long -> reboot

// ---------- FreeRTOS: priority (higher = more urgent) and stack (bytes) ----------
#define PRIO_MONITOR  5
#define PRIO_CONTROL  4
#define PRIO_SENSOR   3
#define PRIO_COMMS    2
#define PRIO_DISPLAY  1
#define STACK_SMALL   3072
#define STACK_MEDIUM  4096
#define STACK_LARGE   6144

// ---------- Dual core (bonus A02) ----------
// ESP32-S3 has 2 cores. Core 0 (PRO_CPU) also runs the Wi-Fi / TCP-IP stack, so the
// "system" tasks go there; core 1 (APP_CPU) is kept for the real-time loop
// sensor -> decide -> actuate. The watchdog (monitor) sits on the OTHER core from
// the control loop, so it still runs if control hangs.
// Set PIN_TASKS_TO_CORES 0 to let FreeRTOS place tasks freely (for comparison).
#define PIN_TASKS_TO_CORES 1
#define CORE_RT    1      // sensor, control
#define CORE_SYS   0      // comms (Wi-Fi/MQTT/Serial), display, monitor

// ---------- Timing measurement (element E04) ----------
#define TIMING_REPORT_MS 30000   // print the [timing] report this often
