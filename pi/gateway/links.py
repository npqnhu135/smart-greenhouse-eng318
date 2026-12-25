"""
Link to the ESP32. Both links put messages in shared.inbox and register a send()
function for commands, so nothing else in the gateway knows which one is used.

  MqttLink   - normal: ESP32 on Wi-Fi, Mosquitto broker on the Pi    (LINK=mqtt)
  SerialLink - ESP32 in offline mode on a USB cable, lines "TEL {...}" (LINK=serial)
  ProcessLink - the firmware built for the PC (firmware/test/pc_sim/fw_pc)  (LINK=process)
                same text protocol as serial: test the whole system with no board at all
"""
import json
import logging
import time

from . import config, shared

log = logging.getLogger("link")


def _handle_line(kind: str, payload: str):
    try:
        shared.post(kind, json.loads(payload))
    except json.JSONDecodeError:
        log.warning("bad JSON: %s", payload[:80])


def mqtt_link():
    import paho.mqtt.client as mqtt

    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="greenhouse-pi")

    def on_connect(c, userdata, flags, rc, props):
        c.subscribe([(config.TOPIC_TELEMETRY, 0), (config.TOPIC_EVENT, 0), (config.TOPIC_ONLINE, 0)])
        with shared.lock:
            shared.link["connected"] = True
        log.info("MQTT connected to %s:%d", config.MQTT_HOST, config.MQTT_PORT)

    def on_disconnect(c, userdata, flags, rc, props):
        with shared.lock:
            shared.link["connected"] = False
        log.warning("MQTT disconnected (%s), retrying", rc)

    def on_message(c, userdata, msg):
        text = msg.payload.decode(errors="replace")
        if msg.topic == config.TOPIC_ONLINE:
            shared.post("online", {"online": text.strip() == "1"})
        else:
            _handle_line("event" if msg.topic == config.TOPIC_EVENT else "telemetry", text)
        shared.heartbeat("link", "mqtt receiving")

    def send(cmd: str) -> bool:
        return client.publish(config.TOPIC_CMD, cmd, qos=1).rc == mqtt.MQTT_ERR_SUCCESS

    client.on_connect, client.on_disconnect, client.on_message = on_connect, on_disconnect, on_message
    client.reconnect_delay_set(1, 10)
    with shared.lock:
        shared.link.update(kind="mqtt", send=send, client=client)
    client.connect_async(config.MQTT_HOST, config.MQTT_PORT, keepalive=30)
    client.loop_forever(retry_first_connection=True)


def serial_link():
    import serial  # pyserial

    while not shared.stop.is_set():
        try:
            with serial.Serial(config.SERIAL_PORT, 115200, timeout=1) as port:
                with shared.lock:
                    shared.link.update(kind="serial", connected=True,
                                       send=lambda cmd: port.write((cmd + "\n").encode()) > 0)
                log.info("serial link on %s", config.SERIAL_PORT)
                while not shared.stop.is_set():
                    line = port.readline().decode(errors="replace").strip()
                    if line.startswith(("TEL ", "EVT ")):
                        _handle_line("event" if line.startswith("EVT") else "telemetry", line[4:])
                        shared.heartbeat("link", "serial receiving")
                    elif line:
                        log.debug("esp32: %s", line)
        except Exception as e:  # unplugged, wrong port...
            with shared.lock:
                shared.link["connected"] = False
            log.warning("serial: %s - retry in 3 s", e)
            time.sleep(3)


def process_link():
    import subprocess

    proc = subprocess.Popen(config.PROCESS_CMD, shell=True, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                            text=True, bufsize=1)

    def send(cmd: str) -> bool:
        proc.stdin.write(cmd + "\n")
        proc.stdin.flush()
        return True

    with shared.lock:
        shared.link.update(kind="process", connected=True, send=send)
    log.info("process link: %s", config.PROCESS_CMD)
    for line in proc.stdout:
        line = line.strip()
        if line.startswith(("TEL ", "EVT ")):
            _handle_line("event" if line.startswith("EVT") else "telemetry", line[4:])
            shared.heartbeat("link", "process receiving")
        if shared.stop.is_set():
            break
    with shared.lock:
        shared.link["connected"] = False
    proc.kill()


def start_link():
    return {"serial": serial_link, "process": process_link}.get(config.LINK, mqtt_link)
