#!/usr/bin/env python3
"""Engine tests against the simulated UPS (tools/fake_ups.py): model, web API, alerts, tests and
their safety rules, coexistence with DSM's UPS service, privilege split.

usage: run_tests.py path/to/upsi        (a build made with DEV=1; run as root in the dev container)
"""
import json, os, shutil, subprocess, sys, tempfile, time
from pathlib import Path

UPSI = os.path.abspath(sys.argv[1])
ROOT = Path(__file__).resolve().parents[2]
failures = []


def check(name, cond, detail=""):
    print(("  ok   " if cond else "  FAIL ") + name + (f"  [{detail}]" if detail and not cond else ""), flush=True)
    if not cond:
        failures.append(name)



class Env:
    """A simulated UPS, a data folder and (optionally) the daemon."""
    port = 13493

    def __init__(self, speed=1, synoinfo='ups_safeshutdown_time="5"\n', outage_at=0, settings=None, daemon=True, incidents=(), charge_low=10, prepare=None, profile="apc", sockdir=None, unplug=False, batt_date="", no_reason=False, extra=()):
        Env.port += 1
        self.dir = Path(tempfile.mkdtemp(prefix="upsi-test-"))
        self.var, self.run = self.dir / "var", self.dir / "run"
        self.var.mkdir()
        (self.dir / "notify.log").touch()
        notify = self.dir / "notify.sh"
        notify.write_text('#!/bin/sh\necho "$@" >> %s\n' % (self.dir / "notify.log"))
        notify.chmod(0o755)
        if synoinfo is not None:
            (self.dir / "synoinfo.conf").write_text(synoinfo)
        s = settings or {}
        s.setdefault("nut", {}).update({"port": Env.port, "pollSeconds": 2})
        (self.var / "settings.json").write_text(json.dumps(s))
        if prepare:
            prepare(self)
        self.env = dict(os.environ, UPSI_VAR=str(self.var), UPSI_RUN=str(self.run), UPSI_DEV_NOAUTH="1",
                        UPSI_DRIVER_DIRS=str(sockdir or self.dir / "state"), UPSI_SYNOINFO=str(self.dir / "synoinfo.conf"),
                        UPSI_NOTIFY_CMD=str(notify))
        args = [sys.executable, str(ROOT / "tools" / "fake_ups.py"), "--port", str(Env.port), "--sockdir", str(sockdir or self.dir / "state"), "--speed", str(speed)]
        if outage_at:
            args += ["--outage-at", str(outage_at)]
        for i in incidents:
            args += ["--incident", i]
        args += ["--charge-low", str(charge_low), "--profile", profile]
        self.wall = self.dir / "unplugged"
        if unplug:
            args += ["--unplug-file", str(self.wall)]
        if batt_date:
            args += ["--batt-date", batt_date]
        if no_reason:
            args += ["--no-reason"]
        args += list(extra)
        self.fake_log = open(self.dir / "fake.log", "w")
        self.procs = [subprocess.Popen(args, stdout=self.fake_log, stderr=subprocess.STDOUT)]
        time.sleep(0.6)
        if daemon:
            self.procs.append(subprocess.Popen([UPSI, "daemon", "--var", str(self.var)], env=self.env))
            self.wait(lambda s: s.get("state") and s["state"].get("nut", {}).get("connected"), 10)

    def cgi(self, method="GET", query="m=state", body=None):
        data = json.dumps(body).encode() if body is not None else b""
        e = dict(self.env, REQUEST_METHOD=method, QUERY_STRING=query, CONTENT_LENGTH=str(len(data)))
        out = subprocess.run([UPSI, "cgi"], input=data, capture_output=True, env=e).stdout.decode()
        head, _, payload = out.partition("\r\n\r\n")
        return int(head.split()[1]), json.loads(payload)

    def state(self):
        return self.cgi()[1]

    def wait(self, cond, timeout):
        end = time.time() + timeout
        while time.time() < end:
            s = self.state()
            try:
                if cond(s):
                    return s
            except (KeyError, TypeError, IndexError):
                pass
            time.sleep(0.5)
        return self.state()

    def notifications(self):
        return (self.dir / "notify.log").read_text()

    def fake(self):
        self.fake_log.flush()
        return (self.dir / "fake.log").read_text()

    def close(self):
        for p in reversed(self.procs):
            p.terminate()
            try:
                p.wait(10)
            except subprocess.TimeoutExpired:
                p.kill()
        shutil.rmtree(self.dir, ignore_errors=True)


print("web API without a DSM session")
e = dict(os.environ, REQUEST_METHOD="GET", QUERY_STRING="m=state")
out = subprocess.run([UPSI, "cgi"], capture_output=True, env=e).stdout.decode()
check("refused with 401 (no authenticate.cgi, no dev bypass)", out.startswith("Status: 401"), out[:80])

print("reading the UPS through upsd (read-only)")
env = Env()
s = env.state()
st = s["state"]
check("connected to upsd, UPS found automatically", st["nut"]["connected"] and st["nut"]["ups"] == "ups", str(st["nut"]))
u = st["ups"]
check("status decoded: on line, not on battery", u["online"] and not u["onBattery"] and u["mode"] == "line", str(u.get("flags")))
check("load in W from ups.load × ups.realpower.nominal", 80 <= u["loadW"] <= 115 and u["nominalW"] == 540, str((u["loadW"], u["nominalW"])))
check("model, serial, firmware, driver", (u["model"], u["serial"], u["firmware"], u["driver"]) == ("Back-UPS Pro 900", "4B2304P12345", "879.L4 .I", "usbhid-ups"))
h = st["health"]
check("pack 2 × 12 V 9 Ah = 216 Wh", h["packWh"] == 216, str(h["packWh"]))
check("State of Health from runtime vs Peukert model, plausible", h["soh"] is not None and 75 <= h["soh"] <= 95, str(h["soh"]))
check("age from battery.date when no install date is entered", h["ageSource"] == "battery.date" and h["ageMonths"] > 24, str((h["ageSource"], h["ageMonths"])))
check("Safe Mode read from DSM's settings (5 min)", st["synology"]["safeModeMinutes"] == 5, str(st["synology"]))
check("deep test floor kept 10 points above the UPS's low battery (10 %)", st["floorMin"] == 20, str(st.get("floorMin")))
check("both tests possible", st["can"]["quick"] == "" and st["can"]["deep"] == "", str(st["can"]))
check("network clients counted without localhost", st["synology"]["clients"] == 2, str(st["synology"]))
_, n = env.cgi(query="m=nut")
names = {v["name"]: v for v in n["nut"].get("vars", [])}
check("every NUT variable published, with writable ones typed", len(names) >= 40 and names["input.sensitivity"].get("enum") == ["low", "medium", "high"], str(len(names)))
check("instant commands listed, those used by the app marked", any(c["name"] == "test.battery.start.deep" and c["usedByApp"] for c in n["nut"]["cmds"])
      and not any(c["name"] == "load.off" and c["usedByApp"] for c in n["nut"]["cmds"]))

print("settings")
code, r = env.cgi("POST", "m=settings", {"profile": {"blocks": 999, "chemistry": "nope", "installed": "2024-03", "roomTemp": 28},
                                          "tests": {"floor": 5}, "nut": {"host": "bad host;rm", "port": Env.port, "pollSeconds": 2}, "junk": 1})
cs = r["settings"]
check("values clamped, unknown keys dropped", cs["profile"]["blocks"] == 40 and cs["profile"]["chemistry"] == "agm" and cs["tests"]["floor"] == 40 and "junk" not in cs, str(cs["profile"]))
check("bad host refused", cs["nut"]["host"] == "127.0.0.1", cs["nut"]["host"])
env.cgi("POST", "m=settings", {"profile": {"installed": "2024-03", "roomTemp": 28}, "nut": {"port": Env.port, "pollSeconds": 2}})
st = env.wait(lambda s: s["state"]["health"]["ageSource"] == "installed", 10)["state"]
check("install date entered takes over", st["health"]["ageSource"] == "installed")
check("heat advice at 28 °C", any(a["code"] == "heat" for a in st["advice"]), str([a["code"] for a in st["advice"]]))

print("commands: only what the app allows")
code, r = env.cgi("POST", "m=beeper", {"command": "load.off"})
check("load.off refused", not r.get("ok"), str(r))
code, r = env.cgi("POST", "m=beeper", {"command": "beeper.mute"})
st = env.wait(lambda s: s["state"]["ups"]["beeper"] == "muted", 10)["state"]
check("beeper muted through the driver socket", r.get("ok") and st["ups"]["beeper"] == "muted", str(r))
check("alarm can be turned back on", st["can"].get("beeperOn") == "beeper.enable", str(st["can"]))
code, r = env.cgi("POST", "m=beeper", {"command": "beeper.enable"})
st = env.wait(lambda s: s["state"]["ups"]["beeper"] == "enabled", 10)["state"]
check("beeper back on through the driver socket", r.get("ok") and st["ups"]["beeper"] == "enabled", str(r))
check("nothing else reached the UPS", "load.off" not in env.fake() and "shutdown" not in env.fake(), env.fake())

print("quick test")
code, r = env.cgi("POST", "m=test", {"kind": "quick"})
check("started", r.get("ok"), str(r))
st = env.wait(lambda s: not s["state"]["test"]["active"], 40)["state"]
last = st["tests"][-1]
check("passed, read back from ups.test.result", last["kind"] == "quick" and last["result"] == "passed", str(last))
env.close()

print("coexistence: deep test governed by the charge, not by DSM's Safe Mode time")
env = Env(synoinfo=None)
st = env.state()["state"]
check("deep test possible without reading DSM's settings", st["can"]["deep"] == "", str(st["can"]))
check("quick test possible", st["can"]["quick"] == "", str(st["can"]))
env.close()

print("safe deep test stops at the floor")
env = Env(speed=30)
code, r = env.cgi("POST", "m=test", {"kind": "deep", "floor": 70})
check("started", r.get("ok"), str(r))
s = env.wait(lambda s: s["state"]["test"].get("onBattery"), 15)["state"]
check("on battery, resistance measured at the step", s["test"]["onBattery"] and s["test"]["ir"] and 200 < s["test"]["ir"] < 450, str(s["test"].get("ir")))
st = env.wait(lambda s: not s["state"]["test"]["active"], 90)["state"]
last = st["tests"][-1]
check("ended at the floor and back on utility", last["reason"] == "floor" and last["result"] == "passed" and 62 <= last["chargeEnd"] <= 71 and st["ups"]["online"], str(last))
check("curve kept for the chart", len(last.get("curve") or []) > 3)
check("resistance baseline set from the first test", st["battery"].get("irBaseline") == last["ir"], str(st["battery"]))
check("test seen as a test, not as an outage", not any(ev["code"] == "onBattery" for ev in st["events"]) and "onBattery" not in env.notifications(), env.notifications())
env.close()

print("safe deep test never goes near the UPS's low-battery level")
env = Env(speed=30, charge_low=55)
code, r = env.cgi("POST", "m=test", {"kind": "deep", "floor": 40})
check("started", r.get("ok"), str(r))
s = env.wait(lambda s: s["state"]["test"].get("active"), 10)["state"]
check("floor raised to 65 % (UPS low battery 55 % + 10)", s["test"].get("floor") == 65, str(s["test"].get("floor")))
st = env.wait(lambda s: s["state"]["tests"] and not s["state"]["test"]["active"], 120)["state"]
last = st["tests"][-1] if st.get("tests") else {}
check("stopped at the raised floor, well above low battery", last.get("reason") == "floor" and 56 <= last.get("chargeEnd", 0) <= 66, str(last))
check("no low-battery event during the test", not any(e["code"] == "lowBattery" for e in st["events"]), str([e["code"] for e in st["events"]]))
env.close()

print("stop by the administrator")
env = Env(speed=2)
env.cgi("POST", "m=test", {"kind": "deep"})
env.wait(lambda s: s["state"]["test"].get("onBattery"), 15)
env.cgi("POST", "m=stoptest", {})
st = env.wait(lambda s: not s["state"]["test"]["active"], 30)["state"]
check("stopped, recorded as aborted by the user", st["tests"][-1]["reason"] == "user" and st["tests"][-1]["result"] == "aborted", str(st["tests"][-1]))
check("test.battery.stop sent", "test.battery.stop -> 0" in env.fake())
env.close()

print("outage")
env = Env(speed=1, outage_at=3)
st = env.wait(lambda s: any(e["code"] == "powerRestored" for e in s["state"]["events"]), 50)["state"]
codes = [e["code"] for e in st["events"]]
check("on battery then restored, as events", "onBattery" in codes and "powerRestored" in codes, str(codes))
check("DSM notifications sent", "onBattery" in env.notifications() and "powerRestored" in env.notifications(), env.notifications())
check("transfer counted for the last 24 h", st["transfers24h"] == 1, str(st["transfers24h"]))
env.close()
env = Env(speed=1, outage_at=3, no_reason=True)   # DSM's NUT 2.7.4 APC driver: no input.transfer.reason
st = env.wait(lambda s: any(i["type"] == "outage" for i in s["state"]["incidents"]["recent"]), 50)["state"]
o = [i for i in st["incidents"]["recent"] if i["type"] == "outage"][0]
check("cause read from the input voltage when the driver gives none: power cut", o.get("reason") == "blackout" and o.get("reasonGuessed") is True, str(o))
check("battery resistance measured at the transfer, as a deep test does", isinstance(o.get("ir"), (int, float)) and 5 <= o["ir"] <= 2000, str(o.get("ir")))
check("and it feeds the resistance trend", len(st["health"]["irTrend"]) >= 1, str(st["health"]["irTrend"]))
env.close()

print("new battery")
env = Env()
code, r = env.cgi("POST", "m=newbattery", {"date": "2026-12-01", "setUps": True})
check("recorded and battery.date written to the UPS", r.get("ok") and r.get("upsDate"), str(r))
st = env.wait(lambda s: s["state"]["ups"]["batteryDate"] == "12/01/26", 70)["state"]
check("UPS now reports 12/01/26 (its own format)", st["ups"]["batteryDate"] == "12/01/26", st["ups"]["batteryDate"])
check("install date in the profile follows", env.state()["settings"]["profile"]["installed"] == "2026-12")
env.close()

print("power incidents: sag, surge, frequency")
env = Env(incidents=["sag@3:8", "swell@15:8", "freq@27:8"], settings={"alerts": {"frequency": True}})
st = env.wait(lambda s: len(s["state"]["incidents"]["recent"]) >= 3, 60)["state"]
inc = {i["type"]: i for i in st["incidents"]["recent"]}
check("sag recorded with its lowest voltage and the AVR boost", "sag" in inc and inc["sag"]["min"] <= 198 and inc["sag"].get("avrS", 0) > 0 and inc["sag"]["unit"] == "V", str(inc.get("sag")))
check("surge recorded with its highest voltage and the AVR trim", "swell" in inc and inc["swell"]["max"] >= 260 and inc["swell"].get("avrS", 0) > 0, str(inc.get("swell")))
check("frequency incident recorded (47.8 Hz vs 50 ± 1)", "frequency" in inc and inc["frequency"]["min"] == 47.8 and inc["frequency"]["nominal"] == 50, str(inc.get("frequency")))
check("durations measured", all(4 <= inc[k]["durationS"] <= 16 for k in inc), str({k: inc[k]["durationS"] for k in inc}))
check("each one in the event log", {"sag", "swell", "frequency"} <= {e["code"] for e in st["events"]}, str([e["code"] for e in st["events"]]))
check("frequency alert sent through DSM", "frequencyOut" in env.notifications(), env.notifications())
_, r = env.cgi(query="m=incidents")
check("incidents API returns them from disk", {"sag", "swell", "frequency"} <= {i["type"] for i in r["incidents"]}, str(r)[:300])
# the minute in progress is not in the history yet: wait for the sag's minute to close
deadline = time.time() + 75
while True:
    _, h = env.cgi(query="m=history&max=2000")
    if any(0 < p[3] <= 198 for p in h["points"]) or time.time() > deadline:
        break
    time.sleep(2)
cols = h["columns"]
pts = h["points"]
check("history API: per-minute rows with frequency and AVR columns", "hzMin" in cols and "boostS" in cols and len(pts) >= 1, str(cols))
check("history API: energy used, minutes and peak power over the period", h.get("energyWh", 0) > 0 and h.get("energyMinutes", 0) >= 1 and 50 < h.get("peakW", 0) < 200,
      str({k: h.get(k) for k in ("energyWh", "energyMinutes", "peakW")}))
check("history API: the sag's minimum voltage is in the rows", min([p[cols.index("inMin")] for p in pts if p[cols.index("inMin")] > 0] or [999]) <= 198, str(pts)[:300])
env.close()

print("Eaton Ellipse ECO 650, as DSM 7.4.1 shows it on the DS920+")
env = Env(profile="eaton", outage_at=8, synoinfo=None)
st = env.state()["state"]
u = st["ups"]
check("read: model, charge, runtime; missing values left empty", u["model"] == "Ellipse ECO 650" and u["charge"] == 100 and u["inV"] is None and u["battV"] is None, str(u)[:300])
check("tests not offered by this UPS: not_supported", st["can"]["quick"] == "not_supported" and st["can"]["deep"] == "not_supported", str(st["can"]))
check("no deep-test tip, runtime advice without a load figure", not any(a["code"] == "tipDeep" for a in st["advice"])
      and any(a["code"] == "runtimeOk" and a["args"][1] is None for a in st["advice"]), str(st["advice"]))
check("floor kept 10 points above its low battery (20 %)", st["floorMin"] == 30, str(st["floorMin"]))
st = env.wait(lambda s: any(i["type"] == "outage" for i in s["state"]["incidents"]["recent"]), 70)["state"]
out = [i for i in st["incidents"]["recent"] if i["type"] == "outage"]
check("outage recorded without input voltage", out and out[0]["durationS"] >= 20 and out[0]["chargeStart"] == 100, str(out))
check("no sag or surge invented", not any(i["type"] in ("sag", "swell") for i in st["incidents"]["recent"]))
ol = u.get("outlets") or []
check("outlet groups: Main and the two PowerShare outlets, none ECO-controlled", [o["desc"] for o in ol] == ["Main Outlet", "PowerShare Outlet 1", "PowerShare Outlet 2"]
      and not any(o["eco"] for o in ol) and ol[2]["status"] == "on", str(ol))
check("Ellipse ECO: outlet.power read as the energy-saving threshold, not as a measurement", u.get("ecoThresholdVA") == 25 and "va" not in ol[0], str((u.get("ecoThresholdVA"), ol[:1])))
_, n = env.cgi(query="m=nut")
check("NUT descriptions: empty rather than 'Description unavailable'", all(v.get("desc", "") != "Description unavailable" for v in n["nut"]["vars"]))
env.close()

print("Ellipse ECO energy saving: PowerShare 2 cut by the UPS")
env = Env(profile="eaton", synoinfo=None, extra=["--eaton-eco", "yes", "--eaton-outlet2-off-at", "5"])
st = env.state()["state"]
check("ECO-controlled outlet reported", st["ups"]["outlets"][2]["eco"] is True and not st["ups"]["outlets"][1]["eco"], str(st["ups"]["outlets"]))
st = env.wait(lambda s: any(e["code"] == "outletOff" for e in s["state"]["events"]), 20)["state"]
ev = [e for e in st["events"] if e["code"] == "outletOff"]
check("outlet switched off by the UPS: warning event with its name", ev and ev[0]["level"] == "warning" and ev[0]["args"][0] == "PowerShare Outlet 2" and ev[0]["args"][1] is True, str(ev))
check("nothing sent to the UPS for it", "SET" not in env.fake() and "INSTCMD" not in env.fake(), env.fake()[-300:])
env.close()

print("energy price setting")
env = Env(daemon=False)
_, r = env.cgi("POST", "m=settings", {"power": {"price": -3, "currency": "EUR\u0001xxxxxxxx"}})
pw = r.get("settings", {}).get("power", {})
check("price bounded at 0, currency printable and short", pw.get("price") == 0 and pw.get("currency") == "EURxxx", str(pw))
_, r = env.cgi("POST", "m=settings", {"power": {"price": 0.25167, "currency": "ab€€"}})
check("price kept to 4 decimals, currency not cut inside a character", r["settings"]["power"]["price"] == 0.2517 and r["settings"]["power"]["currency"] == "ab€", str(r["settings"]["power"]))
env.close()

print("restart in the middle of a minute")
t0 = int(time.time()) // 60 * 60
day = time.strftime("%Y-%m-%d", time.localtime(t0))
def saved_minute(env):
    d = env.var / "history" / "minutes"
    d.mkdir(parents=True)
    (d / (day + ".csv")).write_text("%d,0.0,230.0,229.0,231.0,100,2156,27.10,0,50.00,49.90,50.10,230.0,0,0,0\n" % t0)
env = Env(prepare=saved_minute)
time.sleep(3)
env.procs[1].terminate(); env.procs[1].wait(10)
rows = [l for l in (env.var / "history" / "minutes" / (day + ".csv")).read_text().splitlines() if l.startswith(str(t0) + ",")]
check("a minute saved before the restart is not written twice", len(rows) == 1, str(rows))
env.close()

print("guided unplug test: a UPS without test commands (Eaton Ellipse ECO)")
env = Env(profile="eaton", speed=30, unplug=True, settings={"profile": {"loadW": 30}})
st = env.state()["state"]
check("offered when the UPS has no test command", st["can"]["deep"] == "not_supported" and st["can"]["unplug"] == "", str(st["can"]))
check("NAS power from the profile when the UPS reads 0 W", st["ups"]["loadW"] == 30 and st["ups"]["loadSource"] == "profile", str(st["ups"].get("loadW")))
check("no SoH from the UPS's runtime when the load is the one entered (Ellipse ECO: SoH 22 % otherwise)",
      st["health"]["soh"] is None and st["health"]["runtime100"] is None and not any(a["code"] == "replaceNow" for a in st["advice"]), str((st["health"]["soh"], [a["code"] for a in st["advice"]])))
code, r = env.cgi("POST", "m=test", {"kind": "unplug", "floor": 70})
check("started without any command to the UPS", r.get("ok") and "INSTCMD" not in env.fake(), str(r))
env.wall.touch()   # the administrator unplugs the UPS
s = env.wait(lambda s: s["state"]["test"].get("onBattery"), 15)["state"]
check("discharge followed once unplugged", s["test"].get("onBattery"), str(s["test"]))
s = env.wait(lambda s: "plugBack" in env.notifications(), 120)["state"]
check("asked to plug the UPS back in at the floor", "plugBack" in env.notifications() and s["test"].get("stopping"), env.notifications())
env.wall.unlink()   # plugged back
st = env.wait(lambda s: not s["state"]["test"]["active"], 30)["state"]
last = st["tests"][-1] if st["tests"] else {}
check("recorded as a passed guided test", last.get("kind") == "unplug" and last.get("result") == "passed" and last.get("reason") == "floor" and 60 <= last.get("chargeEnd", 0) <= 71, str(last))
check("discharge speed kept, first test becomes the baseline", last.get("pctPerMin", 0) > 0 and st["battery"].get("unplugBaseline") == last["pctPerMin"], str(last) + str(st["battery"]))
check("not counted as an outage", "onBattery" not in env.notifications(), env.notifications())
env.close()
env = Env(profile="eaton", unplug=True)
code, r = env.cgi("POST", "m=test", {"kind": "unplug"})
time.sleep(1)
code, r2 = env.cgi("POST", "m=stoptest", {})
st = env.wait(lambda s: not s["state"]["test"]["active"], 10)["state"]
check("stopped before unplugging: nothing to plug back", r.get("ok") and r2.get("ok") and st["tests"] and st["tests"][-1]["reason"] == "user" and "plugBack" not in env.notifications(), str(r) + str(st["tests"][-1:]))
env.close()

print("retention of the history (days chosen by the user)")
def old_files(env):
    m = env.var / "history" / "minutes"
    m.mkdir(parents=True)
    old, now = time.time() - 10 * 86400, time.time()
    (m / time.strftime("%Y-%m-%d.csv", time.localtime(old))).write_text("%d,10,230,229,231,100,3000,27.2,0\n" % old)
    (m / time.strftime("%Y-%m-%d.csv", time.localtime(now))).write_text("%d,10,230,229,231,100,3000,27.2,0\n" % (now - 120))
    (env.var / "history" / "incidents.jsonl").write_text(json.dumps({"type": "sag", "start": old, "end": old + 5}) + "\n" +
                                                         json.dumps({"type": "sag", "start": now - 600, "end": now - 590}) + "\n")
    (env.var / "events.json").write_text(json.dumps([{"t": old, "level": "info", "code": "linkRestored", "args": []},
                                                     {"t": now - 60, "level": "info", "code": "linkRestored", "args": []}]))
env = Env(settings={"history": {"days": 2}}, prepare=old_files)
files = sorted(os.listdir(env.var / "history" / "minutes"))
check("minute files older than 2 days removed, recent kept", len(files) == 1 and files[0] == time.strftime("%Y-%m-%d.csv"), str(files))
check("old incidents removed", len((env.var / "history" / "incidents.jsonl").read_text().splitlines()) == 1)
check("old events removed", len(env.state()["state"]["events"]) == 1, str(env.state()["state"]["events"]))
code, r = env.cgi("POST", "m=settings", {"history": {"days": 999}, "nut": {"port": Env.port, "pollSeconds": 2}})
check("retention capped at 1 year", r["settings"]["history"]["days"] == 365, str(r["settings"]["history"]))
code, r = env.cgi("POST", "m=settings", {"nut": {"port": Env.port, "pollSeconds": 2}})
check("1 month by default", r["settings"]["history"]["days"] == 30, str(r["settings"]["history"]))
env.close()

print("debug log and diagnostic bundle (beta)")
env = Env()
env.cgi("POST", "m=test", {"kind": "quick"})
env.wait(lambda s: s["state"]["tests"], 40)
dbg = (env.var / "debug.log").read_text()
check("debug log on by default: environment, NUT, snapshot", "[env] UPS Insight" in dbg and "[nut] connected" in dbg and "[snapshot]" in dbg, dbg[:400])
check("debug log follows the test and the command", "[test] start quick" in dbg and "[command] INSTCMD test.battery.start.quick -> OK" in dbg and "[test] done" in dbg, dbg[-600:])
check("status changes traced", "[vars] ups.status: OL -> OB" in dbg or "ups.status: OL" in dbg, dbg[-600:])
e = dict(env.env, REQUEST_METHOD="GET", QUERY_STRING="m=diag", CONTENT_LENGTH="0")
bundle = subprocess.run([UPSI, "cgi"], capture_output=True, env=e).stdout.decode()
check("diagnostic bundle: a text download with every section", "Content-Disposition: attachment" in bundle and all(x in bundle for x in
      ["===== state.json", "===== nut.json", "===== debug.log", "===== upsi.log", "===== DSM UPS settings", "===== history files", "===== commands to the UPS"]), bundle[:300])
check("serial number masked", "4B2304P12345" not in bundle and "***2345" in bundle)
code, r = env.cgi("POST", "m=settings", {"history": {"debug": False}, "nut": {"port": Env.port, "pollSeconds": 2}})
time.sleep(1)
size = (env.var / "debug.log").stat().st_size
time.sleep(5)
check("debug log can be turned off", r["settings"]["history"]["debug"] is False and (env.var / "debug.log").stat().st_size == size)
check("storage usage reported", env.cgi()[1]["storage"]["debugBytes"] > 0)
env.close()

print("privilege split (started as root, as by systemd)")
if os.geteuid() == 0:
    subprocess.run(["useradd", "-M", "upsipkg"], capture_output=True)
    env = Env(daemon=False)
    env.dir.chmod(0o755)   # mkdtemp is root-only; the package folders on DSM are not
    os.system("chown -R upsipkg %s" % env.var)
    # the driver socket belongs to root, as on DSM
    os.system("chmod 700 %s" % (env.dir / "state"))
    p = subprocess.Popen([UPSI, "daemon", "--var", str(env.var)], env=env.env)
    env.procs.append(p)
    s = env.wait(lambda s: s["state"]["nut"]["connected"], 10)
    check("monitor reads the UPS as the service account", s.get("state", {}).get("nut", {}).get("connected"))
    time.sleep(1)
    ps = subprocess.run(["ps", "-o", "pid=,user=,args=", "-C", "upsi"], capture_output=True, text=True).stdout
    users = sorted(l.split()[1] for l in ps.splitlines() if "daemon" in l)
    check("helper root, monitor as the service account", users == ["root", "upsipkg"], ps)
    mon = [l.split()[0] for l in ps.splitlines() if "upsipkg" in l]
    caps = open("/proc/%s/status" % mon[0]).read() if mon else ""
    capeff = [l.split()[1] for l in caps.splitlines() if l.startswith(("CapEff", "CapPrm", "CapBnd"))]
    check("monitor has no capability at all", capeff and all(int(c, 16) == 0 for c in capeff), str(capeff))
    helper = [l.split()[0] for l in ps.splitlines() if l.split()[1] == "root"]
    hcaps = [l.split()[1] for l in open("/proc/%s/status" % helper[0]).read().splitlines() if l.startswith("CapEff")] if helper else []
    check("helper keeps only DAC_OVERRIDE and KILL", hcaps and int(hcaps[0], 16) == (1 << 1) | (1 << 5), str(hcaps))
    code, r = env.cgi("POST", "m=beeper", {"command": "beeper.mute"})
    check("command reaches the root-owned driver socket through the helper", r.get("ok"), str(r))
    dp = s.get("state", {}).get("nut", {}).get("driverProbe") or {}
    check("the monitor checked the root-owned driver socket through the helper", dp.get("ok") is True, str(dp))
    log = (env.var / "upsi.log").read_text()
    check("helper logged it", "helper" in log and "beeper.mute -> OK" in log, log[-400:])
    check("the check was a PING through the helper", "PING ups -> OK" in log, log[-600:])
    check("monitor can write the log", "[daemon" in log and "started" in log, log[-400:])
    p.terminate(); p.wait(10)
    check("stops on SIGTERM", p.returncode is not None)
    env.close()
else:
    print("  skip (not root)")

print("root monitor takes over from the one the package started (DSM Task Scheduler route)")
if os.geteuid() == 0:
    env = Env(daemon=False)
    env.dir.chmod(0o755)
    os.system("chown -R upsipkg %s" % env.var)
    os.system("chmod 700 %s" % (env.dir / "state"))
    e = dict(env.env)
    e.pop("UPSI_RUN")   # as on the NAS: the package account uses var/run, root /run/upsinsight
    pkg = subprocess.Popen(["setpriv", "--reuid", "upsipkg", "--regid", "upsipkg", "--clear-groups", UPSI, "daemon", "--var", str(env.var)], env=e)
    env.procs.append(pkg)
    for _ in range(20):
        if (env.var / "run" / "daemon.pid").exists(): break
        time.sleep(0.5)
    root = subprocess.Popen([UPSI, "daemon", "--var", str(env.var)], env=e)
    env.procs.append(root)
    try:
        pkg.wait(40)
    except subprocess.TimeoutExpired:
        pass
    time.sleep(3)
    log = (env.var / "upsi.log").read_text()
    check("the package's monitor stopped", pkg.returncode == 0, str(pkg.returncode) + log[-800:] + str(list((env.var / "run").iterdir()) if (env.var / "run").exists() else "no var/run"))
    check("root service took over, with its helper", root.poll() is None and "taking over" in log and "[helper" in log, log[-600:])
    shutil.rmtree("/run/upsinsight", ignore_errors=True)
    env.close()
else:
    print("  skip (not root)")

print("upsi root: the DSM Task Scheduler task (watcher, fingerprint, takeover)")
if os.geteuid() == 0:
    import hashlib, signal
    env = Env(daemon=False)
    env.dir.chmod(0o755)
    os.system("chmod 700 %s" % (env.dir / "state"))
    pkgd = env.dir / "pkg"
    (pkgd / "target" / "bin").mkdir(parents=True)
    (pkgd / "conf" / "systemd").mkdir(parents=True)
    binp = pkgd / "target" / "bin" / "upsi"
    shutil.copy(UPSI, binp)
    unit = pkgd / "conf" / "systemd" / "pkg-upsinsight-monitor.service"
    unit.write_text("[Unit]\n# upsi-sha256: %s\n" % hashlib.sha256(binp.read_bytes()).hexdigest())
    unit.chmod(0o644)
    (pkgd / "INFO").write_text('package="upsinsight"\n')
    (pkgd / "enabled").touch()
    (pkgd / "var").symlink_to(env.var)
    os.system("chown -R upsipkg %s %s" % (env.var, pkgd / "target"))   # as on DSM: the program belongs to the package account
    e = dict(env.env, UPSI_PKG=str(pkgd))
    e.pop("UPSI_RUN")
    pkg = subprocess.Popen(["setpriv", "--reuid", "upsipkg", "--regid", "upsipkg", "--clear-groups", str(binp), "daemon", "--var", str(pkgd / "var")], env=e)
    env.procs.append(pkg)
    for _ in range(20):
        if (env.var / "run" / "daemon.pid").exists(): break
        time.sleep(0.5)
    r = subprocess.run([str(binp), "root"], capture_output=True, text=True, env=e, timeout=20)
    check("the task returns at once, watcher started", r.returncode == 0 and r.stdout.startswith("OK UPS Insight root watcher started"), r.stdout + r.stderr)
    env.env = e
    st = env.wait(lambda s: s["state"]["nut"].get("route") == "helper", 45)
    log = (env.var / "upsi.log").read_text()
    check("commands to the UPS available through the root helper", st.get("state", {}).get("nut", {}).get("route") == "helper", log[-900:])
    check("the package's monitor handed over", "taking over" in log and "[root" in log, log[-600:])
    st = env.wait(lambda s: (s["state"]["nut"].get("rootTask") or {}).get("event") == "commands available", 20)
    rt = st.get("state", {}).get("nut", {}).get("rootTask") or {}
    check("its state is shown to the interface", rt.get("ok") is True and rt.get("event") == "commands available", str(rt))
    r = subprocess.run([str(binp), "root"], capture_output=True, text=True, env=e, timeout=20)
    check("running the task again changes nothing", r.returncode == 0 and "already running" in r.stdout, r.stdout)
    w = int((pkgd / "root.pid").read_text())
    os.kill(w, signal.SIGTERM)
    time.sleep(2)
    bad = binp.with_name("upsi.new")   # the package account replaces the program
    shutil.copy(binp, bad)
    with open(bad, "ab") as f:
        f.write(b"\0")
    os.replace(bad, binp)
    r = subprocess.run([str(binp), "root"], capture_output=True, text=True, env=e, timeout=20)
    check("a program that does not match the package fingerprint is never run as root",
          r.returncode == 1 and "does not match the package fingerprint" in r.stdout and not (pkgd / "root.pid").exists(), r.stdout)
    r = subprocess.run(["setpriv", "--reuid", "upsipkg", "--regid", "upsipkg", "--clear-groups", str(binp), "root"], capture_output=True, text=True, env=e)
    check("upsi root refuses without root", r.returncode == 1 and r.stdout.startswith("ERR"), r.stdout)
    for line in subprocess.run(["ps", "-eo", "pid=,args="], capture_output=True, text=True).stdout.splitlines():
        if str(binp) in line:
            try: os.kill(int(line.split()[0]), signal.SIGTERM)
            except OSError: pass
    time.sleep(1)
    shutil.rmtree("/run/upsinsight", ignore_errors=True)
    env.close()
else:
    print("  skip (not root)")

print("upsi cmd (diagnostic) and the driver socket")
r = subprocess.run([UPSI, "cmd", "INSTCMD", "ups", "load.off"], capture_output=True, text=True)
check("upsi cmd refuses what could cut the power", r.returncode == 2 and "ERR refused" in r.stdout, r.stdout)
r = subprocess.run([UPSI, "cmd", "SET", "ups", "battery.charge.low", "5"], capture_output=True, text=True)
check("upsi cmd refuses to change the UPS's settings", r.returncode == 2, r.stdout)
env = Env(daemon=False)
empty = env.dir / "empty"
empty.mkdir()
r = subprocess.run([UPSI, "cmd", "probe", "ups"], capture_output=True, text=True, env=dict(os.environ, UPSI_DRIVER_DIRS=str(empty)))
check("driver socket found through /proc/net/unix when it is in none of the known folders (DSM 7.4.1)",
      r.returncode == 0 and r.stdout.strip() == "OK " + str(env.dir / "state" / "usbhid-ups-ups"), r.stdout)
env.close()
import socket, threading
abs_srv = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
abs_srv.bind("\0upsi-test/usbhid-ups-abs")
abs_srv.listen(1)
def pong():
    c, _ = abs_srv.accept()
    if b"PING" in c.recv(100): c.sendall(b"PONG\n")
    c.close()
threading.Thread(target=pong, daemon=True).start()
r = subprocess.run([UPSI, "cmd", "probe", "abs"], capture_output=True, text=True, env=dict(os.environ, UPSI_DRIVER_DIRS="/nonexistent"))
check("abstract driver socket reached too", r.returncode == 0 and r.stdout.strip() == "OK @upsi-test/usbhid-ups-abs", r.stdout)
abs_srv.close()

print("APC factory default battery.date")
env = Env(batt_date="2001/09/25")
h = env.wait(lambda s: s["state"]["health"].get("ageSource"), 10)["state"]["health"]
check("2001/09/25, older than the UPS, ignored: age from battery.mfr.date", h["ageSource"] == "battery.mfr.date" and h["ageStart"] == "2024/01/10", str((h["ageSource"], h["ageStart"])))
env.close()

if len(sys.argv) > 2:
    print("stable build (BETA=0): no diagnostic file, no debug log")
    UPSI = os.path.abspath(sys.argv[2])
    env = Env()
    s = env.wait(lambda s: s["state"]["nut"]["connected"], 10)
    check("state says stable", s.get("beta") is False, str(s.get("beta")))
    check("debug log forced off", s["settings"]["history"]["debug"] is False)
    code, r = env.cgi("POST", "m=settings", dict(s["settings"], history={"days": 30, "debug": True}))
    check("debug log cannot be turned on", env.state()["settings"]["history"]["debug"] is False)
    e = dict(env.env, REQUEST_METHOD="GET", QUERY_STRING="m=diag", CONTENT_LENGTH="0")
    out = subprocess.run([UPSI, "cgi"], capture_output=True, env=e).stdout.decode()
    check("no diagnostic file", "Content-Disposition" not in out and "upsi.log" not in out, out[:200])
    time.sleep(2)
    check("no debug.log written", not (env.var / "debug.log").exists())
    env.close()

print("\n%d failure(s)" % len(failures) if failures else "\nall tests passed")
sys.exit(1 if failures else 0)
