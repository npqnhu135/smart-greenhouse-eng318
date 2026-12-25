"""
The Pi's own I2C sensor (element E09 on the Pi side).

The Pi is also an I2C master: a second DHT20/AHT20 on the Pi's bus (GPIO2 SDA,
GPIO3 SCL, address 0x38) measures the room OUTSIDE the greenhouse box. The
dashboard compares inside (ESP32) vs outside (Pi), still only temp + humidity.

No sensor / not on a Pi -> a simulated room reading, so the code runs anywhere.
Enable I2C on the Pi first:  sudo raspi-config -> Interface Options -> I2C,
then check with:            i2cdetect -y 1     (should show 38)
"""
import logging
import math
import random
import time

from . import config, shared

log = logging.getLogger("pi_sensor")


def crc8(data: bytes) -> int:
    """DHT20 CRC: polynomial 0x31, init 0xFF (same as the firmware's dht20Crc8)."""
    crc = 0xFF
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = ((crc << 1) ^ 0x31) & 0xFF if crc & 0x80 else (crc << 1) & 0xFF
    return crc


def decode(raw: bytes):
    """7 bytes from the DHT20 -> (temp C, hum %) or None (busy / bad CRC)."""
    if len(raw) != 7 or raw[0] & 0x80 or crc8(raw[:6]) != raw[6]:
        return None
    h = (raw[1] << 12) | (raw[2] << 4) | (raw[3] >> 4)
    t = ((raw[3] & 0x0F) << 16) | (raw[4] << 8) | raw[5]
    return t * 200.0 / 1048576 - 50, h * 100.0 / 1048576


class I2CSensor:
    def __init__(self, bus_no: int, addr: int):
        from smbus2 import SMBus, i2c_msg
        self.bus, self.msg, self.addr = SMBus(bus_no), i2c_msg, addr
        time.sleep(0.1)
        status = self.bus.read_byte_data(self.addr, 0x71)
        if status & 0x18 != 0x18:                             # not calibrated -> init
            self.bus.write_i2c_block_data(self.addr, 0xBE, [0x08, 0x00])
            time.sleep(0.01)

    def read(self):
        self.bus.write_i2c_block_data(self.addr, 0xAC, [0x33, 0x00])   # trigger
        time.sleep(0.08)
        rd = self.msg.read(self.addr, 7)
        self.bus.i2c_rdwr(rd)
        return decode(bytes(list(rd)))


class SimSensor:
    """A room that is a bit cooler and drier than the greenhouse."""
    def read(self):
        hour = (time.time() / 3600) % 24
        temp = 25 + 3 * math.sin((hour - 9) / 24 * 2 * math.pi) + random.uniform(-0.1, 0.1)
        return temp, 58 - 1.2 * (temp - 25) + random.uniform(-0.5, 0.5)


def make_sensor():
    if config.PI_I2C_SIM != "1":
        try:
            s = I2CSensor(config.PI_I2C_BUS, config.PI_I2C_ADDR)
            log.info("Pi I2C sensor found at 0x%02X on bus %d", config.PI_I2C_ADDR, config.PI_I2C_BUS)
            return s, "i2c"
        except Exception as e:
            if config.PI_I2C_SIM == "0":
                raise
            log.info("no Pi I2C sensor (%s) - using simulated ambient data", e.__class__.__name__)
    return SimSensor(), "sim"


def pi_sensor_thread():
    sensor, source = make_sensor()
    while not shared.stop.is_set():
        try:
            r = sensor.read()
        except OSError as e:
            r = None
            log.warning("I2C read failed: %s", e)
        if r:
            data = {"temp": round(r[0], 2), "hum": round(r[1], 2), "source": source}
            shared.post("ambient", data)
            with shared.lock:
                send_raw = shared.link.get("client")
            if send_raw is not None:                         # also share it on MQTT
                import json
                send_raw.publish(config.TOPIC_AMBIENT, json.dumps(data))
        shared.heartbeat("pi_sensor", source)
        shared.stop.wait(config.PI_SENSOR_PERIOD_S)
