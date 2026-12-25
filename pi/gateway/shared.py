"""
Objects shared between the gateway threads (the Python version of the ESP32's
queues / semaphores / mutex - element E12).

    link thread (mqtt or serial) --inbox (Queue)--> logger thread --new_sample (Semaphore)--> analytics thread
    pi_sensor thread ------------------^
    web thread reads everything below under `lock`
"""
import queue
import threading
import time
from collections import deque

inbox: "queue.Queue[tuple[str, dict, float]]" = queue.Queue(maxsize=1000)   # (kind, data, ts)
new_sample = threading.Semaphore(0)
lock = threading.Lock()
stop = threading.Event()

latest: dict = {}          # newest ESP32 telemetry
ambient: dict = {}         # newest Pi I2C reading
analytics: dict = {}
history: deque = deque(maxlen=3000)   # (ts, telemetry) kept in RAM for analytics
esp = {"online": False, "last_seen": 0.0}
threads: dict = {}         # name -> {"last": ts, "count": n, "info": str}
link = {"kind": "", "connected": False, "send": None}   # send(cmd) set by the active link


def heartbeat(name: str, info: str = "") -> None:
    with lock:
        t = threads.setdefault(name, {"count": 0, "info": ""})
        t["last"] = time.time()
        t["count"] += 1
        if info:
            t["info"] = info


def post(kind: str, data: dict) -> None:
    try:
        inbox.put_nowait((kind, data, time.time()))
    except queue.Full:
        pass
