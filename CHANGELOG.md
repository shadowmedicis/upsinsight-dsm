# Changelog

## 1.1.0

Features found in Eaton Intelligent Power Protector, APC PowerChute Personal Edition and CyberPower PowerPanel, built on what DSM's NUT server already reports. No new command or setting is sent to the UPS.

- **Energy** on Power events: energy used (kWh), average and peak power over the chosen period, the yearly figure at this rate, and the cost when a price per kWh is set (Alerts & shutdown › Power quality). Marked *est.* when the power is the NAS draw entered in the battery profile.
- **Outlet groups** on the Overview: Main outlet and Eaton PowerShare outlets or load segments, with their state. An event is logged when the UPS switches an outlet group off or back on.
- **UPS alarm back on**: after a mute or a disable, the beeper button turns the alarm back on (`beeper.enable`, already in the allowed commands), as PowerChute and PowerPanel do.
- **Eaton Ellipse ECO energy saving**: `outlet.power` is read as the energy-saving threshold (VA), not as a measurement. When energy saving controls a PowerShare outlet, the Overview warns that the UPS cuts it whenever the Main outlet draws less than that threshold.

## 1.0.0 — first stable release

Live power path, battery State of Health, internal resistance and replacement planning, safe battery tests governed by the remaining charge, a guided unplug test for UPSs that cannot test themselves, power events history kept 1 to 365 days (outages, voltage sags and surges, frequency), DSM notifications, English and French. Commands to the UPS through a one-time DSM Task Scheduler step. Packages for x64, aarch64, armv7 and evansport, DSM 7.1 and later.

Stable packages have no diagnostic file and no detailed debug log; beta packages (`make spk CHANNEL=beta`) keep both for problem reports.

## 0.1.0 betas (revisions 1–15)

- **15**: the USB capture of revisions 13–14 is removed. The UPS does not answer it while DSM's driver uses the USB link, and UPS Insight never takes that link from DSM.
- **12**: the monitor checks, through its root helper, that it really reaches the UPS driver (at start, then hourly) and warns if not.
- **11**: one-time root step (DSM Task Scheduler, `upsi root`). A root watcher keeps the commands to the UPS available, also after package updates, and runs only the program matching the package fingerprint. Outages get their cause from the input voltage when DSM's driver gives none, and a battery resistance reading from the voltage step at the transfer.
- **10**: no State of Health from the UPS runtime when the load is the NAS power draw entered by hand.
- **9**: an APC factory default battery date (2001/09/25) is ignored. Tests warn when the NAS serves the UPS to network clients.
- **8**: guided unplug battery test for UPSs that cannot test themselves. NAS power draw setting for UPSs that read 0 W.
- **7**: single package; commands to the UPS through the one-time Task Scheduler step only. A package variant with root or file capabilities cannot be installed on DSM 7.4.1 and was dropped.
- **6**: finds the NUT driver socket wherever DSM puts it, through the kernel list of sockets.
- **5**: commands to the UPS without a root package, through a DSM Task Scheduler step.
- **4**: no duplicate history minute after a restart.
- **3**: monitoring falls back to the package account when DSM does not start the service. Adapted to UPSs without tests or input voltage, such as the Eaton Ellipse ECO.
- **1**: first beta.
