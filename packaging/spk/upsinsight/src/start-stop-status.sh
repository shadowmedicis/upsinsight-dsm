#!/bin/sh
# UPS Insight for DSM: start, stop and status of the monitoring service.
#
# Two ways to run it, the first available wins:
#  1. DSM's systemd unit pkg-upsinsight-monitor.service (conf/systemd), started as root: the
#     monitor drops to the package account and a minimal root helper can send battery-test,
#     beeper and battery.date commands to the UPS.
#  2. This script, which DSM 7 runs under the package account (run-as: package): if the unit is
#     not active a few seconds after the package starts, it runs the monitor itself, under the
#     package account. Everything works except the commands to the UPS (tests, beeper), which
#     need root to reach the NUT driver's socket; the interface says so.
# The daemon takes a lock in its data folder, so the two can never run at the same time.
# Nothing here touches DSM's UPS service or its configuration.

UNIT="pkg-upsinsight-monitor.service"
PKG="/var/packages/upsinsight"
BIN="${PKG}/target/bin/upsi"
VAR="${PKG}/var"
OWN_RUN="${VAR}/run"
LOG="${VAR}/upsi.log"

systemctl_bin() {
    for sc in /bin/systemctl /usr/bin/systemctl; do
        [ -x "${sc}" ] && { echo "${sc}"; return; }
    done
}

note() { echo "$(date '+%Y-%m-%d %H:%M:%S') [package $$ uid=$(id -u)] $*" >> "${LOG}" 2>/dev/null; }

unit_active() {
    sc="$(systemctl_bin)"
    [ -n "${sc}" ] && "${sc}" is-active --quiet "${UNIT}" 2>/dev/null
}

own_pid() { cat "${OWN_RUN}/daemon.pid" 2>/dev/null; }

own_running() {
    pid="$(own_pid)"
    [ -n "${pid}" ] && kill -0 "${pid}" 2>/dev/null
}

case "$1" in
    start)
        sc="$(systemctl_bin)"
        if [ "$(id -u)" = "0" ] && [ -n "${sc}" ]; then
            # --no-block: the unit is ordered after the package's own start job, running this script
            "${sc}" --no-block start "${UNIT}" >/dev/null 2>&1
            note "start: asked systemd for ${UNIT}"
            exit 0
        fi
        [ -n "${sc}" ] && "${sc}" --no-block start "${UNIT}" >/dev/null 2>&1
        own_running && exit 0
        note "start: DSM runs this script as $(id -un 2>/dev/null || id -u); ${UNIT} $( [ -n "${sc}" ] && "${sc}" is-active "${UNIT}" 2>/dev/null | head -1 )"
        # give DSM's unit a few seconds; if it is not active then, run the monitor ourselves
        (
            sleep 15
            if unit_active; then
                note "start: ${UNIT} is active, nothing more to do"
                exit 0
            fi
            note "start: ${UNIT} not active, starting the monitor under the package account (monitoring only)"
            exec "${BIN}" daemon --var "${VAR}"
        ) </dev/null >/dev/null 2>&1 &
        exit 0
        ;;
    stop)
        sc="$(systemctl_bin)"
        if [ "$(id -u)" = "0" ] && [ -n "${sc}" ]; then
            "${sc}" --no-block stop "${UNIT}" >/dev/null 2>&1
        fi
        # the monitor started as root by the Task Scheduler route keeps its pid in /run/upsinsight;
        # it runs under the package account, so this script can stop it (its root helper follows)
        for f in /run/upsinsight/daemon.pid; do
            pid="$(cat "${f}" 2>/dev/null)"
            [ -n "${pid}" ] && [ "${pid}" != "$(own_pid)" ] && kill -TERM "${pid}" 2>/dev/null && note "stop: root-route monitor ${pid} stopped"
        done
        if own_running; then
            pid="$(own_pid)"
            kill -TERM "${pid}" 2>/dev/null
            for i in 1 2 3 4 5 6 7 8 9 10; do
                kill -0 "${pid}" 2>/dev/null || break
                sleep 1
            done
            kill -KILL "${pid}" 2>/dev/null
            note "stop: monitor ${pid} stopped"
        fi
        exit 0
        ;;
    status)
        # the package itself is "running" as soon as it is started: the interface shows the
        # state of the monitoring service and how to get a diagnostic file
        exit 0
        ;;
    log)
        echo "${LOG}"
        exit 0
        ;;
    *)
        exit 1
        ;;
esac
