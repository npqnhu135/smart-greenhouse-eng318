"""Logger and analytics threads (elements E12, E13)."""
import logging
import queue
import time

from . import config, shared, storage

log = logging.getLogger("workers")


# ------------------------------------------------------------------ logger: inbox -> SQLite + shared state
def logger_thread():
    con = storage.connect()
    prev = {}
    while not shared.stop.is_set():
        try:
            kind, d, ts = shared.inbox.get(timeout=1)
        except queue.Empty:
            shared.heartbeat("logger", "idle")
            continue

        if kind == "online":
            with shared.lock:
                shared.esp["online"] = d["online"]
            storage.add_event(con, "link", "ESP32 online" if d["online"] else "ESP32 offline (last will)", ts)
        elif kind == "ambient":
            storage.save_ambient(con, ts, d)
            with shared.lock:
                shared.ambient.clear()
                shared.ambient.update(d, ts=ts)
        else:  # telemetry or event
            storage.save_telemetry(con, ts, d)
            for key in ("mode", "irrigation", "climate"):
                if prev.get(key) and prev[key] != d.get(key):
                    storage.add_event(con, key, f"{prev[key]} -> {d.get(key)}", ts)
            prev = d
            with shared.lock:
                shared.latest.clear()
                shared.latest.update(d, ts=ts)
                shared.esp.update(online=True, last_seen=ts)
                shared.history.append((ts, d))
            shared.new_sample.release()                         # wake analytics
        shared.heartbeat("logger", f"queue={shared.inbox.qsize()}")


# ------------------------------------------------------------------ analytics
def linreg(xs, ys):
    """Least squares y = a*x + b -> (a, b), or None if not enough points."""
    n = len(xs)
    if n < 3:
        return None
    mx, my = sum(xs) / n, sum(ys) / n
    sxx = sum((x - mx) ** 2 for x in xs)
    if sxx == 0:
        return None
    a = sum((x - mx) * (y - my) for x, y in zip(xs, ys)) / sxx
    return a, my - a * mx


def stats(values):
    return {"min": round(min(values), 2), "max": round(max(values), 2),
            "avg": round(sum(values) / len(values), 2)} if values else None


def compute(hist, now, pending, errors):
    """Pure function (easy to test): history [(ts, d)] -> analytics dict."""
    valid = [(t, d) for t, d in hist if d.get("valid")]
    if not valid:
        return {}
    hour = [d for t, d in valid if t >= now - 3600]
    recent = [(t, d) for t, d in valid if t >= now - config.TREND_WINDOW_S]
    res = {"samples_last_hour": len(hour), "computed_at": now,
           "temp": stats([d["temp"] for d in hour]), "hum": stats([d["hum"] for d in hour]),
           "soil": stats([d["soil"] for d in hour]),
           "pump_on_pct": round(100 * sum(d.get("pump", 0) for d in hour) / max(1, len(hour)), 1),
           "fan_on_pct": round(100 * sum(d.get("fan", 0) for d in hour) / max(1, len(hour)), 1)}

    # temperature 10 min ahead (linear trend) + its measured error
    # Only trust a trend built from enough data (>= 20 samples over >= 3 min), and keep it physical.
    span = recent[-1][0] - recent[0][0] if recent else 0
    fit = linreg([t - now for t, _ in recent], [d["temp"] for _, d in recent]) \
        if len(recent) >= 20 and span >= 180 else None
    if fit:
        a, b = fit
        pred = min(60.0, max(-10.0, a * config.PRED_HORIZON_S + b))
        res.update(temp_trend_per_min=round(a * 60, 3), temp_pred=round(pred, 2),
                   temp_pred_horizon_min=config.PRED_HORIZON_S // 60)
        if not pending or now - (pending[-1][0] - config.PRED_HORIZON_S) >= 60:
            pending.append((now + config.PRED_HORIZON_S, pred))
    cur = valid[-1][1]
    while pending and pending[0][0] <= now:
        errors.append(abs(pending.popleft()[1] - cur["temp"]))
    if errors:
        res.update(temp_pred_mae=round(sum(errors) / len(errors), 3), temp_pred_n=len(errors))

    # when will the soil reach the dry threshold? (trend since the last watering)
    pts = []
    for t, d in reversed(recent):
        if d.get("pump"):
            break
        pts.append((t - now, d["soil"]))
    fit = linreg([p[0] for p in pts], [p[1] for p in pts])
    if cur["soil"] <= config.SOIL_DRY:
        res["next_watering_min"] = 0
    elif fit and fit[0] < 0:
        res["soil_trend_per_min"] = round(fit[0] * 60, 3)
        res["next_watering_min"] = round((config.SOIL_DRY - fit[1]) / fit[0] / 60, 1)
    else:
        res["next_watering_min"] = None
    return res


def analytics_thread():
    from collections import deque
    pending, errors = deque(), deque(maxlen=200)
    while not shared.stop.is_set():
        if not shared.new_sample.acquire(timeout=5):
            shared.heartbeat("analytics", "waiting")
            continue
        with shared.lock:
            hist = list(shared.history)
        res = compute(hist, time.time(), pending, errors)
        with shared.lock:
            shared.analytics.clear()
            shared.analytics.update(res)
        shared.heartbeat("analytics", f"{res.get('samples_last_hour', 0)} samples/h")
