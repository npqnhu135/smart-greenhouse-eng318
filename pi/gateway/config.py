"""All Pi settings. Override any of them with an environment variable of the same name."""
import os

def _env(name, default, cast=str):
    return cast(os.environ.get(name, default))

MQTT_HOST = _env("MQTT_HOST", "localhost")
MQTT_PORT = _env("MQTT_PORT", 1883, int)
WEB_PORT = _env("WEB_PORT", 5000, int)
DB_PATH = _env("DB_PATH", os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "greenhouse.db"))

# ESP32 link: "mqtt" (Wi-Fi, normal), "serial" (USB cable, ESP32 offline mode)
#             or "process" (firmware compiled for the PC - no board needed)
LINK = _env("LINK", "mqtt")
SERIAL_PORT = _env("SERIAL_PORT", "/dev/ttyACM0")
PROCESS_CMD = _env("PROCESS_CMD", "../firmware/test/pc_sim/fw_pc")   # LINK=process

# Pi's own I2C sensor (ambient reference outside the greenhouse box)
PI_I2C_BUS = _env("PI_I2C_BUS", 1, int)          # /dev/i2c-1 = GPIO2 SDA, GPIO3 SCL
PI_I2C_ADDR = _env("PI_I2C_ADDR", 0x38, lambda v: int(str(v), 0))
PI_I2C_SIM = _env("PI_I2C_SIM", "auto")         # auto: simulate if no I2C bus is found
PI_SENSOR_PERIOD_S = 5

TOPIC_TELEMETRY = "greenhouse/telemetry"
TOPIC_EVENT = "greenhouse/event"
TOPIC_ONLINE = "greenhouse/online"
TOPIC_CMD = "greenhouse/cmd"
TOPIC_AMBIENT = "greenhouse/pi/ambient"         # the Pi publishes its own reading too

COMMANDS = {"auto", "manual", "pump_on", "pump_off", "fan_on", "fan_off"}
SIM_COMMANDS = {"sim_dry", "sim_hot", "sim_humid", "sim_fault", "sim_reset"}

SOIL_DRY = 60.0            # same threshold as the firmware RuleDecider (30 -> 60 on 19/12)
SOIL_OK = 75.0             # watering stops above this (RuleDecider hysteresis)
TEMP_HIGH = 32.0
HUM_HIGH = 85.0
TREND_WINDOW_S = 10 * 60   # data used for trend lines
PRED_HORIZON_S = 10 * 60   # predict temperature 10 min ahead
OFFLINE_AFTER_S = 15       # no telemetry for this long -> ESP32 shown offline

# ---------- LLM assistant (advanced feature A05) ----------
# Put the Gemini API key in the environment (GEMINI_API_KEY=...) or in the file pi/.gemini_key
# (one line, never committed - it is in .gitignore). Without a key the assistant runs in offline mode.
def _read_key():
    key = os.environ.get("GEMINI_API_KEY", "").strip()
    path = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), ".gemini_key")
    if not key and os.path.exists(path):
        with open(path) as f:
            key = f.read().strip()
    return key

GEMINI_API_KEY = _read_key()
GEMINI_MODEL = _env("GEMINI_MODEL", "gemini-2.5-flash")   # check the current model names in Google AI Studio
ASSISTANT_TIMEOUT_S = _env("ASSISTANT_TIMEOUT_S", 25, int)
