"""Unit tests for the Pi analytics and the I2C decoder:  python3 -m unittest discover tests"""
import os
import sys
import unittest
from collections import deque

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
from gateway import pi_sensor, workers  # noqa: E402


def sample(t, temp, soil, pump=0):
    return (t, {"temp": temp, "hum": 60, "soil": soil, "valid": 1, "pump": pump, "fan": 0})


class Analytics(unittest.TestCase):
    def test_linreg(self):
        a, b = workers.linreg([0, 1, 2, 3], [1, 3, 5, 7])
        self.assertAlmostEqual(a, 2) ; self.assertAlmostEqual(b, 1)
        self.assertIsNone(workers.linreg([1, 2], [1, 2]))

    def test_trend_and_next_watering(self):
        now = 10_000
        # 6 min of data, every 10 s: temp +0.1 C/min, soil -1 %/min from 70 %
        hist = []
        for i in range(37):
            t = now - 360 + i * 10
            hist.append(sample(t, 25 + 0.1 * (t - now) / 60, 70 - (t - (now - 360)) / 60))   # soil 70 -> 64 %
        res = workers.compute(hist, now, deque(), deque())
        self.assertAlmostEqual(res["temp_trend_per_min"], 0.1, places=2)
        self.assertAlmostEqual(res["temp_pred"], 26.0, places=1)
        self.assertAlmostEqual(res["soil_trend_per_min"], -1.0, places=2)
        self.assertAlmostEqual(res["next_watering_min"], 4.0, places=1)       # 64 % -> 60 % at 1 %/min (SOIL_DRY = 60)

    def test_no_prediction_from_too_little_data(self):
        now = 1000
        hist = [sample(now - 20 + i * 2, 27 + i, 50) for i in range(10)]        # 20 s of a jump
        self.assertNotIn("temp_pred", workers.compute(hist, now, deque(), deque()))

    def test_dry_now(self):
        res = workers.compute([sample(1, 26, 25)], 2, deque(), deque())
        self.assertEqual(res["next_watering_min"], 0)


class DHT20Decoder(unittest.TestCase):
    def test_decode_matches_firmware(self):
        h, t = 524288, 393216                                                  # 50 %RH, 25 C
        raw = bytearray([0x1C, h >> 12 & 0xFF, h >> 4 & 0xFF, ((h & 0xF) << 4) | (t >> 16), t >> 8 & 0xFF, t & 0xFF, 0])
        raw[6] = pi_sensor.crc8(bytes(raw[:6]))
        temp, hum = pi_sensor.decode(bytes(raw))
        self.assertAlmostEqual(temp, 25.0, places=2); self.assertAlmostEqual(hum, 50.0, places=2)
        raw[6] ^= 1
        self.assertIsNone(pi_sensor.decode(bytes(raw)))
        self.assertEqual(pi_sensor.crc8(b"\x00"), 0xAC)                        # same value as the C test


if __name__ == "__main__":
    unittest.main()
