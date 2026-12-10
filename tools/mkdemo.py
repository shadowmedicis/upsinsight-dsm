#!/usr/bin/env python3
"""Writes demo history into a UPS Insight data folder, so that the interface can be worked on
with charts and test history (the simulated UPS only provides live values).

usage: mkdemo.py VAR_DIR
Everything is dated relative to now: a power sag 2 h ago, a quick test 3 days ago, deep tests
every quarter since the pack was installed 33 months ago, 30 days of per-minute history with
sags, a surge, a frequency drift and two outages.
"""
import json, math, os, random, sys, time
from pathlib import Path

random.seed(7)
VAR = Path(sys.argv[1])
(VAR / "history").mkdir(parents=True, exist_ok=True)
now = int(time.time())
DAY = 86400


def months_ago(n, day=1, hour=10):
    t = time.localtime(now)
    y, m = t.tm_year, t.tm_mon - n
    while m <= 0:
        m += 12
        y -= 1
    return int(time.mktime((y, m, day, hour, 0, 0, 0, 0, -1)))


installed = months_ago(33)
settings = {
    "profile": {"chemistry": "agm", "blocks": 2, "blockVolts": 12, "blockAh": 9,
                "installed": time.strftime("%Y-%m", time.localtime(installed)), "reference": "APC RBC123", "roomTemp": 28},
    "tests": {"floor": 60, "quick": "monthly", "deep": "quarterly", "day": 1, "hour": 3},
    "alerts": {"inputRange": False},
}
(VAR / "settings.json").write_text(json.dumps(settings, indent=2))
(VAR / "battery.json").write_text(json.dumps({"since": installed, "irBaseline": 245, "cycles": 14}))

# tests: deep every quarter (resistance index rising +21 %), quick every month
tests = []
for i in range(33, 0, -3):
    t = months_ago(i, 2, 10)
    age = (33 - i) / 33
    ir = round(245 * (1 + 0.21 * age ** 1.8) + random.uniform(-3, 3))
    soh = round(97 - 11 * age ** 1.5)
    tests.append({"t": t, "kind": "deep", "by": "scheduled", "durationS": 560 + random.randint(-30, 40), "chargeStart": 100,
                  "chargeEnd": 60, "floor": 60, "result": "passed", "reason": "floor", "upsResult": "Aborted", "ir": ir,
                  "v0": 27.2, "stepV": 25.8, "loadW": 97, "usedWh": 27.5, "capacityWh": round(69 * soh / 86), "soh": soh})
for i in range(30, 0, -1):
    tests.append({"t": months_ago(i, 6, 3), "kind": "quick", "by": "scheduled", "durationS": 10, "chargeStart": 100,
                  "chargeEnd": 99, "result": "passed", "reason": "", "upsResult": "Done and passed"})
last = now - 8 * DAY + 3600
curve = []
for s in range(0, 532, 5):
    ch = 100 - 40 * s / 531
    curve.append([s, round(24.4 + 1.6 * ch / 100 - 0.2 - 0.25 * (s / 531), 2), round(ch)])
tests.append({"t": last, "kind": "deep", "by": "manual", "durationS": 531, "chargeStart": 100, "chargeEnd": 60, "floor": 60,
              "result": "passed", "reason": "floor", "upsResult": "Aborted", "ir": 297, "v0": 27.2, "stepV": 25.8, "loadW": 97,
              "usedWh": 27.4, "capacityWh": 69, "soh": 86, "curve": curve})
tests.append({"t": now - 3 * DAY - 7 * 3600, "kind": "quick", "by": "scheduled", "durationS": 10, "chargeStart": 100,
              "chargeEnd": 99, "result": "passed", "reason": "", "upsResult": "Done and passed"})
tests.sort(key=lambda x: x["t"])
(VAR / "tests.json").write_text(json.dumps(tests))

# daily: runtime at 100 W over a year, slowly down
rows = []
for d in range(365, 0, -1):
    t = now - d * DAY
    rt = 45.5 - 5.0 * (365 - d) / 365 + random.uniform(-0.6, 0.6)
    rows.append("%d,%.1f,%d,%.0f,%d,%.0f,%.0f" % (t, rt, round(rt / 47.7 * 100), 95 + random.uniform(-5, 5), 0, 226, 236))
(VAR / "history" / "daily.csv").write_text("\n".join(rows) + "\n")

# minutes: last 30 days in day files, load following the day, with power incidents
sag = now - 2 * 3600
incidents = [
    # outage 17 days ago (4 min 12 s), the short one 2 h ago
    {"type": "outage", "start": now - 17 * DAY, "end": now - 17 * DAY + 252, "durationS": 252, "min": 91, "max": 100, "unit": "%",
     "reason": "input voltage out of range", "inVBefore": 229, "chargeStart": 100, "chargeEnd": 91, "runtimeMinS": 2390, "resolutionS": 5},
    {"type": "outage", "start": sag, "end": sag + 2, "durationS": 2, "min": 100, "max": 100, "unit": "%",
     "reason": "input voltage out of range", "inVBefore": 198, "chargeStart": 100, "chargeEnd": 100, "resolutionS": 5},
    {"type": "sag", "start": sag - 40, "end": sag, "durationS": 40, "min": 198, "max": 204, "unit": "V", "nominal": 230, "limit": 207, "avrS": 35, "resolutionS": 5},
    {"type": "sag", "start": now - 6 * DAY - 5 * 3600, "end": now - 6 * DAY - 5 * 3600 + 95, "durationS": 95, "min": 201, "max": 206, "unit": "V", "nominal": 230, "limit": 207, "avrS": 90, "resolutionS": 5},
    {"type": "sag", "start": now - 23 * DAY + 7200, "end": now - 23 * DAY + 7230, "durationS": 30, "min": 203, "max": 206, "unit": "V", "nominal": 230, "limit": 207, "avrS": 25, "resolutionS": 5},
    {"type": "swell", "start": now - 11 * DAY + 3 * 3600, "end": now - 11 * DAY + 3 * 3600 + 610, "durationS": 610, "min": 254, "max": 257, "unit": "V", "nominal": 230, "limit": 253, "avrS": 600, "resolutionS": 5},
    {"type": "frequency", "start": now - 17 * DAY - 60, "end": now - 17 * DAY - 20, "durationS": 40, "min": 48.7, "max": 48.9, "unit": "Hz", "nominal": 50, "limit": 1.0, "resolutionS": 5},
    {"type": "linkLost", "start": now - 26 * DAY, "end": now - 26 * DAY + 75, "durationS": 75, "error": "Connection refused", "resolutionS": 5},
]
incidents.sort(key=lambda i: i["end"])
(VAR / "history" / "incidents.jsonl").write_text("".join(json.dumps(i) + "\n" for i in incidents))

mdir = VAR / "history" / "minutes"
mdir.mkdir(parents=True, exist_ok=True)
files = {}
for m in range(30 * 24 * 60, 0, -1):
    t = (now - m * 60) // 60 * 60
    lt = time.localtime(t)
    hour = lt.tm_hour + lt.tm_min / 60
    load = 14 + 6 * max(0, math.sin((hour - 6) / 24 * 2 * math.pi)) + random.uniform(-0.6, 0.6)
    inv = 230.5 + 2.5 * math.sin((hour - 19) / 24 * 2 * math.pi) + random.uniform(-1.2, 1.2)
    lo, hi, ob, hz, boost, trim = inv - 1.2, inv + 1.2, 0, 50 + random.uniform(-0.04, 0.04), 0, 0
    for i in incidents:
        if i["start"] - 60 < t <= i["end"]:
            if i["type"] == "sag":
                lo, inv, boost = i["min"], (i["min"] + inv) / 2, min(60, i["avrS"])
            elif i["type"] == "swell":
                hi, inv, trim = i["max"], i["max"] - 1.5, min(60, i["avrS"])
            elif i["type"] == "frequency":
                hz = 48.8
            elif i["type"] == "outage":
                ob, lo = min(60, i["durationS"]), i["inVBefore"] - 20
    charge = 100 if not ob else 95
    row = "%d,%.1f,%.1f,%.1f,%.1f,%d,%d,27.20,%d,%.2f,%.2f,%.2f,%.1f,%.0f,%d,%d" % (
        t, load, inv, lo, hi, charge, 2600 - load * 20, ob, hz, hz - 0.03, hz + 0.03, 230.0, load * 5.4, boost, trim)
    files.setdefault(time.strftime("%Y-%m-%d.csv", lt), []).append(row)
for name, rows in files.items():
    (mdir / name).write_text("\n".join(rows) + "\n")

events = [
    {"t": now - 26 * DAY, "level": "warning", "code": "linkLost", "args": ["Connection refused"]},
    {"t": now - 26 * DAY + 75, "level": "info", "code": "linkRestored", "args": []},
    {"t": now - 23 * DAY + 7230, "level": "warning", "code": "sag", "args": [203, 30, "V"]},
    {"t": now - 17 * DAY - 20, "level": "warning", "code": "frequency", "args": [48.7, 48.9, 40]},
    {"t": now - 17 * DAY, "level": "warning", "code": "onBattery", "args": [0, "input voltage out of range"]},
    {"t": now - 17 * DAY + 252, "level": "info", "code": "powerRestored", "args": [252]},
    {"t": now - 11 * DAY + 3 * 3600 + 610, "level": "warning", "code": "swell", "args": [257, 610, "V"]},
    {"t": last, "level": "info", "code": "testStarted", "args": ["deep", "manual"]},
    {"t": last + 531, "level": "info", "code": "testDone", "args": ["deep", "passed", "floor", 60, 297]},
    {"t": now - 6 * DAY - 5 * 3600 + 95, "level": "warning", "code": "sag", "args": [201, 95, "V"]},
    {"t": now - 3 * DAY - 7 * 3600, "level": "info", "code": "testDone", "args": ["quick", "passed", "", 99, None]},
    {"t": sag, "level": "warning", "code": "sag", "args": [198, 40, "V"]},
    {"t": sag, "level": "warning", "code": "onBattery", "args": [198, "input voltage out of range"]},
    {"t": sag + 2, "level": "info", "code": "powerRestored", "args": [2]},
]
(VAR / "events.json").write_text(json.dumps(events))

# DSM's UPS settings as /etc/synoinfo.conf holds them (key names to be confirmed on the NAS)
(VAR.parent / "synoinfo.conf").write_text('ups_enabled="yes"\nups_mode="usb"\nupsnet_enabled="yes"\nups_safeshutdown_time="5"\n')
print("demo data in", VAR)
