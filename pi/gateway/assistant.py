"""LLM greenhouse assistant (advanced feature A05).

The dashboard sends a question; this module builds a snapshot of the live system
(ESP32 telemetry, Pi analytics, recent events, thresholds), asks a large language
model (Google Gemini over its REST API) and returns a short answer plus, optionally,
ONE suggested command. The command is never executed here: the user must confirm it
with a button on the dashboard (human in the loop).

Without an API key, or when the network/LLM fails, an offline rule-based answer is
returned instead, so the dashboard keeps working during a demo.
"""
import json
import logging
import threading
import time
import urllib.error
import urllib.request

from . import config, shared, storage

log = logging.getLogger("assistant")
_busy = threading.Lock()                      # one LLM call at a time (Pi 3 + free-tier rate limits)
ALLOWED_ACTIONS = sorted(config.COMMANDS)

SYSTEM_PROMPT = f"""You are the assistant of a student "Smart Greenhouse" built with an ESP32-S3 (sensors,
pump and fan under FreeRTOS) and a Raspberry Pi gateway (logging, analytics, dashboard).
Rules:
- Answer ONLY from the JSON snapshot given with the question. Never invent numbers.
- Be short: at most 120 words, plain text, no markdown tables.
- Reply in the same language as the question (Vietnamese or English).
- If "valid" is 0 or the mode is FAULT, say the sensor data cannot be trusted right now.
- Watering logic: water when soil < {config.SOIL_DRY:.0f} %, stop above {config.SOIL_OK:.0f} %.
  Fan logic: fan on when temperature >= {config.TEMP_HIGH:.0f} C or humidity >= {config.HUM_HIGH:.0f} %.
- Pump/fan commands only work in MANUAL mode. In AUTO the controller decides by itself.
- End with exactly one final line: ACTION: <one of {", ".join(ALLOWED_ACTIONS)} or none>.
  Suggest an action only if it is clearly useful; otherwise ACTION: none."""


# ------------------------------------------------------------------ snapshot of the system
def snapshot(events_limit=8):
    now = time.time()
    with shared.lock:
        latest = dict(shared.latest)
        ambient = dict(shared.ambient)
        analytics = dict(shared.analytics)
        online = shared.esp["online"] and now - shared.esp["last_seen"] < config.OFFLINE_AFTER_S
    keep = ("temp", "hum", "soil", "valid", "mode", "irrigation", "climate", "pump", "fan",
            "need_water", "need_air", "decider", "waterings", "sensor_errors", "relay_ok", "source")
    snap = {
        "time": time.strftime("%Y-%m-%d %H:%M:%S"),
        "esp32_online": online,
        "esp32": {k: latest[k] for k in keep if k in latest},
        "outside_pi_sensor": {k: ambient[k] for k in ("temp", "hum", "source") if k in ambient},
        "analytics_pi": {k: v for k, v in analytics.items() if k != "computed_at"},
        "thresholds": {"soil_water_below_pct": config.SOIL_DRY, "soil_stop_above_pct": config.SOIL_OK,
                       "temp_fan_on_c": config.TEMP_HIGH, "hum_fan_on_pct": config.HUM_HIGH},
    }
    try:
        con = storage.connect()
        snap["recent_events"] = [f"{time.strftime('%H:%M:%S', time.localtime(e['ts']))} {e['kind']}: {e['detail']}"
                                 for e in storage.events(con, events_limit)]
        con.close()
    except Exception:                          # the assistant must never break because of the DB
        snap["recent_events"] = []
    return snap


# ------------------------------------------------------------------ answer parsing
def split_action(text):
    """'...answer...\\nACTION: pump_on' -> ('...answer...', 'pump_on' or None)."""
    lines = (text or "").strip().splitlines()
    action = None
    if lines and lines[-1].strip().upper().startswith("ACTION:"):
        value = lines[-1].split(":", 1)[1].strip().lower().strip(" .`'\"")
        action = value if value in config.COMMANDS else None
        lines = lines[:-1]
    return "\n".join(lines).strip(), action


# ------------------------------------------------------------------ providers
def ask_gemini(question, snap, api_key=None, model=None, timeout=None):
    api_key = api_key or config.GEMINI_API_KEY
    model = model or config.GEMINI_MODEL
    url = f"https://generativelanguage.googleapis.com/v1beta/models/{model}:generateContent"
    body = {
        "systemInstruction": {"parts": [{"text": SYSTEM_PROMPT}]},
        "contents": [{"role": "user", "parts": [{"text":
                      f"Live snapshot (JSON):\n{json.dumps(snap, ensure_ascii=False)}\n\nQuestion: {question}"}]}],
        "generationConfig": {"temperature": 0.3, "maxOutputTokens": 400},
    }
    req = urllib.request.Request(url, data=json.dumps(body).encode(), method="POST",
                                 headers={"Content-Type": "application/json", "x-goog-api-key": api_key})
    with urllib.request.urlopen(req, timeout=timeout or config.ASSISTANT_TIMEOUT_S) as resp:
        data = json.loads(resp.read().decode())
    parts = data["candidates"][0]["content"]["parts"]
    return "".join(p.get("text", "") for p in parts)


def offline_answer(snap):
    """Rule-based fallback - same logic as the firmware, no AI."""
    e = snap.get("esp32", {})
    if not snap.get("esp32_online") or not e:
        return "The ESP32 is offline, so there is no live data to analyse.", None
    if not e.get("valid") or e.get("mode") == "FAULT":
        return (f"Sensor fault: the readings are not valid right now (sensor errors: {e.get('sensor_errors')}). "
                "The controller is in a safe state with the outputs off and will recover by itself "
                "when the sensors answer again."), None
    msg = [f"Soil {e.get('soil', 0):.0f} %, temperature {e.get('temp', 0):.1f} C, humidity {e.get('hum', 0):.0f} %. "
           f"Mode {e.get('mode')}, irrigation {e.get('irrigation')}, climate {e.get('climate')}."]
    msg.append("The soil is dry - watering is needed." if e.get("need_water") else "The soil moisture is fine.")
    msg.append("It is too hot or humid - the fan should run." if e.get("need_air") else "The air is within limits.")
    nw = snap.get("analytics_pi", {}).get("next_watering_min")
    if nw:
        msg.append(f"Next watering expected in about {nw} min.")
    action = None
    if e.get("mode") == "MANUAL":
        if e.get("need_water") and not e.get("pump"):
            action = "pump_on"
        elif e.get("need_air") and not e.get("fan"):
            action = "fan_on"
    return " ".join(msg), action


def answer(question):
    """Returns dict(answer, action, provider, ms)."""
    question = (question or "").strip()[:500]
    t0 = time.time()
    snap = snapshot()
    if not question:
        return dict(answer="Please type a question.", action=None, provider="none", ms=0)
    provider, text, action = "offline", None, None
    if config.GEMINI_API_KEY:
        if not _busy.acquire(timeout=1):
            return dict(answer="The assistant is still answering the previous question - try again in a moment.",
                        action=None, provider="busy", ms=0)
        try:
            text, action = split_action(ask_gemini(question, snap))
            provider = f"gemini ({config.GEMINI_MODEL})"
        except urllib.error.HTTPError as err:
            detail = err.read().decode(errors="ignore")[:200]
            log.warning("Gemini HTTP %s: %s", err.code, detail)
            hint = {400: "bad request / invalid key", 403: "API key not allowed", 404: "model name not found - set GEMINI_MODEL",
                    429: "free-tier rate limit reached - wait a minute"}.get(err.code, "error")
            text, action = offline_answer(snap)
            text = f"[LLM unavailable: HTTP {err.code}, {hint}] " + text
        except Exception as err:            # no internet, timeout, unexpected JSON ...
            log.warning("Gemini call failed: %s", err)
            text, action = offline_answer(snap)
            text = f"[LLM unavailable: {type(err).__name__}] " + text
        finally:
            _busy.release()
    else:
        text, action = offline_answer(snap)
    ms = int((time.time() - t0) * 1000)
    shared.heartbeat("assistant", f"{provider} {ms} ms")
    return dict(answer=text or "(empty answer)", action=action, provider=provider, ms=ms)


def status():
    return {"provider": "gemini" if config.GEMINI_API_KEY else "offline", "model": config.GEMINI_MODEL}
