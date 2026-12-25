"""SQLite storage (element E13). One connection per thread - sqlite3 objects are not thread-safe."""
import sqlite3
import time

from . import config

SCHEMA = """
CREATE TABLE IF NOT EXISTS telemetry(
  ts REAL, temp REAL, hum REAL, soil REAL, valid INT, need_water INT, need_air INT, decider TEXT,
  mode TEXT, irrigation TEXT, climate TEXT, pump INT, fan INT, waterings INT, sensor_errors INT, source TEXT);
CREATE TABLE IF NOT EXISTS ambient(ts REAL, temp REAL, hum REAL, source TEXT);
CREATE TABLE IF NOT EXISTS events(ts REAL, kind TEXT, detail TEXT);
CREATE INDEX IF NOT EXISTS idx_tel_ts ON telemetry(ts);
"""
TEL_COLS = ["temp", "hum", "soil", "valid", "need_water", "need_air", "decider", "mode", "irrigation",
            "climate", "pump", "fan", "waterings", "sensor_errors", "source"]


def connect(path: str = None) -> sqlite3.Connection:
    con = sqlite3.connect(path or config.DB_PATH, timeout=10)
    con.execute("PRAGMA journal_mode=WAL")      # readers (web) don't block the writer (logger)
    con.executescript(SCHEMA)
    return con


def save_telemetry(con, ts, d):
    con.execute(f"INSERT INTO telemetry VALUES(?,{','.join('?' * len(TEL_COLS))})",
                [ts] + [d.get(c) for c in TEL_COLS])
    con.commit()


def save_ambient(con, ts, d):
    con.execute("INSERT INTO ambient VALUES(?,?,?,?)", (ts, d.get("temp"), d.get("hum"), d.get("source")))
    con.commit()


def add_event(con, kind, detail, ts=None):
    con.execute("INSERT INTO events VALUES(?,?,?)", (ts or time.time(), kind, detail))
    con.commit()


def history(con, minutes):
    rows = con.execute("SELECT ts,temp,hum,soil,pump,fan FROM telemetry WHERE valid=1 AND ts>=? ORDER BY ts",
                       (time.time() - minutes * 60,)).fetchall()
    step = max(1, len(rows) // 400)             # keep the chart light
    return [dict(zip(["ts", "temp", "hum", "soil", "pump", "fan"], r)) for r in rows[::step]]


def events(con, limit=30):
    rows = con.execute("SELECT ts,kind,detail FROM events ORDER BY ts DESC LIMIT ?", (limit,)).fetchall()
    return [{"ts": r[0], "kind": r[1], "detail": r[2]} for r in rows]
