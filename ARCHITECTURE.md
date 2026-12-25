# Smart Greenhouse v2 — Software Architecture

**Scope (reduced, per instructor):**
- **Inputs:** soil moisture, temperature, humidity.
- **Outputs:** pump, fan, LCD, and the Pi dashboard.
- **Focus:** program structure. Phase 1 is rule-based; phase 2 adds AI.

## 1. System overview

```
             ┌──────────────────────── ESP32-S3 (YoloUNO) ────────────────────────┐
  I2C bus    │                                                                    │   Wi-Fi / MQTT
 ─────────── │  drivers ──► hal ──► tasks ──► core (decider + state machines)     │ ◄──────────────► Raspberry Pi
 DHT20 0x38  │                                                                    │   or USB serial    ├─ Mosquitto broker
 relay  0x11 │◄── CH4 pump, CH3 fan ◄── hal/actuators (drivers/relay4ch)           │                    ├─ gateway (5 threads)
 LCD1602 0x27│   soil probe ──► A0 (ESP32 ADC1)                                    │                    ├─ SQLite
             │                                                                    │                    ├─ Flask dashboard
             └────────────────────────────────────────────────────────────────────┘                    └─ own I2C bus: DHT20 0x38 (outside air)
```

There are two I2C masters, each with its own bus:

| Master | Bus pins | Devices on the bus |
|---|---|---|
| **ESP32** | GPIO11 / GPIO12 | DHT20 (temperature + humidity, inside), 4-channel relay (pump CH4, fan CH3), LCD1602. Soil probe on A0 (or an ADS1115 at 0x48 if `SOIL_ON_ADS1115`) |
| **Raspberry Pi** | GPIO2 / GPIO3 | DHT20 (outside air, used as a reference) |

The two controllers exchange data over MQTT (Wi-Fi) or a USB serial cable. Both links carry the same JSON messages.

## 2. Firmware layers (`firmware/src/`)

| Layer | Folder | Knows about hardware? | Tested on a PC? |
|---|---|---|---|
| **core** | `core/` (`types`, `decider`, `controller`, `greenhouse_sim`, `codecs`, `tinyml`) | No (pure C++) | Yes, `test/host` (45 checks) |
| **drivers** | `drivers/` (`i2c_bus`, `dht20`, `relay4ch`, `lcd1602`, `ads1115`) | Yes (I2C bytes) | Decoding yes, the bus itself no |
| **hal** | `hal/` (`sensor_source`, `actuators`) | Hides it | Simulation backend yes |
| **app** | `app/` (queues, mutex, shared snapshot, heartbeats) | No | Yes, `test/pc_sim` |
| **tasks** | `tasks/` (5 FreeRTOS tasks) | Through the hal | Yes, `test/pc_sim` |

**Rule:** a layer only calls the layer below it. Because of this, swapping the simulated sensors for the real I2C sensors (`pio run -e sim` → `-e hw`) and swapping rules for AI (`-e hw` → `-e hw_ai`) does not change any task code.

## 3. Tasks and how they communicate

| Task | Priority | Kind | Job |
|---|---|---|---|
| `monitor` | 5 | periodic 1 s | Software watchdog. If a task stops sending heartbeats for 10 s → outputs off + restart. Also prints stack and heap usage. |
| `control` | 4 | event-driven | Decider + state machines, then drives the relays. |
| `sensor` | 3 | periodic 2 s (`vTaskDelayUntil`) | Reads the 3 inputs through the hal. |
| `comms` | 2 | event + 100 ms | MQTT: publish telemetry and events, receive commands. |
| `display` | 1 | periodic 1 s | LCD on the shared I2C bus. |

```
sensor ──qReading (length 1, xQueueOverwrite = mailbox)──► control ──notify──► comms ──MQTT──► Pi
comms  ──qCommand (FIFO 8)─────────────────────────────────► control
comms  ──qSimCmd  (FIFO 4, demo scenarios)─────────────────► sensor
all tasks ──app::snapshot() / app::update() (mutex)── shared state
sensor + display + control (relay) ──i2c::Lock (recursive mutex)── one I2C bus
all tasks ──app::heartbeat()──► monitor
```

## 4. State machines (`core/controller.cpp`)

```
System mode        AUTO ◄──cmd──► MANUAL
                    │  3 bad readings in a row      ▲
                    ▼                                │ a good reading
                  FAULT (pump + fan forced OFF) ─────┘

Irrigation (AUTO)  IDLE ──needWater──► WATERING (pump, 5 s) ──► SOAKING (30 s, no re-watering) ──► IDLE
Climate (AUTO)     FAN_OFF ◄──needAir (hysteresis: on at 32 °C / 85 %, off at 30 °C / 78 %)──► FAN_ON
MANUAL             the dashboard switches pump and fan; the pump turns itself off after 15 s
```

## 5. Decision layer: phase 1 → phase 2

```
Reading ──► Decider::decide() ──► Advice {needWater, needAir} ──► Controller
              ├─ RuleDecider     thresholds + hysteresis          (phase 1, default)
              └─ TinyMLDecider   3→8→3 neural network, 59 weights (phase 2, pio run -e hw_ai)
```

Both deciders give the same kind of output, so the AI is a drop-in replacement.

**Training data:** use the synthetic rules, or real data. For real data, log with phase 1, then click **Download CSV** on the dashboard and run `train_model.py --export`.

**Checks so far:** the AI scored 96 % accuracy on synthetic test data, and the C inference matched Python on 200 of 200 test vectors.

## 6. Raspberry Pi gateway (`pi/gateway/`)

```
link (mqtt | serial | process) ──┐
pi_sensor (I2C, every 5 s) ──────┴─► inbox (Queue) ─► logger ─► SQLite (telemetry, ambient, events)
                                                         │
                                                         └─ new_sample (Semaphore) ─► analytics
web (Flask) reads the shared state under `lock`, sends commands through the active link
```

| Module | Job |
|---|---|
| `links.py` | ESP32 link: MQTT (normal), USB serial (no Wi-Fi), or process (firmware compiled for the PC) |
| `pi_sensor.py` | Pi's I2C sensor via smbus2, with the same CRC and decoding as the firmware. Falls back to simulated data. |
| `workers.py` | Logger + analytics: 1 h stats, temperature 10 min ahead with measured MAE, next watering, pump and fan duty |
| `storage.py` | SQLite (WAL mode, one connection per thread) |
| `web.py` | Dashboard + REST: `/api/latest`, `/api/history`, `/api/events`, `/api/command`, `/api/export.csv` |

## 7. Message format

**Telemetry and event JSON**, sent ESP32 → Pi on `greenhouse/telemetry` every 2 s and on `greenhouse/event` whenever the state changes. Over serial, the same JSON comes as lines starting with `TEL ` / `EVT `.

```json
{"temp":27.03,"hum":65.07,"soil":55.2,"valid":1,"need_water":0,"need_air":0,"decider":"rules",
 "mode":"AUTO","irrigation":"IDLE","climate":"FAN_OFF","pump":0,"fan":0,"waterings":0,
 "sensor_errors":0,"relay_ok":1,"source":"sim","uptime":2}
```

**Online status:** on `greenhouse/online` (retained) the ESP32 publishes `1` when it connects. If it drops off, the broker publishes its Last Will `0`.

**Commands** go Pi → ESP32 on `greenhouse/cmd`, or as a line on serial:
- `auto`, `manual`, `pump_on`, `pump_off`, `fan_on`, `fan_off`
- simulation only: `sim_dry`, `sim_hot`, `sim_humid`, `sim_fault`, `sim_reset`

## 8. Course elements covered

| Element | Where |
|---|---|
| E01 Multitasking (FreeRTOS tasks + priorities) | `main.cpp`, `tasks/` |
| E02 Periodic tasks / timing | `task_sensor` (`vTaskDelayUntil`), `task_monitor` |
| E03 State machines | `core/controller.*` |
| E05 Queues / mailbox | `app/app.*`: `qReading` (overwrite), `qCommand`, `qSimCmd` |
| E06 Mutex / shared resources | `app::update` (state), `i2c::Lock` (bus) |
| E07 Task notification / events | control → comms `xTaskNotifyGive` |
| E09 I2C, multiple devices, two masters | `drivers/`, `pi/gateway/pi_sensor.py` |
| E12 Gateway concurrency (threads, queue, semaphore) | `pi/gateway/shared.py`, `workers.py` |
| E13 Storage + analytics | `storage.py`, `workers.compute` |
| E14 Dashboard / remote control | `web.py`, `templates/index.html` |
| E16 TinyML (phase 2) | `ai/`, `core/tinyml.*`, `TinyMLDecider` |

## 9. Tests (all run without hardware)

| Test | Command | What it proves |
|---|---|---|
| Core unit tests | `cd firmware/test/host && make` (`make tinyml` for phase 2) | Hysteresis, irrigation cycle, fault/manual, DHT20/ADS1115 decoding, a 1-hour closed-loop simulation |
| Firmware on a PC | `cd firmware/test/pc_sim && make run` | The real tasks, queues and mutexes run together. Type commands in the terminal. |
| Pi unit tests | `cd pi && python3 -m unittest discover tests` | Analytics math, I2C decoding matches the C code |
| Whole system, no board | `cd pi && LINK=process python3 run_gateway.py` | Firmware on the PC → gateway → dashboard → commands back |
| Whole system over MQTT | broker + `tools/fake_esp32_mqtt.py` + `run_gateway.py` | Same topics as the real board, including Last Will |
| C model = Python | `cd ai && g++ ... verify_c_model.cpp` | Phase-2 inference is exact |
