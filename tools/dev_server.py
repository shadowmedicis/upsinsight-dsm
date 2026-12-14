#!/usr/bin/env python3
"""Development server for the UI harness (ui/dev/index.html).

Starts the simulated UPS (tools/fake_ups.py), seeds demo history (tools/mkdemo.py), runs the
monitoring daemon against them, serves ui/ and runs the web API as a real CGI.
The engine binary must be a DEV=1 build (authentication bypass for the harness).

usage: dev_server.py UPSI_BINARY [port] [--speed N] [--no-demo] [--no-daemon]
"""
import os, subprocess, sys, tempfile, shutil, time
from http.server import ThreadingHTTPServer, SimpleHTTPRequestHandler
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
import argparse
_ap = argparse.ArgumentParser()
_ap.add_argument("binary"); _ap.add_argument("port", nargs="?", type=int, default=8765)
_ap.add_argument("--fake", action="append", default=[], help="extra argument for fake_ups.py, e.g. --fake=--profile --fake=eaton")
_ap.add_argument("--speed", default="1"); _ap.add_argument("--no-demo", action="store_true"); _ap.add_argument("--no-daemon", action="store_true")
A = _ap.parse_args()
UPSI = os.path.abspath(A.binary)
PORT = A.port
SPEED = A.speed
NUT_PORT = str(PORT + 1000)   # simulated upsd
WORK = Path(tempfile.mkdtemp(prefix="upsi-dev-"))
ENV = dict(os.environ, UPSI_VAR=str(WORK / "var"), UPSI_RUN=str(WORK / "run"), UPSI_DEV_NOAUTH="1",
           UPSI_DRIVER_DIRS=str(WORK / "state"), UPSI_SYNOINFO=str(WORK / "synoinfo.conf"), UPSI_DEMO="1")


class Handler(SimpleHTTPRequestHandler):
    def __init__(self, *a, **k):
        super().__init__(*a, directory=str(ROOT / "ui"), **k)

    def translate_path(self, path):
        clean = path.split("?")[0]
        if clean == "/":
            return str(ROOT / "ui" / "dev" / "index.html")
        return super().translate_path(path)

    def cgi(self, body=b""):
        query = self.path.split("?", 1)[1] if "?" in self.path else ""
        env = dict(ENV, REQUEST_METHOD=self.command, QUERY_STRING=query, CONTENT_LENGTH=str(len(body)))
        out = subprocess.run([UPSI, "cgi"], input=body, capture_output=True, env=env).stdout
        head, _, payload = out.partition(b"\r\n\r\n")
        self.send_response(int(head.split()[1]))
        # pass the CGI's own headers through (JSON, or the diagnostic text download)
        for line in head.split(b"\r\n")[1:]:
            k, _, v = line.decode().partition(": ")
            if k.lower() in ("content-type", "content-disposition"):
                self.send_header(k, v)
        self.send_header("Content-Length", str(len(payload)))
        self.end_headers()
        self.wfile.write(payload)

    def do_GET(self):
        if self.path.startswith("/api.cgi"):
            return self.cgi()
        return super().do_GET()

    def do_POST(self):
        if self.path.startswith("/api.cgi"):
            return self.cgi(self.rfile.read(int(self.headers.get("Content-Length") or 0)))
        self.send_error(404)

    def log_message(self, *a):
        pass


def main():
    (WORK / "var").mkdir()
    procs = [subprocess.Popen([sys.executable, str(ROOT / "tools" / "fake_ups.py"), "--port", NUT_PORT,
                               "--sockdir", str(WORK / "state"), "--speed", SPEED] + A.fake)]
    if not A.no_demo:
        subprocess.run([sys.executable, str(ROOT / "tools" / "mkdemo.py"), str(WORK / "var")], check=True)
    settings = WORK / "var" / "settings.json"
    import json
    s = json.loads(settings.read_text()) if settings.exists() else {}
    s.setdefault("nut", {})["port"] = int(NUT_PORT)
    settings.write_text(json.dumps(s))
    time.sleep(0.5)
    if not A.no_daemon:
        procs.append(subprocess.Popen([UPSI, "daemon", "--var", str(WORK / "var")], env=ENV))
    try:
        print(f"http://localhost:{PORT}/  (data in {WORK}, simulated UPS on port {NUT_PORT}, speed x{SPEED})", flush=True)
        ThreadingHTTPServer(("0.0.0.0", PORT), Handler).serve_forever()
    finally:
        for p in procs:
            p.terminate()
        shutil.rmtree(WORK, ignore_errors=True)


if __name__ == "__main__":
    main()
