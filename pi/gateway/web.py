"""Flask dashboard + REST API (element E14)."""
import csv
import io
import time

from flask import Flask, Response, jsonify, render_template, request

from . import assistant, config, shared, storage

app = Flask(__name__, template_folder="../templates", static_folder="../static")
THRESHOLDS = {"soil_dry": config.SOIL_DRY, "soil_ok": config.SOIL_OK,
              "temp_high": config.TEMP_HIGH, "hum_high": config.HUM_HIGH}


@app.route("/")
def index():
    return render_template("index.html")


@app.route("/api/latest")
def api_latest():
    now = time.time()
    with shared.lock:
        online = shared.esp["online"] and now - shared.esp["last_seen"] < config.OFFLINE_AFTER_S
        threads = {k: dict(info=v.get("info", ""), count=v["count"], age=round(now - v["last"], 1))
                   for k, v in shared.threads.items()}
        return jsonify(latest=dict(shared.latest), ambient=dict(shared.ambient), analytics=dict(shared.analytics),
                       online=online, link={"kind": shared.link["kind"], "connected": shared.link["connected"]},
                       threads=threads, inbox=shared.inbox.qsize(), thresholds=THRESHOLDS,
                       assistant=assistant.status(), server_time=now)


@app.route("/api/assistant", methods=["POST"])
def api_assistant():
    question = (request.get_json(silent=True) or {}).get("question", "")
    return jsonify(assistant.answer(question))


@app.route("/api/history")
def api_history():
    minutes = min(int(request.args.get("minutes", 30)), 7 * 24 * 60)
    con = storage.connect()
    try:
        return jsonify(storage.history(con, minutes))
    finally:
        con.close()


@app.route("/api/events")
def api_events():
    con = storage.connect()
    try:
        return jsonify(storage.events(con))
    finally:
        con.close()


@app.route("/api/command", methods=["POST"])
def api_command():
    cmd = (request.get_json(silent=True) or {}).get("cmd", "")
    if cmd not in config.COMMANDS | config.SIM_COMMANDS:
        return jsonify(ok=False, error="unknown command"), 400
    with shared.lock:
        send = shared.link["send"]
    ok = bool(send and send(cmd))
    con = storage.connect()
    storage.add_event(con, "command", cmd + ("" if ok else " (not sent: no link)"))
    con.close()
    return jsonify(ok=ok, cmd=cmd)


@app.route("/api/export.csv")
def api_export():
    con = storage.connect()
    cur = con.execute("SELECT * FROM telemetry ORDER BY ts")
    buf = io.StringIO()
    w = csv.writer(buf)
    w.writerow([c[0] for c in cur.description])
    w.writerows(cur.fetchall())
    con.close()
    return Response(buf.getvalue(), mimetype="text/csv",
                    headers={"Content-Disposition": "attachment; filename=greenhouse_data.csv"})


@app.after_request
def _beat(resp):
    shared.heartbeat("web", request.path)
    return resp
