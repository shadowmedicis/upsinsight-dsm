# UPS Insight for DSM — Development strategy

Status: 1.0.0 (first stable release, 2026-12-10), after the 0.1.0 betas · target: DSM 7.1+ on x64, aarch64, armv7 and evansport; tested on a DS920+ (DSM 7.4.1) and a DS918+ (DSM 7.2.2).
Tooling, packaging and the privilege model come from CrystalDiskInfo for DSM (same author); this document records what differs. What still has to be checked on a real NAS is in [NAS_TEST_PLAN.md](NAS_TEST_PLAN.md).

## 1. Requirements

1. The four mock-ups in `docs/UPS Insight - DSM mockups.pdf`: Overview, Battery health, Battery tests, Battery profile & policy (with the tabs Battery & alerts, Shutdown & network, NUT variables).
2. English and French. The language follows the DSM session.
3. Get as much information out of the UPS's USB link as possible.
4. **Coexist with DSM's own UPS support and never change it.** If UPS support is enabled in DSM, UPS Insight must not conflict with it, change its configuration or otherwise interfere with it. Battery tests stay (confirmed): they are commands to the UPS, not to DSM.
5. **Safe deep test governed by the remaining charge**, not by time (confirmed).
6. **Power events**: every outage, voltage incident (sag, surge), frequency incident and the per-minute voltage are kept for a period the user chooses, 1 day to 1 year, 1 month by default.
7. **Beta diagnostics**: a detailed debug log and a diagnostic file to report problems and continue development.

## 2. Where the data comes from

DSM already runs Network UPS Tools (NUT) for a USB UPS: its `usbhid-ups` driver holds the USB interface, `upsd` serves the values on 127.0.0.1:3493, and `upsmon` decides the Safe Mode shutdown. Requirement 4 rules out a second driver: two processes cannot claim the same USB interface, and taking it from DSM would blind its shutdown logic.

The richest source the USB link offers is therefore NUT itself. NUT's HID subdrivers (`apc-hid.c`, `cps-hid.c`, `mge-hid.c`, `tripplite-hid.c`, …) are the open-source, reverse-engineered maps of each vendor's HID usage tables, including vendor-specific usages such as APC's `APCLineFailCause`, `APCBattReplaceDate` or `APCSensitivity`. UPS Insight reads everything the driver exposes:

| What | NUT call | Used for |
|---|---|---|
| Every variable | `LIST VAR` | live values, NUT variables tab, diagnostic |
| Descriptions | `GET DESC`, `GET CMDDESC` | NUT variables tab (text from the NAS's own `cmdvartab`) |
| Writable settings with type, enum and range | `LIST RW`, `GET TYPE`, `LIST ENUM`, `LIST RANGE` | "Settings stored in the UPS" (read-only display) |
| Instant commands | `LIST CMD` | which tests the UPS offers |
| Clients | `LIST CLIENT` | Network UPS server card |

`upsi dump` (SSH) adds what the kernel knows: USB identity and descriptors from sysfs, and the raw HID report descriptor when the kernel's HID driver still holds the device. With DSM's UPS support on, the descriptor is not available (libusb detached the kernel driver), which is expected.

A reference copy of NUT 2.8.2 is cloned in `upstream/nut` (not part of the repository, GPL): the fake UPS takes its variable set from `apc-hid.c` and its descriptions from `data/cmdvartab`. No NUT code or text is shipped in the package; on the NAS, the descriptions come from DSM's own upsd.

Possible later additions (not in this version): NUT's `apc_modbus` driver (NUT 2.8.1+) gives much more for APC SMT/SMC units over USB, but it would replace DSM's driver, which requirement 4 forbids. It could be offered only when DSM's UPS support is off.

## 3. Coexistence with DSM's UPS service

| DSM part | What UPS Insight does |
|---|---|
| `usbhid-ups` driver, USB device | Never opens the device, never starts or restarts a driver. |
| `upsd` | Ordinary network client, `LIST`/`GET` only, no login. |
| `upsmon`, Safe Mode | Never touched. Its trigger is read from `/etc/synoinfo.conf` (read-only). |
| `/usr/syno/etc/ups/*`, `synoinfo.conf`, `upsd.users` | Never written. `upsi dump` reads them, with passwords removed. |
| DSM notifications for the UPS | Unchanged; UPS Insight sends its own through the same Notification Center. |

**What UPS Insight does send** goes to the UPS itself, through the driver's own control socket: `test.battery.start.quick`, `test.battery.start.deep`, `test.battery.stop`, `beeper.mute/disable/enable`, and `SET battery.date` after a battery swap. The allowlist is in `nut.cpp` (`commandAllowed`, `setAllowed`); `load.off`, `shutdown.*` and every other command are refused by the helper, and the tests check it.

**The one real interaction:** during a deep test the UPS is on battery and DSM's `upsmon` sees `OB` exactly as in an outage. The test is governed by the remaining charge (decision of revision 2, replacing the time limit of revision 1):

- it stops at the floor chosen (40–90 %, default 60 %), and never lower than 10 points above the UPS's own low-battery level (`battery.charge.low`). That is where the UPS raises `LB` and where DSM's "until low battery" Safe Mode starts, so a test can never trigger it;
- it stops at once on `LB`, runtime < 15 min, battery voltage < 11.5 V per block, utility failure, and if `battery.charge` stops being reported; 30 min remains as a last safety net if the charge stalls;
- DSM's own setting is no longer required. When DSM is set to "after N minutes on battery" and the estimated test duration reaches N, the Battery tests screen warns that DSM would shut the NAS down and suggests a higher floor or "until low battery";
- DSM may still log or notify "on battery" during a test, as it does for a test started from the UPS's front panel.

The quick test keeps the UPS on battery for about 10 s, far below any Safe Mode trigger.

## 4. Package architecture

```
┌──────────────────────── DSM desktop (browser) ─────────────────────────┐
│  SYNO.SDS.App.UPSInsight.Instance   (Vue, DSM window components)       │
│  Overview · Battery health · Battery tests · Battery profile · Alerts  │
└───────────────┬────────────────────────────────────────────────────────┘
                │ HTTPS, DSM session + SynoToken
                ▼
   /webman/3rdparty/upsinsight/api.cgi             ── sc-upsinsight, no privileges
                │ reads /run/upsinsight/*.json, drops requests in /run/upsinsight/requests/
                ▼
   upsi daemon — monitor                           ── sc-upsinsight, no capability
                │ polls upsd every 5 s (TCP 127.0.0.1:3493, read-only)
                │ history · events · alerts · estimates · test supervision · schedule
                │ socketpair: one line per command
                ▼
   upsi daemon — helper                            ── root, CAP_DAC_OVERRIDE + CAP_KILL only
                │ allowlisted INSTCMD / SET only
                ▼
   NUT driver socket  <statepath>/usbhid-ups-<ups>   (DSM's driver, unchanged)
```

### 4.1 Privileges

Same model as CrystalDiskInfo for DSM 0.2.0: `run-as: package`, a systemd unit installed by DSM from `conf/systemd/pkg-upsinsight-monitor.service`, tied to the package's own unit, no password and no Task Scheduler task.

Reading needs no privilege. Sending a command does: upsd only accepts `INSTCMD` from an account with `instcmds`, which DSM does not create (and creating one would change DSM's configuration). The driver's socket accepts commands without an account but belongs to root. The daemon therefore splits at start:

| Process | Account | Rights | Role |
|---|---|---|---|
| monitor | `sc-upsinsight` | no capability, `no_new_privs`, not dumpable | everything except sending commands |
| helper | root | `CAP_DAC_OVERRIDE` (reach the socket), `CAP_KILL` (stop the monitor) | reads one line at a time from the monitor, checks the allowlist, forwards to the driver socket |
| api.cgi | `sc-upsinsight` | none | reads files, queues requests |

### 4.1.1 When DSM does not start the unit

On the DS920+ with DSM 7.4.1 the unit did not start (B1). `start-stop-status`, which DSM runs under the package account, therefore asks systemd for the unit and, if it is not active 15 s later, starts the monitor itself under the package account. Reading DSM's NUT server, history, incidents, alerts and the whole interface work the same; only the commands to the UPS (tests, beeper, `battery.date`) are unavailable, because the driver socket belongs to root, and the interface says so (`no_helper`). The runtime folder is then `var/run` (the package account cannot create `/run/upsinsight`); the web API follows the folder whose daemon is alive. A lock in `var` (flock, usable by either account) guarantees a single monitor whoever started it.

The driver socket path is not documented for DSM: the helper looks for `*-<ups>` sockets in `/run/ups`, `/var/run/ups`, `/run/nut`, `/var/run/nut`, `/var/state/ups`, `/tmp/ups` (B2). On the DS920+ with DSM 7.4.1 only `/tmp/ups` exists and it holds `ups.info` and `ups_drv.*`, no socket; from 0.1.0-6 the socket is otherwise taken from `/proc/net/unix` (readable by all; listening sockets whose name ends in `-<ups>`, abstract `@name` sockets included), and the diagnostic file lists the matching lines. Found on DSM 7.4.1 (DS920+) and 7.2.2 (DS918+): `/run/ups_state/usbhid-ups-ups`, and connecting as the service account fails with `Permission denied`, so commands need the root route. NUT ≥ 2.8.0 drivers answer `TRACKING <id> <status>`; older drivers are handled with a `PING`/`PONG` round trip.

### 4.1.2 Enabling commands to the UPS without a root package

DSM 7 refuses to install a third-party package that asks for root, unless Synology signs it. On the DS920+, DSM also never enables the package's systemd unit (B1). Two ways were tried; only the first works. The monitor reports how commands go (`nut.route` in the state: `helper`, `root`, or empty), and so does the diagnostic file ("commands to the UPS").

1. **One-time step by the administrator: `upsi root` (0.1.0-11).** Control Panel › Task Scheduler › Triggered task › User-defined script, user root, event Boot-up, then Run once. The command (shown with a Copy button on the Battery tests page) is:
   `B=/var/packages/upsinsight/target/bin/upsi; if grep -qx "# upsi-sha256: $(sha256sum $B | cut -c1-64)" /var/packages/upsinsight/conf/systemd/pkg-upsinsight-monitor.service; then $B root; else echo "..."; fi`
   - **Why not `systemctl enable --now` (revs 5–10):** the unit is `PartOf=` the package's own unit, so every package upgrade or restart stopped the root monitor and nothing restarted it before the next boot. The step also left no trace when it failed. Both diagnostics from the DS920+ show it never ran as root.
   - **What `upsi root` does** (`engine/src/rootcmd.cpp`): it starts a small root watcher and returns at once, printing `OK …` in the task's result. Every 15 s the watcher checks that the package is started (`/var/packages/upsinsight/enabled`) and that the monitor runs with its root helper (monitor pid in `/run/upsinsight` or `var/run`, its parent `upsi daemon` with real uid 0). If not, it starts `upsi daemon` as root: the daemon takes over from the monitor the package started (§4.1.1) and splits at once (§4.1). So commands come back within about a minute after an upgrade, with no reboot. After a failure it retries every minute, then every 5 minutes. On an upgrade the watcher continues from the new version; if the package is removed for 10 minutes, it stops.
   - **Fingerprint:** the program file belongs to the package account, so the package account must never get root by replacing it. Nothing is run as root unless its SHA-256 matches the `# upsi-sha256:` line written at build time (from the stripped binary) into `conf/systemd/pkg-upsinsight-monitor.service`, which DSM installs owned by root. The watcher hashes the descriptor it then runs (`fexecve`), so the file cannot be swapped in between; the task's command line checks the same fingerprint before its first run.
   - **Traces:** every step goes to `upsi.log`, and the last state to `var/run/root.json`, which the interface shows. The diagnostic file shows it with the watcher pid, `sha256sum`, the fingerprint and the systemd version.
   - **To undo:** delete the task and restart the NAS.
2. **File capability through DSM's privilege file: refused.** Synology's developer guide documents a `tool` entry in `conf/privilege` that can give a file of the package Linux capabilities (DSM ≥ 7.0-40656). A package giving `bin/upsi-cmd` `cap_dac_override` could not be installed on the DS920+ (DSM 7.4.1, 2026-12-09): the variant was dropped. `upsi cmd` remains, without any privilege, for the diagnostic (`probe`) and manual use.

### 4.2 Files

| File | Written by | Content |
|---|---|---|
| `/run/upsinsight/state.json` | monitor, every poll | values, estimates, advice, running test, last 30 tests, last 100 events |
| `/run/upsinsight/recent.json` | monitor, every minute | last 24 h, one point per minute |
| `/run/upsinsight/nut.json` | monitor, every hour | every variable, writable setting and command with NUT's descriptions |
| `var/settings.json` | api.cgi | profile, alerts, test limits and schedule, NUT connection |
| `var/battery.json` | monitor | current pack: since, resistance baseline, cycles, last SoH |
| `var/tests.json` | monitor | test history (200), with discharge curves |
| `var/events.json` | monitor | event log (1000) |
| `var/history/minutes/YYYY-MM-DD.csv` | monitor, once an hour | per minute: load, input V (avg/min/max), charge, runtime, battery V, seconds on battery, frequency (avg/min/max), output V, load W, seconds of AVR boost/trim; kept `history.days` |
| `var/history/incidents.jsonl` | monitor, when an incident ends | outage, sag, surge, frequency, overload, low battery, link lost: start, end, duration, extreme, details; kept `history.days` |
| `var/history/daily.csv` | monitor, once a day | per day, kept for good: runtime at 100 W, SoH, load, minutes on battery |
| `var/upsi.log` | all | service log (512 KB + 1) |
| `var/debug.log` | monitor | beta debug log, on by default, 2 MB × 4 |

`var` is on DSM's system partition; minute rows are written once an hour to avoid frequent writes (the last hour is served from memory). One file per day makes the retention a file deletion. A year of minutes is about 40 MB.

### 4.2.1 Power events

Seen at the polling interval (5 s), while on utility:

| Incident | Starts | Ends | Recorded |
|---|---|---|---|
| Outage | `OB` not caused by a test | back on line | charge start/lowest/end, lowest runtime, input V before, `input.transfer.reason` |
| Sag | input V more than `power.sagPct` (10 %) below `input.voltage.nominal`, or AVR boosting | back above the limit + 2 V | lowest V, seconds of AVR |
| Surge | input V more than `power.swellPct` (10 %) above nominal, or AVR trimming | back below the limit − 2 V | highest V, seconds of AVR |
| Frequency | `input.frequency` off nominal by more than `power.freqTol` (1 Hz) | back within tolerance − 0.1 Hz | lowest and highest Hz |
| Overload, low battery, link lost | `OVER`, `LB`, 3 failed reads | when it clears | highest load, lowest charge, error |

Shorter incidents only show through the UPS's own flags (AVR, on battery), which the UPS latches longer than the glitch. Sags, surges and frequency incidents also go to the event log; a DSM notification can be enabled for frequency (input-voltage range and on-battery notifications already exist).

### 4.2.2 Debug log and diagnostic file (beta)

Beta builds only (`CHANNEL=beta`, compiled with `UPSI_BETA=1`). Stable builds have neither: the API refuses `m=diag`, the debug log stays off whatever the settings say, and the interface hides both (`beta` in `m=state`). `make test` checks the stable build too.

`debug.log` (setting "Detailed debug log", on by default in the beta) records: the environment at start (DSM version and build, model, kernel, package version, privileges, DSM's UPS settings, settings), NUT connection and failures with their error, slow reads (> 1 s), every change of a non-measurement NUT variable (status, test result, beeper, alarm…), a full snapshot of all variables every 15 minutes, every command with its result, duration and route (helper or direct), every sample of a running test with the stop decision, every incident opened and closed, settings changes, requests from the interface and write errors.

"Download diagnostic file" (Alerts & shutdown › History & diagnostics, and on the "service not running" screen) returns one text file built by the API: DSM version and model, DSM's UPS settings (read-only), settings, battery, state, NUT variables and commands, tests, events, incidents, list of history files, today's minutes, `upsi.log` and `debug.log`, plus the browser, its errors and the window size. Serial numbers are masked to their last four characters; none of these files contains a password.

### 4.3 Web API

| Call | Purpose |
|---|---|
| `GET m=state` | everything the screens show, plus settings and service status |
| `GET m=recent` · `m=daily&days=` · `m=tests` · `m=nut` · `m=events` · `m=log` | charts, history, NUT variables |
| `GET m=history&from=&to=&max=` | minute history merged into at most `max` points (min/avg/max kept) |
| `GET m=incidents&from=&to=` | power incidents, and those in progress |
| `GET m=diag` | diagnostic file (text download) |
| `POST m=settings` | profile, alerts, limits, schedule, NUT connection (sanitised, then the daemon reloads) |
| `POST m=test` `{kind, floor}` · `m=stoptest` | start / stop a test |
| `POST m=beeper` `{command}` | mute the beeper |
| `POST m=newbattery` `{date, setUps}` | new pack: reset baseline and cycles, optionally `SET battery.date` |
| `POST m=refresh` · `m=clientlog` | re-read now · browser errors to the log |

Every call requires a logged-in DSM administrator (`authenticate.cgi` + `administrators` group), as in CrystalDiskInfo for DSM.

### 4.4 UPSs that report little: what the Eaton Ellipse ECO really exposes

Reverse engineering from a public `usbhid-ups -DD` capture of an Ellipse ECO 650 (NUT issue #1468; report descriptor 909 bytes, subdriver MGE HID 1.46, the same as DSM 7.4.1's driver). Every HID usage of the device:

- measured: `PowerSummary.RemainingCapacity` (battery.charge), `RunTimeToEmpty` (battery.runtime), `PercentLoad` (ups.load, an 8-bit percentage), `PowerConverter.Output.Voltage` (output.voltage, a fixed 230), the status bits (`ACPresent`, `Charging`, `Discharging`, `BelowRemainingCapacityLimit`, `NeedReplacement`, `Overload`, `ShutdownImminent`, `InternalFailure`) and fault bits (charger voltage too high/low, inverter failure, short circuit, DC bus);
- settings: transfer limits, low-battery limit, delays, beeper, outlets (including `Outlet.[2].ECOControl`, the energy-saving outlet), and a 5-entry `HistorySystem.Event` log that NUT does not map;
- absent: any input voltage or frequency, battery voltage, temperature, and any `Test` usage. Newer NUT (2.8.2, MGE HID 1.47) shows the same set and no `test.*` command (issue #2570).

So nothing more can be read through DSM's NUT server: the limits are the hardware's. `RunTimeToEmpty` reads exactly 2156 s at 0 % load on two different units: a table value for the load, not a measurement of the battery. `PercentLoad` reads 0 at a NAS load that another unit reports as 6 % (31 W); a DS920+ draws about 32 W, close to that threshold. The event log and the raw descriptor would need the USB device, which DSM's driver holds: not readable without stopping DSM's UPS service, which UPS Insight never does.

What the app does with it:
- **Guided unplug test** (`kind: unplug`), offered when the UPS has no test command: no command is sent; the administrator unplugs the UPS from the wall (5 minutes to do it) and UPS Insight supervises the discharge with the deep-test guards (floor, low battery, runtime, 30-minute safety net), then asks to plug it back in, as a DSM notification whatever the alert settings and in the page, again after 2 minutes; a test still on battery 15 minutes after the request ends as `not_plugged_back`. Plugged back early: `plugged_early`. It is not an outage for the alerts. Result: discharge speed in %/min; the first guided test is the baseline (`battery.json` `unplugBaseline`), and later ones at a similar load (±20 %) give a capacity index = baseline speed / speed. If UPS Insight stops during the test, it asks to plug the UPS back in. DSM sees a power cut: the page requires confirming that DSM's Safe Mode delay is long enough, since UPS Insight cannot read it.
- **NAS power draw** in the battery profile (`profile.loadW`): used when the UPS reads 0 W (`ups.loadSource` = `profile`), so energy figures exist.

## 5. Estimates

All values marked **est.** in the interface are computed by UPS Insight (`engine/src/model.cpp`). A UPS over USB reports charge, runtime, voltages and some dates, nothing about health.

| Value | Method | Limits |
|---|---|---|
| State of Health | runtime reported at ≥ 90 % charge ÷ runtime of a new pack at the same load (Peukert, C20 rating, usable fraction 0.55 for lead-acid, inverter 85 %) | the UPS's runtime is itself its own estimate; the usable fraction is calibrated on APC's published runtime for a Back-UPS Pro 900, other models may need adjusting after NAS tests |
| Usable capacity | SoH × nominal pack energy | — |
| Internal resistance | at each safe deep test: (battery voltage just before − first voltage on battery) ÷ battery current | **deviation from the mock-up**: 0.1 V resolution and 5 s polling cannot isolate the true IR (≈ 40 mΩ for 2 × 12 V 9 Ah). The step includes the float-charge offset, so values are a few hundred mΩ. It is consistent from test to test; only its rise against the first measurement of the pack is used (alert and "replace at +50 %"), and the interface says so. |
| Discharge curve "when new" | last curve lifted by (IR − baseline) × current | — |
| Service life | chemistry's design life (AGM 3–5 y, long-life AGM 6–8, gel 4–7, LiFePO4 8–12) halved for every 8 °C above 25 °C | room temperature is entered, most UPS have no sensor |
| Replace by | earliest of: IR trend reaching +50 %, SoH trend reaching 70 %, end of service life at room temperature; now if `RB` or SoH < 70 % | linear trends |
| Charge cycles | outages where charge fell by ≥ 20 % | counted from installation of UPS Insight or the last new battery |

Advice sentences are built in the browser from codes and numbers sent by the daemon, so they are translated like the rest.

## 6. Battery tests

| Test | Command | Rules |
|---|---|---|
| Quick | `test.battery.start.quick` | UPS on utility, not LB. Result read from `ups.test.result` once the test's own phase ("In progress" / on battery) is over. |
| Safe deep | `test.battery.start.deep`, then `test.battery.stop` | Start: on utility, `battery.charge` reported, charge ≥ max(90 %, floor + 20), runtime ≥ 1.5 × minimum, input not near the transfer point, `test.battery.stop` available. Floor = max(chosen floor, `battery.charge.low` + 10). Stop at the first of: charge ≤ floor, charge no longer reported, LB, runtime < 15 min, voltage < 11.5 V per 12 V block, utility failure (input below the low transfer point), 30 min safety net, administrator. `test.battery.stop` is sent again after 20 s if the UPS is still on battery. If the daemon stops, it sends `test.battery.stop` first. |
| Runtime calibration | — | shown disabled, as in the mock-up: never offered |

Schedule (default quick monthly, deep quarterly, day 1 at 03:00): a deep test that cannot start is retried every hour for 24 h; a deep test replaces the quick test of the same day.

## 7. Mock-up review: decisions

1. **Sidebar "Alerts & shutdown"** has no screen of its own in the mock-ups: it opens Battery profile on the *Shutdown & network* tab (Safe Mode, test limits, NUT connection, settings stored in the UPS). The alert checkboxes stay on *Battery & alerts* as drawn.
2. **Shutdown & network** and **NUT variables** had no mock-up: designed from the same cards and tables.
3. **Internal resistance** values differ from the mock-up (see §5).
4. **"Synology Safe Mode: After 5 min on battery"** is read from `synoinfo.conf`; the key names are a guess to confirm on the NAS (B4). It is only displayed and used for the warning; the deep test no longer depends on it.
5. **Deep test length**: the mock-up shows a ~9 min test with a 5 min Safe Mode trigger, which would make DSM shut down. The test is governed by the charge; the screen warns when DSM's time trigger would be reached.
9. **Power events** has no mock-up: a sidebar entry between Battery tests and Battery profile, built from the same cards, charts and tables (range 24 h → 1 year within the retention, summary cards that filter the table, voltage min/avg/max with the incident limits and on-battery bands, frequency, incident table, CSV export).
10. **History & diagnostics** and **Power quality** settings sit in Alerts & shutdown, next to the test limits.
6. **Settings stored in the UPS** (sensitivity, transfer points, low-battery levels) are shown read-only: changing them would change how the UPS behaves for DSM.
7. **Beeper button** (top right of the Overview): mutes the current alarm (`beeper.mute`, else `beeper.disable`).
8. **Export report (CSV)**: metrics with their source (NUT variable, profile or est.), then test history.

## 8. Open points and risks

| # | Point | State |
|---|---|---|
| B1 | systemd unit pulled in by DSM with the package | **Failed on the DS920+, DSM 7.4.1** (0.1.0-1, 2026-12-09): the service never started, nothing was written in `var`. 0.1.0-2 adds the fallback of §4.1.1 and a "monitoring service" section in the diagnostic file (unit files, `systemctl show/status`, processes, folders, a direct read of DSM's NUT server) to find out what DSM does with `conf/systemd`. 0.1.0-3 diagnostic: DSM copies `pkg-upsinsight-monitor.service` to `/usr/local/lib/systemd/system` with `PartOf=pkgctl-upsinsight.service` but leaves it `disabled` with no `WantedBy`; the generated `pkgctl-upsinsight.service` is a oneshot that only runs `synopkgctl start`. Nothing starts our unit, so the fallback is the normal path on this DSM. DSM 7.4.1 also keeps no `ups*` keys in `/etc/synoinfo.conf`; its UPS settings are in `/usr/syno/etc/ups/synoups.conf` (root, 0640, unreadable by the package) |
| B2 | Path and owner of DSM's NUT driver socket | **Answered**: `/run/ups_state/usbhid-ups-<ups>` on DSM 7.2.2 and 7.4.1, refused to the service account (`Permission denied`); reachable by the root helper (CAP_DAC_OVERRIDE) |
| B3 | Driver socket protocol of DSM's NUT build (TRACKING) | **Open**: TRACKING (≥ 2.8.0) or PING/PONG fallback, both implemented |
| B4 | Key names of the Safe Mode setting in `/etc/synoinfo.conf` | **Open**: candidates `ups_safeshutdown_time`, `ups_shutdown_time`, `ups_time_shutdown`; only used for display and the duration warning |
| B11 | `input.frequency` and `input.frequency.nominal` on DSM's APC driver | Open: the frequency chart and incidents need them; the screen says so when missing |
| B12 | `battery.charge.low` reported by the UPS | Open: without it the floor is only the chosen one (40 % minimum) |
| B14 | Commands without a root package | Capability route (`tool` entry): the package cannot be installed on DSM 7.4.1, dropped. `systemctl enable` route (revs 5–10): stopped by every upgrade, never seen running on the DS920+. `upsi root` watcher (rev 11) tested in the container (fingerprint, takeover, refusal); to confirm on the DS920+ |
| B13 | UPSs that report little | Eaton Ellipse ECO 650 on DSM 7.4.1 (MGE HID 1.46): no `test.battery.*` commands, no input voltage, battery voltage or frequency, `ups.load` 0 at a low NAS load; DSM's upsd returns "Description unavailable". Tests show `not_supported`; power events are limited to outages and link loss; SoH needs a test, so it stays unknown. Covered by the `eaton` profile of the fake UPS |
| B5 | `LIST CLIENT` on DSM's upsd (needs NUT ≥ 2.8) | Open; the card shows "—" if refused |
| B6 | `ui/config` format and DSM's Vue | Same as CrystalDiskInfo for DSM; to verify there first |
| B7 | `synodsmnotify` arguments | Same as CrystalDiskInfo for DSM (B12 there) |
| B8 | How a real APC reports a deep test (`ups.status`, `ups.test.result`, does it accept `test.battery.stop`) | **Open**, first thing to try on the DS920+'s UPS with a high floor (80 %) |
| B9 | No NAS and no UPS locally | Simulated UPS (`tools/fake_ups.py`) speaks upsd's and the driver's protocols; real integration only on the NAS |
| B10 | Build host arm64, target x86_64 | spksrc image under emulation, as for CrystalDiskInfo for DSM |

## 9. Phases

| Phase | State |
|---|---|
| 0. Environment: Docker images, simulated UPS, demo data, make targets, NUT reference clone | Done |
| 1. Engine: NUT clients, model, daemon, web API, privilege split, dump | Done, tested against the simulated UPS (`make test`) |
| 2. UI: four mock-ups + two tabs + Power events, English and French | Done in the local harness (`make dev`, `make shots`) |
| 3. Package: SPK with the SynoCommunity toolchain | 1.0.0 built for x64, aarch64, armv7 and evansport (DSM 7.1 toolchains); betas with `CHANNEL=beta` |
| 4. NAS validation | Done on a DS920+ (Eaton Ellipse ECO 650) and a DS918+ (APC Back-UPS XS 1400U, network UPS server); ARM untested |
| 5. SynoCommunity submission | After phase 4 |

## 10. Repository layout

```
docs/                 mock-ups, this document, NAS test plan
engine/src/           NUT clients, model, daemon (monitor + helper), web API, dump
engine/tests/         tests against the simulated UPS
ui/src/               application (JavaScript, CSS); ui/dev/ local harness; ui/texts/ DSM notification strings; ui/images/ icons
packaging/            spksrc packages (cross/upsinsight, spk/upsinsight), source archive Makefile
docker/               development and UI test images
tools/                simulated UPS, demo data, dev server, screenshots, SPK build
UPS-Insight-DSM-icons/  icon sources
upstream/nut/         NUT 2.8.2 reference clone (not part of this repository)
CHANGELOG.md          release history
```
