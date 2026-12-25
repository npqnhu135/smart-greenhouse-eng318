#!/usr/bin/env python3
"""
Smart Greenhouse v2 - Raspberry Pi gateway. Starts 5 threads + the web server:

    link (mqtt|serial) --+
                         +--> inbox --> logger --> SQLite
    pi_sensor (I2C) -----+                 |
                                           +--new_sample--> analytics
    web (Flask, this thread) reads the shared state, sends commands through the link

Run:   python3 run_gateway.py                 then open http://<pi-ip>:5000
       LINK=serial python3 run_gateway.py     ESP32 on USB, no Wi-Fi
       PI_I2C_SIM=1 python3 run_gateway.py    force simulated Pi sensor (laptop)
"""
import logging
import threading

from gateway import config, links, shared, storage
from gateway.pi_sensor import pi_sensor_thread
from gateway.web import app
from gateway.workers import analytics_thread, logger_thread

logging.basicConfig(level=logging.INFO, format="%(asctime)s [%(threadName)s] %(message)s")


def main():
    storage.connect().close()
    for name, fn in [("link", links.start_link()), ("logger", logger_thread),
                     ("analytics", analytics_thread), ("pi_sensor", pi_sensor_thread)]:
        threading.Thread(target=fn, name=name, daemon=True).start()
    logging.info("dashboard on http://0.0.0.0:%d  (link=%s)", config.WEB_PORT, config.LINK)
    try:
        app.run(host="0.0.0.0", port=config.WEB_PORT, threaded=True, use_reloader=False)
    finally:
        shared.stop.set()


if __name__ == "__main__":
    main()
