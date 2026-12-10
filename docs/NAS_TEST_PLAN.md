# Test plan on a NAS

Use a beta package (`make spk CHANNEL=beta`): only beta packages have the diagnostic file and the detailed debug log this plan relies on. The detailed debug log is on by default: after each step that goes wrong, use **Alerts & shutdown › History & diagnostics › Download diagnostic file** and send that file. The steps go from harmless to complete; stop at the first one that fails and send back the output. Steps 1–4 only read. Nothing in this plan changes DSM's UPS settings.

Before starting: UPS connected by USB, UPS support enabled in Control Panel › Hardware & Power › UPS, and the Safe Mode setting noted down (minutes on battery or "until low battery").

## 1. What DSM's NUT exposes (before installing)

Copy `upsi` from `build/spk` (inside the package: `package.tgz › bin/upsi`) to the NAS, then over SSH:

```sh
./upsi dump > /tmp/upsi-dump.txt            # read-only: upsd, sysfs, DSM's UPS settings
sudo ./upsi dump > /tmp/upsi-dump-root.txt   # same, also lists root-only driver sockets and config files
grep ups /etc/synoinfo.conf                  # Safe Mode keys (B4)
```

Send both files. They answer B2 (driver socket path), B4 (Safe Mode keys), B5 (clients) and show every variable the UPS gives. Serial numbers are in them; share only if that is fine.

## 2. Install

Package Center › Manual Install › the beta package from `build/spk` (x64 covers the DS920+). Accept the warning about the unsigned package; Package Center shows it as beta.

0.1.0-1 did not start its service on DSM 7.4.1 (B1). From 0.1.0-2, if DSM does not start the unit, the package runs the monitor itself after 15 s (monitoring only, tests unavailable) and the diagnostic file has a "monitoring service" section: send it after installing, whatever the result.

```sh
systemctl status pkg-upsinsight-monitor.service --no-pager
ps -eo user,args | grep '[u]psi '      # two "upsi daemon": one root (helper), one sc-upsinsight (monitor)
tail -20 /var/packages/upsinsight/var/upsi.log
head -5 /var/packages/upsinsight/var/debug.log   # environment: DSM version, model, DSM's UPS settings
```

### 2b. Commands to the UPS (from 0.1.0-11)

Without root, the Battery tests page explains the one-time Task Scheduler step (§4.1.2 of the strategy). After running it:

- Task Scheduler › the task › Action › View result: `OK UPS Insight root watcher started …`.
- Within a minute, the Battery tests page no longer shows the step, and NUT details › Commands to the UPS reads "enabled".
- Upgrade the package: commands come back within about a minute, without a reboot.
- From 0.1.0-12, the diagnostic's "driver socket check by the monitor" reads `{"ok":true,…}`, and upsi.log has `[helper …] PING ups -> OK`. The "upsi cmd probe" line below it runs with the web page's rights, so "Permission denied" there is expected.

```sh
grep "\[root" /var/packages/upsinsight/var/upsi.log      # the watcher's steps
grep "taking over" /var/packages/upsinsight/var/upsi.log  # the root monitor replaced the package's one
```

Alertes et arrêt › Arrêt et réseau › "Commands to the UPS" reads "enabled (root part of the service)". Send the diagnostic file afterwards: its "commands to the UPS" section shows the route and where DSM's driver socket is.

## 3. Application

Open UPS Insight from the main menu. Check against Control Panel and the UPS's display: model, charge, runtime, load, input voltage. Then Battery health, Battery tests, Battery profile (all three tabs), and French (DSM language Français). If the window is empty: browser console (F12) errors, and the diagnostic file.

## 4. Settings

Enter the battery profile, Apply, close and reopen the application.

## 5. Quick test

Battery tests › Quick self-test. The UPS clicks over for a few seconds. Expected: "Passed" in the test history, `test.battery.start.quick -> OK` in `upsi.log`. DSM may log a short "on battery" event: note whether it does.

## 6. Safe deep test (B8)

The test is governed by the remaining charge. Before it, check DSM's Safe Mode setting: with "after N minutes on battery", a test longer than N makes DSM shut the NAS down (the Battery tests screen warns when it expects that). For the first run, set DSM to "until low battery" or keep N above 10 minutes, set the floor to **80 %**, and stay at the NAS.

Expected: the UPS goes on battery, the chart fills, the test stops at 80 % (or 10 points above the UPS's low-battery level if that is higher), the UPS returns to utility, and the test appears in the history with a resistance value. If the UPS does not return to utility within 20 s of the stop, press the UPS's own test button or "Stop test" again, and send the diagnostic file.

## 6b. Power events

Unplug the UPS from the wall for 10 seconds (the NAS stays on battery), plug it back. Expected: an outage of about 10 s in Power events with the charge before and after, the "on battery" and "restored" notifications, and nothing changed in DSM's own UPS page. Check the frequency chart: if it says the UPS does not report the frequency, note it (B11). Set the retention to 2 days, Apply, and check that "Disk used" stays small; set it back.

## 7. Package life cycle

Stop, start, upgrade (reinstall the same package), reboot: monitoring comes back each time, DSM's UPS support keeps working throughout.
