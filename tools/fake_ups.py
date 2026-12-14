#!/usr/bin/env python3
"""Simulated UPS for development: an APC Back-UPS Pro 900 behind NUT's usbhid-ups.

Speaks the two protocols UPS Insight uses:
  - upsd's network protocol (TCP, default 127.0.0.1:3493): VER, LIST UPS/VAR/RW/CMD/CLIENT/ENUM/RANGE,
    GET VAR/DESC/CMDDESC/TYPE (docs/net-protocol.txt of NUT);
  - the driver socket (<dir>/usbhid-ups-<ups>): NOBROADCAST, PING, INSTCMD and SET with TRACKING
    (drivers/dstate.c of NUT 2.8).

The variable set is what usbhid-ups exposes for this model (drivers/apc-hid.c). Variable and
command descriptions are read from NUT's data/cmdvartab when upstream/nut is present, as the
real upsd does.

Battery physics, simple but consistent: energy drawn at the load's power through an 85 %
inverter, open-circuit voltage following charge, a resistive drop under load, float charge
at 27.2 V on utility. Quick and deep tests, beeper and battery.date behave as on the UPS.

usage: fake_ups.py [--port 3493] [--sockdir DIR] [--speed N] [--outage-at SECONDS]
                   [--incident KIND@SECONDS[:DURATION]]... [--charge-low PERCENT]
  --speed N     simulated seconds per real second (discharge, charge, tests)
  --incident    power-quality incident on utility, real seconds after start (default 12 s long):
                sag (196 V, AVR boost), swell (262 V, AVR trim), freq (47.8 Hz)
  --charge-low  battery.charge.low the UPS reports (default 10)
  --profile     apc (default) or eaton: an Eaton Ellipse ECO 650 as DSM 7.4's NUT shows it
                (MGE HID: no input or battery voltage, no frequency, load 0, no test command)
"""
import argparse, math, os, random, socket, socketserver, threading, time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
UPS = "ups"
LOCK = threading.Lock()


class Sim:
    def __init__(self, speed):
        self.speed = speed
        self.charge = 100.0
        self.ob = False
        self.test = None            # None, "quick", "deep"
        self.test_until = 0
        self.result = "Done and passed"
        self.beeper = "enabled"
        self.batt_date = "03/14/24"
        self.load_w = 97.0
        self.in_v = 231.0
        self.utility = True
        self.ir = 0.041             # ohm, pack
        self.energy_wh = 70.0       # what the pack delivers to the load from 100 % (≈ 43 min at 97 W)
        self.last = time.time()
        self.t_sim = 0.0
        self.clients = ["127.0.0.1", "192.168.1.20", "192.168.1.31"]
        self.charge_low = 10
        self.profile = "apc"
        self.effects = {}           # kind -> real time it ends
        self.outlet2 = "on"         # Eaton profile: PowerShare 2 status, and whether energy saving controls it
        self.eco2 = "no"

    def step(self):
        now = time.time()
        dt = (now - self.last) * self.speed
        self.last = now
        self.t_sim += dt
        # load: a slow daily wave around 97 W, a little noise
        self.load_w = 97 + 8 * math.sin(self.t_sim / 3600 * math.pi / 12) + random.uniform(-2, 2)
        self.in_v = (231 + random.uniform(-1.5, 1.5)) if self.utility else 0.0
        self.hz = 50.0 + random.uniform(-0.05, 0.05) if self.utility else 0.0
        self.effects = {k: v for k, v in self.effects.items() if v > now}
        if self.utility and "sag" in self.effects:
            self.in_v = 196.0 + random.uniform(-1, 1)
        if self.utility and "swell" in self.effects:
            self.in_v = 262.0 + random.uniform(-1, 1)
        if self.utility and "freq" in self.effects:
            self.hz = 47.8
        if self.test == "quick" and self.t_sim >= self.test_until:
            self.test, self.ob, self.result = None, False, "Done and passed"
        on_batt = self.ob or not self.utility
        if on_batt:
            self.charge = max(0.0, self.charge - self.load_w * dt / 3600 / self.energy_wh * 100)
            if self.test == "deep" and self.charge <= 25:          # the UPS ends a deep test by itself
                self.test, self.ob, self.result = None, False, "Done and passed"
        else:
            self.charge = min(100.0, self.charge + dt / 60 * 0.8)  # 0.8 %/min

    def flags(self):
        on_batt = self.ob or not self.utility
        f = ["OB", "DISCHRG"] if on_batt else ["OL"] + (["CHRG"] if self.charge < 99.5 else [])
        if not on_batt and "sag" in self.effects:
            f.append("BOOST")
        if not on_batt and "swell" in self.effects:
            f.append("TRIM")
        if on_batt and (self.charge <= 10 or self.runtime() < 120):
            f.append("LB")
        return " ".join(f)

    def volts(self):
        if not (self.ob or not self.utility):
            return 27.2 if self.charge >= 99.5 else 27.6
        ocv = 24.4 + 1.6 * self.charge / 100                       # 2 blocks, 12.2–13.0 V with surface charge
        amps = self.load_w / (0.85 * ocv)
        return ocv - amps * self.ir                                # ≈ 25.8 V at 97 W from full

    def runtime(self):
        return int(self.charge / 100 * self.energy_wh / max(self.load_w, 1) * 3600)

    def vars(self):
        self.step()
        v = {
            "battery.charge": "%d" % round(self.charge), "battery.charge.low": "%d" % self.charge_low, "battery.charge.warning": "50",
            "battery.date": self.batt_date, "battery.mfr.date": "2024/01/10", "battery.runtime": "%d" % self.runtime(),
            "battery.runtime.low": "120", "battery.type": "PbAc", "battery.voltage": "%.1f" % self.volts(),
            "battery.voltage.nominal": "24.0", "device.mfr": "American Power Conversion", "device.model": "Back-UPS RS 900G",
            "device.serial": "4B2304P12345", "device.type": "ups", "driver.name": "usbhid-ups",
            "driver.parameter.pollfreq": "30", "driver.parameter.pollinterval": "5", "driver.parameter.port": "auto",
            "driver.parameter.synchronous": "auto", "driver.version": "2.8.2", "driver.version.data": "APC HID 0.100",
            "driver.version.internal": "0.52", "driver.version.usb": "libusb-1.0.26 (API: 0x1000109)",
            "input.sensitivity": "medium", "input.transfer.high": "282", "input.transfer.low": "176",
            "input.transfer.reason": "input voltage out of range", "input.voltage": "%.1f" % self.in_v,
            "input.voltage.nominal": "230", "input.frequency": "%.1f" % self.hz,
            "output.voltage": "%.1f" % (self.in_v if self.utility and not self.ob else 230.0), "output.frequency": "50.0",
            "ups.beeper.status": self.beeper, "ups.delay.shutdown": "20", "ups.firmware": "879.L4 .I", "ups.firmware.aux": "L4 ",
            "ups.load": "%d" % round(self.load_w / 540 * 100), "ups.mfr": "American Power Conversion", "ups.mfr.date": "2023/01/20",
            "ups.model": "Back-UPS Pro 900", "ups.productid": "0002", "ups.realpower.nominal": "540", "ups.serial": "4B2304P12345",
            "ups.status": self.flags(), "ups.test.result": "In progress" if self.test else self.result,
            "ups.timer.reboot": "0", "ups.timer.shutdown": "-1", "ups.vendorid": "051d",
        }
        if getattr(self, "no_reason", False):
            v.pop("input.transfer.reason", None)
        return self.eaton(v) if self.profile == "eaton" else v

    RW = {"battery.charge.low": ("NUMBER", None), "battery.runtime.low": ("NUMBER", None), "battery.date": ("STRING:8", None),
          "input.sensitivity": ("ENUM", ["low", "medium", "high"]), "input.transfer.high": ("RANGE NUMBER", [("256", "282")]),
          "input.transfer.low": ("RANGE NUMBER", [("176", "208")]), "ups.delay.shutdown": ("NUMBER", None)}
    CMDS = ["beeper.disable", "beeper.enable", "beeper.mute", "beeper.off", "beeper.on", "load.off", "load.off.delay",
            "shutdown.reboot", "shutdown.stop", "test.battery.start.deep", "test.battery.start.quick", "test.battery.stop"]

    EATON_CMDS = ["beeper.disable", "beeper.enable", "beeper.mute", "beeper.off", "beeper.on", "load.off", "load.off.delay",
                  "load.on", "load.on.delay", "shutdown.return", "shutdown.stayoff", "shutdown.stop"]

    def eaton(self, v):
        """Variables of an Eaton Ellipse ECO 650 read on a DS920+ with DSM 7.4.1 (2026-12-09)."""
        keep = {"battery.charge", "battery.runtime", "battery.type", "driver.name", "driver.parameter.pollfreq",
                "driver.parameter.pollinterval", "driver.parameter.port", "driver.parameter.synchronous",
                "ups.beeper.status", "ups.delay.shutdown", "ups.status", "ups.timer.shutdown", "ups.firmware"}
        out = {k: x for k, x in v.items() if k in keep}
        on_batt = self.ob or not self.utility
        out.update({"battery.charge.low": "20", "device.mfr": "EATON", "device.model": "Ellipse ECO 650", "device.serial": "000000000",
                    "device.type": "ups", "driver.version": "DSM7-4-90076-260709", "driver.version.data": "MGE HID 1.46",
                    "driver.version.internal": "0.47", "driver.version.usb": "libusb-0.1 (or compat)", "input.transfer.high": "264",
                    "input.transfer.low": "184", "outlet.desc": "Main Outlet", "outlet.id": "1", "outlet.power": "25", "outlet.switchable": "no",
                    "output.frequency.nominal": "50", "output.voltage": "230.0", "output.voltage.nominal": "230", "ups.delay.start": "30",
                    "ups.firmware": "02", "ups.load": "0", "ups.mfr": "EATON", "ups.model": "Ellipse ECO 650", "ups.power.nominal": "650",
                    "ups.productid": "ffff", "ups.realpower": "0", "ups.serial": "000000000", "ups.timer.start": "-1", "ups.vendorid": "0463",
                    "ups.status": "OB DISCHRG" if on_batt else "OL",
                    # PowerShare outlets; outlet.power above is the energy-saving threshold (VA), not a reading
                    "outlet.1.desc": "PowerShare Outlet 1", "outlet.1.id": "2", "outlet.1.status": "on", "outlet.1.switchable": "no",
                    "outlet.2.desc": "PowerShare Outlet 2", "outlet.2.id": "3", "outlet.2.status": self.outlet2, "outlet.2.switchable": self.eco2})
        return out

    def instcmd(self, cmd):
        if cmd not in self.CMDS:
            return 1
        on_util = self.utility and not self.ob
        if cmd == "test.battery.start.quick" and on_util:
            self.test, self.ob, self.test_until = "quick", True, self.t_sim + 8
        elif cmd == "test.battery.start.deep" and on_util:
            self.test, self.ob = "deep", True
        elif cmd == "test.battery.stop":
            if self.test:
                self.test, self.ob, self.result = None, False, "Aborted"
        elif cmd.startswith("beeper."):
            self.beeper = {"beeper.mute": "muted", "beeper.disable": "disabled", "beeper.off": "disabled"}.get(cmd, "enabled")
        elif cmd.startswith(("load.", "shutdown.")):
            return 3                                   # never simulated
        else:
            return 3
        return 0


def load_descriptions():
    var, cmd = {}, {}
    f = ROOT / "upstream" / "nut" / "data" / "cmdvartab"
    if f.exists():
        for line in f.read_text(errors="replace").splitlines():
            p = line.split(" ", 2)
            if len(p) == 3 and p[0] in ("VARDESC", "CMDDESC"):
                (var if p[0] == "VARDESC" else cmd)[p[1]] = p[2].strip().strip('"')
    return var, cmd


def q(s):
    return '"' + str(s).replace("\\", "\\\\").replace('"', '\\"') + '"'


class Upsd(socketserver.StreamRequestHandler):
    def handle(self):
        sim, (vdesc, cdesc) = self.server.sim, self.server.desc
        for raw in self.rfile:
            w = raw.decode(errors="replace").strip().split()
            out = []
            with LOCK:
                if not w:
                    continue
                if w[0] == "VER":
                    out = ["Network UPS Tools upsd 2.8.2 - http://www.networkupstools.org/"]
                elif w[:2] == ["LIST", "UPS"]:
                    out = ["BEGIN LIST UPS", "UPS %s %s" % (UPS, q("APC Back-UPS Pro 900")), "END LIST UPS"]
                elif w[0] == "LIST" and len(w) >= 3 and w[2] != UPS:
                    out = ["ERR UNKNOWN-UPS"]
                elif w[:2] == ["LIST", "VAR"]:
                    out = ["BEGIN LIST VAR ups"] + ["VAR ups %s %s" % (k, q(v)) for k, v in sorted(sim.vars().items())] + ["END LIST VAR ups"]
                elif w[:2] == ["LIST", "RW"]:
                    vv = sim.vars()
                    out = ["BEGIN LIST RW ups"] + ["RW ups %s %s" % (k, q(vv[k])) for k in sorted(sim.RW)] + ["END LIST RW ups"]
                elif w[:2] == ["LIST", "CMD"]:
                    out = ["BEGIN LIST CMD ups"] + ["CMD ups " + c for c in sim.CMDS] + ["END LIST CMD ups"]
                elif w[:2] == ["LIST", "CLIENT"]:
                    out = ["BEGIN LIST CLIENT ups"] + ["CLIENT ups " + c for c in sim.clients] + ["END LIST CLIENT ups"]
                elif w[:2] in (["LIST", "ENUM"], ["LIST", "RANGE"]) and len(w) == 4:
                    kind, values = w[1], (sim.RW.get(w[3]) or (None, None))[1]
                    rows = []
                    if kind == "ENUM" and values and isinstance(values[0], str):
                        rows = ["ENUM ups %s %s" % (w[3], q(x)) for x in values]
                    if kind == "RANGE" and values and isinstance(values[0], tuple):
                        rows = ["RANGE ups %s %s %s" % (w[3], q(a), q(b)) for a, b in values]
                    hdr = "%s ups %s" % (kind, w[3])
                    out = ["BEGIN LIST " + hdr] + rows + ["END LIST " + hdr]
                elif w[:2] == ["GET", "VAR"] and len(w) == 4:
                    vv = sim.vars()
                    out = ["VAR ups %s %s" % (w[3], q(vv[w[3]]))] if w[3] in vv else ["ERR VAR-NOT-SUPPORTED"]
                elif w[:2] == ["GET", "DESC"] and len(w) == 4:
                    out = ["DESC ups %s %s" % (w[3], q("Description unavailable" if sim.profile == "eaton" else vdesc.get(w[3], "Description unavailable")))]
                elif w[:2] == ["GET", "CMDDESC"] and len(w) == 4:
                    out = ["CMDDESC ups %s %s" % (w[3], q("Description unavailable" if sim.profile == "eaton" else cdesc.get(w[3], "Description unavailable")))]
                elif w[:2] == ["GET", "TYPE"] and len(w) == 4:
                    t = sim.RW.get(w[3], ("NUMBER" if w[3] in ("battery.charge", "ups.load") else "STRING:64", None))[0]
                    out = ["TYPE ups %s RW %s" % (w[3], t)] if w[3] in sim.RW else ["TYPE ups %s %s" % (w[3], t)]
                elif w[0] in ("INSTCMD", "SET", "USERNAME", "PASSWORD", "LOGIN"):
                    out = ["ERR ACCESS-DENIED"]               # as on DSM: no account with instcmds
                elif w[0] == "LOGOUT":
                    out = ["OK Goodbye"]
                else:
                    out = ["ERR UNKNOWN-COMMAND"]
            self.wfile.write(("\n".join(out) + "\n").encode())
            if w and w[0] == "LOGOUT":
                return


class Driver(socketserver.StreamRequestHandler):
    def handle(self):
        sim = self.server.sim
        for raw in self.rfile:
            w = raw.decode(errors="replace").strip().split()
            if not w:
                continue
            reply = None
            with LOCK:
                tracking = w[-1] if len(w) >= 3 and w[-2] == "TRACKING" else None
                if w[0] == "PING":
                    reply = "PONG"
                elif w[0] == "INSTCMD" and len(w) >= 2:
                    sim.step()
                    st = sim.instcmd(w[1])
                    print("fake-ups: INSTCMD %s -> %d" % (w[1], st), flush=True)
                    reply = "TRACKING %s %d" % (tracking, st) if tracking else None
                elif w[0] == "SET" and len(w) >= 3:
                    val = " ".join(w[2:-2] if tracking else w[2:]).strip('"')
                    st = 0 if w[1] == "battery.date" and len(val) == 8 else 2
                    if st == 0:
                        sim.batt_date = val
                    print("fake-ups: SET %s %s -> %d" % (w[1], val, st), flush=True)
                    reply = "TRACKING %s %d" % (tracking, st) if tracking else None
            if reply:
                self.wfile.write((reply + "\n").encode())


class TCP(socketserver.ThreadingTCPServer):
    allow_reuse_address = True
    daemon_threads = True


class Unix(socketserver.ThreadingUnixStreamServer):
    daemon_threads = True


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=3493)
    ap.add_argument("--sockdir", default="/tmp/upsi-fake/state")
    ap.add_argument("--speed", type=float, default=1.0)
    ap.add_argument("--unplug-file", default="", help="the UPS is unplugged from the wall while this file exists")
    ap.add_argument("--outage-at", type=float, default=0, help="simulated outage (30 s) after this many real seconds")
    ap.add_argument("--incident", action="append", default=[], help="sag|swell|freq@SECONDS[:DURATION]")
    ap.add_argument("--charge-low", type=int, default=10)
    ap.add_argument("--no-reason", action="store_true", help="no input.transfer.reason, as DSM's NUT 2.7.4 APC driver")
    ap.add_argument("--batt-date", default="", help="battery.date to report (APC factory default: 2001/09/25)")
    ap.add_argument("--profile", choices=["apc", "eaton"], default="apc")
    ap.add_argument("--eaton-eco", choices=["no", "yes"], default="no", help="eaton: energy saving controls PowerShare 2")
    ap.add_argument("--eaton-outlet2-off-at", type=float, default=0, help="eaton: PowerShare 2 goes off this many seconds after start")
    a = ap.parse_args()
    sim = Sim(a.speed)
    if a.batt_date:
        sim.batt_date = a.batt_date
    sim.no_reason = a.no_reason
    sim.charge_low = a.charge_low
    sim.profile = a.profile
    if a.profile == "eaton":
        sim.CMDS = Sim.EATON_CMDS
        sim.RW = {"battery.charge.low": ("STRING:5", None), "input.transfer.high": ("STRING:5", None),
                  "input.transfer.low": ("STRING:5", None), "ups.delay.shutdown": ("STRING:10", None),
                  "outlet.power": ("ENUM", ["10", "25", "60"]), "outlet.2.switchable": ("STRING:3", None),
                  "ups.delay.start": ("STRING:10", None)}
        sim.eco2 = a.eaton_eco
        if a.eaton_outlet2_off_at:
            def outlet_off(at=a.eaton_outlet2_off_at):
                time.sleep(at)
                with LOCK:
                    sim.outlet2 = "off"
            threading.Thread(target=outlet_off, daemon=True).start()
    for spec in a.incident:
        kind, _, when = spec.partition("@")
        at, _, dur = when.partition(":")

        def fire(kind=kind, at=float(at), dur=float(dur or 12)):
            time.sleep(at)
            with LOCK:
                sim.effects[kind] = time.time() + dur
        threading.Thread(target=fire, daemon=True).start()
    tcp = TCP(("127.0.0.1", a.port), Upsd)
    tcp.sim, tcp.desc = sim, load_descriptions()
    os.makedirs(a.sockdir, exist_ok=True)
    path = os.path.join(a.sockdir, "usbhid-ups-" + UPS)
    if os.path.exists(path):
        os.unlink(path)
    drv = Unix(path, Driver)
    drv.sim = sim
    threading.Thread(target=drv.serve_forever, daemon=True).start()
    if a.unplug_file:
        def wall():
            while True:
                plugged = not os.path.exists(a.unplug_file)
                with LOCK:
                    if sim.utility != plugged:
                        sim.step(); sim.utility = plugged
                time.sleep(0.2)
        threading.Thread(target=wall, daemon=True).start()
    if a.outage_at:
        def outage():
            time.sleep(a.outage_at)
            with LOCK:
                sim.step(); sim.utility = False
            time.sleep(30 / a.speed)
            with LOCK:
                sim.step(); sim.utility = True
        threading.Thread(target=outage, daemon=True).start()
    print("fake-ups: upsd on 127.0.0.1:%d, driver socket %s, speed x%g" % (a.port, path, a.speed), flush=True)
    tcp.serve_forever()


if __name__ == "__main__":
    main()
