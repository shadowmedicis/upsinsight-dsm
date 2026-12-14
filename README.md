# UPS Insight for Synology DSM

**Battery health and power quality for the UPS connected to your Synology NAS, inside DSM 7.**
The interface is in English and French and follows the DSM language.

DSM tells you whether the NAS is on battery. UPS Insight also shows how healthy that battery is, when to replace it, and what happens on your power line. It runs **alongside DSM's own UPS support and never changes it**.

![Overview](docs/screenshots/1-overview.png)

## Features

**Live status**
- Power path from utility through the UPS to the NAS.
- Charge, runtime, load in % and W, input and output voltage, frequency and battery voltage, when the UPS reports them.
- Every status the UPS reports: on line, on battery, low battery, replace battery, overload, bypass, off, calibration, and AVR boost and trim. Also the UPS's own alarms (`ups.alarm`).
- Beeper mute from the Overview, and turning it back on.

**Battery health** (values marked *est.* are computed by UPS Insight)
- State of Health: the runtime the UPS reports at full charge, compared with a new pack of the same rating at the same load (Peukert model).
- Usable capacity, and the internal resistance trend measured at each test.
- Discharge curve compared with "when new".
- Service life by chemistry (AGM, long-life AGM, gel, LiFePO4) and room temperature.
- A "replace by" date from the resistance trend, the SoH trend and the service life.
- Charge cycles and battery age, from `battery.date` or `battery.mfr.date`.

**Safe battery tests**
- Quick self-test.
- Safe deep test, governed by the remaining charge rather than by time:
  - It stops at a floor you choose (40–90 %), never lower than 10 points above the UPS's low-battery level, so it cannot trigger DSM's shutdown.
  - It also stops at once on low battery, short runtime, low voltage or a real outage.
- Guided unplug test for UPSs that cannot test themselves, such as the Eaton Ellipse ECO. You unplug the UPS from the wall; UPS Insight follows the discharge and tells you when to plug it back in.
- Schedule: quick test monthly and deep test quarterly by default.
- Test history with discharge curves.
- A warning when DSM's "shut down after N minutes on battery" setting would be reached during a test.

**Power events**
- Outages, voltage sags and surges, frequency deviations, overloads, low battery and lost link.
- Each event records its start, end, duration and extreme value. Outages also record the charge used and their cause, from the UPS or inferred from the input voltage.
- Per-minute history of voltage, frequency, load and charge, kept 1 day to 1 year (1 month by default).
- Charts and CSV export.
- Energy used over the period (kWh), average and peak power, the yearly figure and its cost at your price per kWh.

**Outlets**
- Outlet groups the UPS reports (Main outlet, Eaton PowerShare outlets, load segments) and their state, with an event when the UPS switches one off or on.
- Eaton Ellipse ECO energy saving: shows which outlets the UPS cuts when the Main outlet draws less than its threshold, so the NAS is never plugged into one.

**Alerts and settings**
- DSM Notification Center alerts, so DSM's e-mail, SMS and push settings apply. Alerts cover: on battery and power restored, low battery and low runtime, replace battery, State of Health below a threshold, resistance rise, battery age, failed test, input voltage out of range, frequency deviations and lost link.
- Battery profile: blocks, voltage, Ah, chemistry, installation date, and the NAS power draw for UPSs that report 0 W.
- NUT variables tab: every variable, writable setting and instant command the driver exposes, with NUT's descriptions.
- Network UPS server card: the clients DSM's NUT server is serving.
- NUT connection setting: DSM's local server by default, or another NUT server on the network.

| Battery health | Battery tests | Power events |
|---|---|---|
| ![Battery health](docs/screenshots/2-health.png) | ![Battery tests](docs/screenshots/3-tests-running.png) | ![Power events](docs/screenshots/10-power.png) |

## How it works with DSM's UPS support

DSM runs [Network UPS Tools](https://networkupstools.org/) (NUT) for a USB UPS. Its driver holds the USB link, and its `upsd` server shares the values. UPS Insight is an ordinary client of that server:

- It never opens the USB device, never installs or restarts a driver, and never writes DSM's UPS settings (`/usr/syno/etc/ups/*`, `synoinfo.conf`).
- It reads with `LIST` and `GET` only, without logging in.
- DSM's shutdown logic (Safe Mode, `upsmon`) and the NAS's network UPS server role keep working unchanged.
- Settings stored in the UPS (transfer points, sensitivity, low-battery level) are shown read-only.

### Optional: commands to the UPS

Battery tests, beeper and setting the battery date after a replacement are commands to the UPS. They go through DSM's NUT driver socket, which belongs to root. DSM 7 does not give root to third-party packages, so commands need a **one-time step by the administrator**:

1. Open Control Panel › Task Scheduler › Create › Triggered Task › User-defined script.
2. Set the user to `root` and the event to Boot-up.
3. Paste the command shown on the app's Battery tests page; it has a Copy button.
4. Save, then click Run.

How the root part is kept safe:
- It starts only if the program's SHA-256 matches the fingerprint that DSM installs with the package.
- It keeps only the Linux capabilities it needs.
- It forwards only an allowlist of commands: battery tests, beeper and `battery.date`. `load.off`, `shutdown.*` and every other command are refused.

To undo the step, delete the task and restart the NAS. Without it, everything except the commands works.

## Install

1. Download the `.spk` for your NAS's CPU from the [Releases](https://github.com/shadowmedicis/upsinsight-dsm/releases) page:

   | Package | CPU | Example models |
   |---|---|---|
   | `x64` | Intel / AMD 64-bit | DS918+, DS920+, DS923+, DS224+, DS1621+ |
   | `aarch64` | ARMv8 64-bit | DS223, DS223j, DS124, DS220j, DS120j |
   | `armv7` | ARMv7 32-bit | DS218j, DS216j, DS118, DS218 |
   | `evansport` | Intel Atom 32-bit | DS214play, DS415play |

   To find your NAS's CPU, search Synology's knowledge base for "What kind of CPU does my Synology NAS have?".
2. In Package Center, click Manual Install, choose the `.spk`, and accept the warning about a package without a Synology signature.
3. Open **UPS Insight** from the main menu.

Requirements:
- DSM 7.1 or later.
- A UPS that DSM supports, with UPS support enabled in Control Panel › Hardware & Power › UPS. The UPS can be connected by USB, or the NAS can be a network UPS client.

## Status

**1.1.0**. Version 1.0.0 is in daily use on two NAS; 1.1.0 adds energy, outlet groups and turning the beeper back on, tested against the simulated Eaton and APC UPSs:

| NAS | DSM | UPS | Role |
|---|---|---|---|
| DS920+ | 7.4.1 | Eaton Ellipse ECO 650 | local USB UPS |
| DS918+ | 7.2.2 | APC Back-UPS XS 1400U | network UPS server with 2 clients |

The ARM and evansport packages, and DSM 7.1, are built but not yet tested on hardware. Reports are welcome in the [issues](https://github.com/shadowmedicis/upsinsight-dsm/issues).

UPS Insight can only show what the UPS's firmware reports over USB. Entry-level models such as the Eaton Ellipse ECO report no input voltage, battery voltage or test command. The app shows what is available and explains what is not.

Stable packages have no diagnostic file and no detailed debug log. When asked to help with a problem, install a beta package (`make spk CHANNEL=beta`). It adds both, in Alerts & shutdown › History & diagnostics.

## Build from source

You need Docker. Everything runs against a simulated UPS: an APC Back-UPS Pro 900 behind NUT's `usbhid-ups`, plus an Eaton Ellipse ECO profile.

```sh
make test                   # engine tests against the simulated UPS (beta and stable builds)
make dev                    # interface with demo history at http://localhost:8765/ (?lang=fre for French)
make shots                  # screenshots of every screen in build/screenshots
make spk                    # package for x64, DSM 7.1+ (ARCH=x64-7.1)
make spk ARCH=aarch64-7.1   # one other CPU: aarch64-7.1, armv7-7.1, evansport-7.1
make release                # the four packages in build/spk
make spk CHANNEL=beta       # beta package: adds the diagnostic file and the debug log
```

The packages are built with the [SynoCommunity spksrc](https://github.com/SynoCommunity/spksrc) toolchains:
- Point `SPKSRC` at a clone of spksrc before the first `make spk`.
- The toolchains are unpacked into a Docker volume, `SPKSRC_VOLUME`, so they are downloaded only once.
- `VERSION` and `REV` set the package version.

Optional: `git clone --depth 1 --branch v2.8.2 https://github.com/networkupstools/nut.git upstream/nut`. With it, the simulated UPS shows NUT's own variable descriptions.

### Repository layout

```
engine/src/     C++17 service: NUT clients, health model, monitor and root helper, web API (CGI)
engine/tests/   tests against the simulated UPS
ui/src/         DSM application (Vue, DSM window components), English and French
packaging/      spksrc package definitions
tools/          simulated UPS, demo data, dev server, screenshots, package build
docs/           design notes, NAS test plan, mock-ups, screenshots
```

Design, privilege model and decisions: [docs/DEVELOPMENT_STRATEGY.md](docs/DEVELOPMENT_STRATEGY.md). Changes: [CHANGELOG.md](CHANGELOG.md).

## Licence

MIT, see [LICENSE](LICENSE). UPS data comes from Network UPS Tools as installed by DSM; no NUT code is included. UPS Insight is not affiliated with Synology, APC, Eaton or the NUT project.
