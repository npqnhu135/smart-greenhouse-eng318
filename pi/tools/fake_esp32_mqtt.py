#!/usr/bin/env python3
"""
Stand-in for the ESP32 on Wi-Fi: runs the firmware compiled for the PC
(firmware/test/pc_sim/fw_pc) and connects it to the MQTT broker exactly like the
real board does - same topics, same JSON, same Last Will.

    cd ../firmware/test/pc_sim && make SPEED=30     # build once
    python3 tools/fake_esp32_mqtt.py               # then start run_gateway.py

Env: MQTT_HOST, MQTT_PORT, FW (path to fw_pc)
"""
import os
import subprocess
import sys

import paho.mqtt.client as mqtt

HOST = os.environ.get("MQTT_HOST", "localhost")
PORT = int(os.environ.get("MQTT_PORT", "1883"))
FW = os.environ.get("FW", os.path.join(os.path.dirname(__file__), "../../firmware/test/pc_sim/fw_pc"))

proc = subprocess.Popen([FW], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)
client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="greenhouse-esp32")
client.will_set("greenhouse/online", "0", retain=True)


def on_connect(c, u, f, rc, p):
    c.publish("greenhouse/online", "1", retain=True)
    c.subscribe("greenhouse/cmd")
    print("connected to broker, firmware running", file=sys.stderr)


def on_message(c, u, msg):
    proc.stdin.write(msg.payload.decode() + "\n")
    proc.stdin.flush()


client.on_connect, client.on_message = on_connect, on_message
client.connect(HOST, PORT, 30)
client.loop_start()
try:
    for line in proc.stdout:
        if line.startswith("TEL "):
            client.publish("greenhouse/telemetry", line[4:].strip())
        elif line.startswith("EVT "):
            client.publish("greenhouse/event", line[4:].strip())
        else:
            sys.stderr.write(line)
finally:
    proc.kill()
