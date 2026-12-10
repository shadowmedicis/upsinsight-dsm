#!/bin/sh
# Renders every section of the interface with demo data. Runs inside docker/uitest.Dockerfile.
#   docker run --rm -v "$PWD":/src upsi-dsm-uitest sh tools/screenshots.sh [outdir]
set -e
OUT=${1:-/src/build/screenshots}
mkdir -p "$OUT"
make -C /src/engine BUILD=/tmp/b DEV=1 -j8 >/dev/null
python3 /src/tools/dev_server.py /tmp/b/upsi 8765 --speed 30 &
SERVER=$!
sleep 4
shot() {
  chromium --headless=new --no-sandbox --disable-gpu --hide-scrollbars --window-size=1352,${3:-874} \
    --virtual-time-budget=8000 --screenshot="$OUT/$1.png" "http://localhost:8765/?$2" >/dev/null 2>&1
  echo "  $OUT/$1.png"
}
shot 1-overview "view=overview"
shot 2-health "view=health"
shot 10-power "view=power&range=30d"
shot 11-power-fr "view=power&range=30d&lang=fre"
shot 4-profile "view=profile"
shot 5-shutdown "view=profile&tab=Shutdown&h=1180" 1250
shot 6-nut "view=profile&tab=Nut"
shot 12-tests-nocmd "view=tests&nocmd=1&h=1000" 1070
shot 14-tests-unplug "view=tests&unplug=1&h=1000" 1070
shot 13-tests-nocmd-fr "view=tests&nocmd=1&lang=fre&h=1000" 1070
shot 7-overview-fr "view=overview&lang=fre"
shot 8-health-fr "view=health&lang=fre"
# a safe deep test (simulated UPS at x30): start, let it run, capture
curl -s -X POST -d '{"kind":"deep","floor":60}' 'http://localhost:8765/api.cgi?m=test'; echo
sleep 25
shot 3-tests-running "view=tests"
shot 9-tests-running-fr "view=tests&lang=fre"
sleep 60
shot 3b-tests-done "view=tests"
kill $SERVER
