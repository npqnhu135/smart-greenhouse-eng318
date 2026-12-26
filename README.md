# Smart Greenhouse — ENG 318 final project

ENG 318 Embedded Systems · Fulbright University Vietnam · Instructor: Dr. Lê Trọng Nhân · December 2026
Team: Nguyễn Phan Quỳnh Như · Lê Thị Việt Anh · Nguyễn Anh Thư

**Demo video:** [`docs/smart_greenhouse_demo_EN_v2.mp4`](docs/smart_greenhouse_demo_EN_v2.mp4) (6 min 24 s, narrated). Real-board results are in the [Status](#status) section below.

ENG 318 Embedded Systems · Fulbright University Vietnam · Instructor: Dr. Lê Trọng Nhân · December 2026
Team: Nguyễn Phan Quỳnh Như · Lê Thị Việt Anh · Nguyễn Anh Thư

**Demo video:** [`docs/smart_greenhouse_demo_EN_v2.mp4`](docs/smart_greenhouse_demo_EN_v2.mp4) (6 min 24 s, narrated). Real-board results are in the [Status](#status) section below.

**What it does:** the ESP32-S3 reads **soil moisture, temperature and humidity** over **I2C**, then runs a **pump** and a **fan** through FreeRTOS tasks and state machines. A **Raspberry Pi** logs the data, analyses it, adds its own I2C sensor, and serves a **dashboard** that can also send commands back.

The software runs on **simulated data** first, so the team can build and demo the whole program before the hardware is wired. An **AI decider is phase 2**: you switch it on with a build flag once everything else works.

See **[ARCHITECTURE.md](ARCHITECTURE.md)** for the layers, tasks, state machines, message format, and which course elements each part covers.

```
firmware/        ESP32-S3 (PlatformIO)
  bringup/         i2c_bringup.ino: first hardware test (scan, click relays, DHT20, soil)
  src/core/        pure logic: decider, state machines, simulator, I2C decoding  (unit-tested on PC)
  src/drivers/     I2C bus (mutex) + DHT20, 4-channel relay, LCD1602, ADS1115 (optional)
  src/hal/         SensorSource (SIM | I2C) and actuators
  src/app/         queues, mutex, shared snapshot, heartbeats
  src/tasks/       sensor, control, display, comms, monitor
  test/host/       unit tests          (make)
  test/pc_sim/     run the firmware on your laptop  (make run)
pi/              Raspberry Pi gateway + dashboard (Python)
  gateway/         links, pi_sensor (I2C), workers (logger, analytics), storage, web
  templates/       dashboard
  tools/           fake_esp32_mqtt.py (firmware-on-PC as an MQTT client)
  tests/
ai/              PHASE 2: train_model.py -> firmware/src/core/model_data.h
```

## Quick start — no hardware

You need `g++` (Linux, macOS, or WSL on Windows) and Python 3.

```bash
# 1. logic tests
cd firmware/test/host && make

# 2. the firmware tasks on your laptop; type sim_dry / sim_hot / manual / pump_on ... + Enter
cd ../pc_sim && make run SPEED=30

# 3. the whole system with the dashboard (no broker, no board)
cd ../../../pi && pip install -r requirements.txt
LINK=process PI_I2C_SIM=1 python3 run_gateway.py      # open http://localhost:5000
```

## Step 1 — ESP32 with simulated sensors

1. Open `firmware/` in VS Code with PlatformIO.
2. Run `pio run -e sim -t upload`, then `pio device monitor`.
3. With `WIFI_SSID` left empty in `config.h`, telemetry prints to Serial. On the Pi, `LINK=serial python3 run_gateway.py` reads it over the USB cable.
4. For Wi-Fi: set `WIFI_SSID`, `WIFI_PASS`, and `MQTT_HOST` (the Pi's IP address).

## Step 2 — real hardware (OhStem kit wiring)

**Wiring** (same as the OhStem "Smart Green House" guide). The four Grove I2C ports on the YoloUNO are one bus.

| Part | YoloUNO port | Bus address / pin |
|---|---|---|
| OhStem 4-channel relay (needs its own 12V adapter in the jack) | I2C1 | 0x11 (driver also tries 0x12) |
| LCD 1602 (I2C backpack) | I2C3 | auto-detected: 0x27 / 0x21 / 0x3F ... |
| DHT20 temperature + humidity | I2C4 | 0x38 |
| Capacitive soil probe | A0 | GPIO1 (ADC1, works with Wi-Fi on) |

| Load | Relay channel |
|---|---|
| Pump 12V | CH4 |
| Fan | CH3 |
| Grow light (not used in the reduced scope) | CH2 |

The relay channels output the relay's own 12V on their +/- terminals, so the pump and fan run from the 12V adapter, not from the board.
The relay keeps its state when the ESP32 resets; the firmware switches everything off at boot and again if the watchdog fires.

**Bring-up, in this order:**
1. **Hardware test first:** open `firmware/bringup/i2c_bringup/i2c_bringup.ino` in the Arduino IDE (board *ESP32S3 Dev Module*, *USB CDC On Boot: Enabled*). Type `s` to scan, `c` to click channels 1 to 4, `t` for the DHT20, `m` for the soil voltage.
2. Run `pio run -e hw -t upload`. The boot log names each expected I2C device as OK or MISSING.
3. Calibrate the soil probe: the log prints `[soil] raw=... V` every 10 s. Copy the value in air into `SOIL_V_DRY` and the value in water into `SOIL_V_WET`.
4. If the scan finds nothing, check `PIN_I2C_SDA` / `PIN_I2C_SCL` in `config.h` against the YoloUNO pinout.

An ADS1115 is still supported for the soil probe: set `SOIL_ON_ADS1115 1`. GPIO relays are still supported: set `USE_I2C_RELAY 0`.

**Pi:**
1. Run `sudo apt install mosquitto` and enable I2C in `raspi-config`.
2. Connect a DHT20 to GPIO2/GPIO3, then check that `i2cdetect -y 1` shows 38.
3. Run `python3 run_gateway.py`.

## Step 3 (phase 2) — AI

```bash
cd ai && pip install -r requirements.txt
python3 train_model.py                         # or: --export greenhouse_data.csv  (dashboard download)
cd ../firmware && pio run -e hw_ai -t upload
```

## Demo script (simulation)

Click these dashboard buttons in order:

1. **Dry soil** → watering, then soaking.
2. **Heat wave** → the fan turns on, then off once it cools.
3. **Sensor fault** → FAULT with everything off, then automatic recovery.
4. **MANUAL** → pump on (it stops itself after 15 s).

## Status

### Real hardware (YoloUNO ESP32-S3, 24 Dec 2026, build `hw_ai`)

| Test | Result |
|---|---|
| TinyML on the board (M4) | log shows `"decider":"tinyml"`, `"source":"i2c"` |
| Wet soil (80 %) | AUTO stays IDLE, no watering |
| Dry soil (7 %) | WATERING 5 s → SOAKING 30 s → re-check; soil rose 7 → 16 % after one ~15 ml pulse |
| Manual mode | `fan_on`/`fan_off` switch relay CH3 (LCD F1); manual pump stops itself after 15 s |
| Sampling period (E02, E04) | 1999.98–2000.01 ms, 0 missed ticks |
| Sensor read (DHT20 + soil) | avg 83.5–85.7 ms, max 104.5 ms |
| New sample → relays | max 0.53 ms |
| Command → relay | 94–110 ms (control task polls its command queue every ≤ 100 ms) |
| Dual core (A02) | `[cores] sensor=1 control=1 comms=0 display=0 monitor=0 (pinned=1)` |
| Errors | 0 I²C errors, free heap ≈ 348 KB stable |
| Calibration | probe 2.01 V in air (0 %), 0.71 V in water (100 %); pump ≈ 3.1 ml/s |

### Software and simulation

| Part | Status |
|---|---|
| Core logic | 50 / 50 host tests pass (incl. I2C relay protocol) |
| Firmware tasks | run together on a PC; 45-min run with the Pi: 1,410 samples, no gaps, 18 automatic waterings |
| Pi gateway | 11 / 11 tests; tested end to end over MQTT (incl. Last Will), serial and process links |
| AI | 97.25 % test accuracy; C output matches Python on 200 / 200 test vectors |

**Not yet shown on real hardware:** the Pi receiving telemetry from the real board (M1 — links built and tested, but only recorded with the simulated board), the DHT20-unplug FAULT test, and the real forecast error.

## Team contributions

| Member | Dates | Contribution |
|---|---|---|
| Nguyễn Anh Thư | 13 Dec | First codebase (v1): layered firmware with 5 FreeRTOS tasks, state machines, drivers, simulated sensors, TinyML training, host tests, PC simulation, first Pi gateway and dashboard; first report draft |
| Lê Thị Việt Anh | 16 Dec | Adapted v1 to the OhStem kit: 4-channel I²C relay driver, soil probe on A0, LCD address detection, I²C bring-up sketch, wiring guide; ran the PC simulation |
| Nguyễn Phan Quỳnh Như | 19–25 Dec | Hardware bring-up and fixes, calibration, 60/75 thresholds, TinyML retrain and `hw_ai`; Raspberry Pi setup, dashboard v2, Gemini assistant (A05), 45-min simulation run; firmware v7 (E02, E04, A02); real-board tests, demo video, slides, final report |

## LLM greenhouse assistant (advanced feature A05)

The dashboard has an **assistant card**: ask a question in English or Vietnamese ("Should I water now?").
The Pi sends the question together with a live snapshot (ESP32 telemetry, Pi analytics, recent events, thresholds)
to Google Gemini and shows the answer. The LLM may suggest **one** command (`ACTION:` line); it is only sent to the
ESP32 when the user clicks **Run suggested** (human in the loop). Code: `pi/gateway/assistant.py`, tests: `pi/tests/test_assistant.py`.

```bash
# on the Pi - the key is never committed (pi/.gemini_key is in .gitignore)
echo "YOUR_GEMINI_API_KEY" > ~/greenhouse-v2/pi/.gemini_key
GEMINI_MODEL=gemini-2.5-flash python3 run_gateway.py   # model name: check Google AI Studio
```
Without a key, or with no internet, the assistant answers in **offline mode** (same rules as the firmware), so the demo never breaks.
The dashboard serves Chart.js from `pi/static/vendor/` (MIT licence included), so it also works without internet.

## v7 (24/12): binary semaphore (E02), timing measurement (E04), dual core (A02)

- **E02 – binary semaphore:** `esp_timer` gives `app::semSample` every 2 s; the sensor task blocks on
  `xSemaphoreTake`. Mutexes (`mtxState`, I2C lock) still protect shared data – the binary semaphore only
  signals an event. Fallback: if the timer stops, the take times out and the read is counted as a missed tick.
- **E04 – timing:** every 30 s the monitor prints `[timing]` min / avg / max (ms) for `sensor_read`,
  `period`, `sense_to_act`, `cmd_to_act`, `control_exec`. Note: `cmd_to_act` can reach ~100 ms because the
  control task checks its command queue at least every 100 ms.
- **A02 – dual core:** `xTaskCreatePinnedToCore`. Core 1 = sensor + control (real-time loop);
  core 0 = comms (Wi-Fi/MQTT/Serial), display, monitor (watchdog on the other core from control).
  `[cores]` line in the log shows where each task runs. `PIN_TASKS_TO_CORES 0` in `config.h` turns pinning off
  for a comparison run.
- Build checked for `hw` and `hw_ai` (PlatformIO, ESP32-S3); host tests 50/50; PC simulation runs; TinyML
  retrained (soil threshold 60), C model = Python on 200/200 vectors.
