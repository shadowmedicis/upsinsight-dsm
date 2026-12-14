/* UPS Insight for DSM — desktop application.
 * Runs inside the DSM desktop: uses DSM's own Vue and window components
 * (v-app-instance, v-app-window), no iframe and no separate web server.
 * English and French; the language follows the DSM session.
 */
(function () {
  'use strict';

  var APP = 'SYNO.SDS.App.UPSInsight';
  var BASE = (window.UPSI_DEV_BASE || '/webman/3rdparty/upsinsight/');

  // ---------------------------------------------------------------- i18n
  var T = {
    enu: {
      overview: 'Overview', health: 'Battery health', tests: 'Battery tests', power: 'Power events', profile: 'Battery profile', alerts: 'Alerts & shutdown',
      polling: 'Polling every {0} s', demo: 'Demo data',
      stOnline: 'Online · On utility power', stOnBattery: 'On battery · Utility power lost', stTest: 'On battery · Battery test',
      stLow: 'Low battery · Shutdown imminent', stBypass: 'On bypass', stOff: 'UPS output off', stLost: 'UPS not reachable', stUnknown: 'Status unknown',
      fullyCharged: 'Battery fully charged', charging: 'Charging · {0} %', discharging: 'Discharging · {0} %',
      lastTestAgo: 'Last self-test {0} {1}', passedW: 'passed', failedW: 'failed', abortedW: 'aborted', warningW: 'with a warning',
      quickTest: 'Quick test (10 s)', deepTest: 'Safe deep test…', mute: 'Mute the UPS beeper', muted: 'Beeper muted', unmute: 'Turn the UPS beeper back on', unmuted: 'Beeper on',
      battery: 'Battery', charged: 'Charged', chargingPill: 'Charging', onBatteryPill: 'On battery', charge: 'charge',
      runtimeAtLoad: 'Runtime at current load', battVoltage: 'Battery voltage', nominal: '{0} V nominal', lowThreshold: 'Low-battery threshold',
      powerPath: 'Power path', input: 'Input', ups: 'UPS', output: 'Output', toNas: 'to NAS', line: 'Line', onBatt: 'Battery', bypass: 'Bypass', off: 'Off',
      avrIdle: 'AVR idle', avrTrim: 'AVR trimming', avrBoost: 'AVR boosting', load: 'Load', ofW: '{0} W of {1} W',
      transfers: 'Transfers to battery below {0} V or above {1} V · {2} transfer(s) in 24 h',
      healthCard: 'Battery health', est: 'est.', sohWord: 'State of Health', good: 'Good', fair: 'Fair', poor: 'Replace soon', unknownW: 'Unknown',
      internalRes: 'Internal res.', age: 'Age', since: 'since {0}', replaceBy: 'Replace by', perYear: '{0} % / 1 yr', viewHealth: 'View battery health details →',
      loadVolt24: 'Load & input voltage — last 24 h', loadPct: 'Load %', inputV: 'Input V', now: 'now', sagNote: '{0} sag {1} V · {2} s on battery',
      runtime12: 'Runtime at 100 W — 12 months', recentEvents: 'Recent events', device: 'Device', model: 'Model', serial: 'Serial', firmware: 'Firmware',
      connection: 'Connection', netServer: 'Network UPS server', clients: 'On · {0} client(s)', serverOff: 'Off', safeMode: 'Synology Safe Mode',
      safeAfter: 'After {0} min on battery', safeLow: 'When the UPS reports low battery', today: 'Today', noData: 'Not enough data yet', none: '—',
      // health
      healthIntro: 'Estimates combine live NUT readings, your battery profile and safe-test history. Values marked est. are computed by UPS Insight.',
      exportCsv: 'Export report (CSV)', runDeep: 'Run safe deep test…', soh: 'State of Health', sohSub: '{0} · runtime vs. Peukert model',
      usable: 'Usable capacity', usableSub: 'of {0} Wh nominal ({1} × {2} V {3} Ah)', irCard: 'Internal resistance', irSub: '{0} % vs. {1} mΩ baseline',
      irNone: 'Measured at each safe deep test', battAge: 'Battery age', designLife: 'Design life {0}–{1} y at 20–25 °C',
      irTrend: 'Internal resistance trend', measured: 'Measured at each test', replaceAt: 'Replace at +50 %',
      irHelp: 'Voltage step ÷ battery current when a safe deep test moves the load to the battery. It includes the float-charge offset, so only its rise against the pack\'s first measurement is meaningful.',
      dischargeCurve: 'Discharge curve — last safe test', whenNew: 'When new', stepNote: 'ΔV {0} V at {1} A step → {2} mΩ', stoppedAt: 'stopped at {0} %', noCurve: 'No safe deep test yet',
      advice: 'Advice for your battery', kPlan: 'Plan', kHeat: 'Heat', kOk: 'OK', kWarn: 'Check', kTip: 'Tip', kReplace: 'Replace',
      planIr: 'Resistance is up {0} % in {1}, normal for this chemistry at this age. Order a replacement pack when it reaches +50 % (≈ {2} mΩ) or SoH drops below 70 % — projected around {3}.',
      planDate: 'Order a replacement pack around {0} ({1}).', planUnknown: 'Run a safe deep test and complete the battery profile to get a replacement projection.',
      whyAge: 'end of its expected life at your room temperature', whySoh: 'State of Health trend reaching 70 %', whyIr: 'resistance trend reaching +50 %', whyUps: 'the UPS asks for it',
      replaceNow: 'The battery is worn: State of Health {0} %, resistance {1} % above its baseline. Replace the pack.',
      replaceUps: 'The UPS reports that its battery must be replaced (ups.status RB). Replace the pack.',
      heat: 'Your profile says the UPS sits at {0} °C. Lead-acid life roughly halves for every 8–10 °C above 25 °C; moving it out of the NAS exhaust could add about {1} year(s).',
      runtimeOk: '{0} min runtime at {1} W covers a Synology Safe Mode shutdown (about 3 min) many times over.{2}',
      runtimeShort: 'Only {0} min runtime at {1} W: a Synology Safe Mode shutdown takes about 3 min after the trigger.{2} Shorten the trigger or reduce the load.',
      runtimeOkNL: '{0} min of runtime covers a Synology Safe Mode shutdown (about 3 min) many times over.{2}',
      runtimeShortNL: 'Only {0} min of runtime: a Synology Safe Mode shutdown takes about 3 min after the trigger.{2} Shorten the trigger or reduce the load.',
      noInputV: 'This UPS does not report the input voltage over USB: voltage sags and surges cannot be recorded. Outages are.',
      keepTrigger: ' You can keep the shutdown trigger at {0} min on battery.', triggerIs: ' The trigger is {0} min on battery.',
      tipDeep: 'Keep deep tests to once a quarter and stop them at 50–60 %: every deep discharge spends cycle life. Monthly 10-second quick tests are enough in between.',
      tipProfile: 'Enter the install date of the pack in Battery profile: the age shown comes from what the UPS stores.',
      pack: 'Battery pack', editProfile: 'Edit profile', chemistry: 'Chemistry', configuration: 'Configuration', series: '{0} × {1} V in series',
      capacity: 'Capacity', upsReports: 'UPS reports', installed: 'Installed', entered: '(entered)', manufactured: 'Manufactured',
      replacementRef: 'Replacement ref.', cycles: 'Charge cycles', cyclesLogged: '{0} logged (≥ 20 %)',
      // tests
      testsIntro: 'Tests never drain the battery to 0 %. A deep test is stopped automatically at the floor you choose.',
      schedule: 'Schedule: quick {0}, deep {1}', fOff: 'off', fWeekly: 'weekly', fMonthly: 'monthly', fQuarterly: 'quarterly', fYearly: 'yearly',
      startTest: 'Start a test', quickName: 'Quick self-test · ~10 s', quickDesc: 'Checks the battery can take the load. Almost no discharge.',
      deepName: 'Safe deep test · ~{0} min', deepDesc: 'Runs on battery under the real load and stops at your floor. Measures internal resistance, capacity and SoH.',
      calName: 'Runtime calibration · disabled', calDesc: 'Runs close to 0 %. Off by default: it costs VRLA life and leaves the NAS unprotected.',
      stopWhen: 'Stop when charge reaches', alsoStops: 'The guard is the remaining charge, not a time limit. Also stops if runtime < {0} min, battery < {1} V, ups.status shows LB, or utility fails during the test.',
      floorMinNote: 'Never below {0} %: the UPS signals low battery at {1} %.',
      dsmTimeWarn: 'DSM enters Safe Mode after {0} min on battery and this test should last about {1} min: DSM would shut the NAS down during the test. Raise the floor, or set Safe Mode to "until low battery" in Control Panel › Hardware & Power › UPS.',
      startSafe: 'Start safe test', startQuick: 'Start quick test', alreadyRunning: 'A test is already running',
      unplugName: 'Guided unplug test · ~{0} min', unplugDesc: 'For UPSs that cannot test themselves: you unplug the UPS from the wall, UPS Insight follows the discharge and tells you when to plug it back in. Compares how fast the battery drains with the first guided test.',
      unplugT: 'Guided', unplugTestName: 'Guided unplug test', startUnplug: 'Start the guided test',
      confirmUnplug: 'Guided test: unplug the UPS from the wall socket within 5 minutes, and leave the NAS plugged into the UPS. You will be asked to plug it back in at {0} % (about {1} min). Continue?',
      unplugDsmWarn: 'DSM will see a power cut. Check Control Panel › Hardware & Power › UPS first: if DSM enters Safe Mode after less than about {0} min on battery, it will shut the NAS down during the test. UPS Insight cannot read this setting.',
      dateIgnored: '(factory default, ignored)', clientsTestWarn: 'This NAS is a network UPS server with {0} client(s): they will also see the UPS on battery during the test, and each follows its own Safe Mode setting. Check them too.',
      unplugAck: 'I checked DSM\'s Safe Mode setting', unplugNow: 'Unplug the UPS from the wall socket now, and leave the NAS plugged into the UPS. The test waits up to 5 minutes.',
      plugBackNow: 'Plug the UPS back into the wall socket now.', capIdx: 'capacity {0} %',
      reason_not_unplugged: 'not unplugged in time', reason_plugged_early: 'plugged back early', reason_not_plugged_back: 'not plugged back', reason_stopped: 'UPS Insight stopped', reason_no_charge: 'no charge reading',
      ev_plugBack: 'Asked to plug the UPS back in (charge {0} %)',
      knownLoad: 'NAS power draw', knownLoadNote: 'W · when the UPS reads 0 W (DS920+: about 32 W)', fromProfile: 'from the profile',
      running: '{0} running', deepTestName: 'Safe deep test', quickTestName: 'Quick self-test', onBattTest: 'On battery · test', elapsed: 'elapsed', stopsAt: 'stops at {0} % · about {1} min left', floorAt: 'floor {0} %',
      voltStart: 'Battery voltage · start {0} V', stepTo: 'step to {0} V → IR {1} mΩ', projected: 'projected stop {0}',
      voltage: 'Voltage', current: 'Current', runtimeLeft: 'Runtime left', usedSoFar: 'Used so far', stopTest: 'Stop test and return to utility',
      stopNote: 'Sends test.battery.stop. The NAS keeps running.', stopping: 'Stopping…', waitingOB: 'Waiting for the UPS to go on battery…',
      lastTest: 'Last test', noTestYet: 'No test has been run yet.', history: 'Test history', date: 'Date', type: 'Type', duration: 'Duration',
      chargeEnd: 'Charge end', irCol: 'IR', sohCol: 'SoH', result: 'Result', quickT: 'Quick', deepT: 'Safe deep', scheduledT: '(scheduled)',
      rPassed: 'Passed', rWarning: 'Warning', rFailed: 'Failed', rAborted: 'Aborted', atFloor: 'stopped at floor', floorSuffix: '(floor)',
      reason_floor: 'stopped at floor', reason_user: 'stopped by you', reason_utility: 'utility failed', reason_low_battery: 'low battery reached',
      reason_voltage: 'voltage limit', reason_runtime: 'runtime limit', reason_timeout: 'time limit', reason_ups: 'ended by the UPS',
      reason_not_started: 'UPS did not go on battery', reason_ups_refused: 'refused by the UPS', reason_stop_ignored: 'stop ignored by the UPS', reason_link: 'UPS link lost',
      confirmDeep: 'Start a safe deep test? The NAS runs on battery until the charge reaches {0} % (about {1} min). It stops at once if utility power fails.',
      confirmQuick: 'Start a 10-second quick test?', testStarted: 'Test started', testFailedMsg: 'The test cannot start: {0}',
      why_no_ups: 'the UPS is not reachable', why_test_running: 'a test is already running', why_not_supported: 'this UPS does not offer this test over USB',
      why_no_stop_command: 'this UPS cannot stop a test on command, so a safe deep test is not possible', why_not_on_utility: 'the UPS is not on utility power',
      why_low_battery: 'the battery is low', why_not_charged: 'the battery must be charged to at least 90 % and 20 points above the floor', why_runtime_short: 'the runtime is too short for a safe test',
      why_no_charge: 'the UPS does not report the battery charge, which the safe test relies on', reason_no_charge: 'battery charge no longer reported',
      why_no_helper: 'commands to the UPS are not enabled on this NAS (see Battery tests)',
      noHelper: 'Monitoring works. Commands to the UPS (battery tests, beeper) need a one-time step by an administrator, because DSM does not give root to third-party packages:',
      noHelperSteps: ['Control Panel › Task Scheduler › Create › Triggered Task › User-defined script.', 'General: User root, Event Boot-up.', 'Task Settings › Run command: paste the line below (Copy button), then OK.', 'Select the task and click Run. It starts at each boot by itself.'],
      noHelperAfter: 'The task starts a small root watcher, which keeps the monitor running with a root helper reduced to the right to reach the UPS driver, also after package updates; the monitor itself runs without privileges. Nothing runs as root unless it matches the fingerprint of the installed package. DSM\'s UPS service and settings are not touched. To undo: delete the task and restart the NAS.', copyCmd: 'Copy', copied: 'Copied', rootTaskLast: 'Root task: {0} ({1})', driverUnreachable: 'Commands to the UPS are set up, but the last check could not reach DSM\'s UPS driver ({0}). Check that the UPS is connected and enabled in Control Panel › Hardware & Power › UPS.',
      cmdRoute: 'Commands to the UPS', routehelper: 'enabled (root part of the service)', routeroot: 'enabled (root)', routenone: 'not enabled: monitoring only',
      why_utility_unstable: 'the input voltage is close to the transfer point',
      reason_dsm_trigger: 'ended before DSM\'s Safe Mode trigger', why_service_not_running: 'the monitoring service is not running',
      schedTitle: 'Test schedule', quickEvery: 'Quick test', deepEvery: 'Safe deep test', onDay: 'Day of month', atHour: 'Start time', save: 'Save', cancel: 'Cancel',
      // profile
      profileTitle: 'Battery profile & policy', profileIntro: 'What the UPS can\'t report over USB, you enter once. UPS Insight uses it for health estimates and advice.',
      tabBattery: 'Battery & alerts', tabShutdown: 'Shutdown & network', tabNut: 'NUT variables',
      chemAgm: 'VRLA AGM (standard life)', chemAgmLong: 'VRLA AGM (long life)', chemGel: 'VRLA gel', chemLfp: 'Lithium iron phosphate (LiFePO4)',
      packVoltage: 'Nominal pack voltage', blocks: 'Blocks in series', capPerBlock: 'Capacity per block', ahAt: 'Ah at C20 → {0} Wh pack',
      installedOn: 'Installed on', brandRef: 'Brand / reference', roomTemp: 'Room temperature', noSensor: '°C · the UPS has no temperature sensor',
      hasSensor: '°C · the UPS reports {0} °C', expectedLife: 'Expected life', lifeText: '{0}–{1} years at 20–25 °C · about {2} years at {3} °C',
      swapText: 'After a battery swap, press New battery installed: it resets the resistance baseline, the cycle count and battery.date on the UPS where the driver allows it.',
      newBattery: 'New battery installed…', newBatteryTitle: 'New battery installed', newBatteryDate: 'Installation date', setUpsDate: 'Also write the date to the UPS (battery.date)',
      newBatteryDone: 'New battery recorded', alertsTitle: 'Alerts', alertsInfo: 'Sent through DSM Notification Center (desktop, email, push, SMS).',
      aOnBattery: 'UPS on battery (ups.status OB)', aLow: 'Low battery (LB) or runtime under', aReplace: 'UPS asks for battery replacement (RB)',
      aSoh: 'State of Health below', aIr: 'Internal resistance up more than', aAge: 'Battery older than', years: 'years', minutes: 'min',
      aTest: 'Battery test failed or was aborted', aInput: 'Input voltage outside', aLink: 'UPS USB link lost', aFreq: 'Input frequency outside its tolerance',
      reset: 'Reset', apply: 'Apply', saved: 'Settings saved', saveFailed: 'Could not save the settings',
      shutdownTitle: 'Shutdown (DSM Safe Mode)', shutdownText: 'DSM shuts the NAS down in Safe Mode; UPS Insight never changes that. Set it in Control Panel › Hardware & Power › UPS.',
      safeTrigger: 'Safe Mode trigger', runtimeNow: 'Runtime at current load', margin: 'Margin', unknownSyno: 'not found in DSM\'s settings',
      nutConn: 'NUT server', nutHost: 'Server', nutPort: 'Port', nutUps: 'UPS name', autoUps: 'automatic', pollEvery: 'Read every', seconds: 's',
      nutConnHelp: 'DSM runs NUT\'s upsd for a USB UPS: keep 127.0.0.1. For a UPS served by another NAS, enter its address (read-only; tests need a local UPS).',
      netTitle: 'Network UPS server', netClients: 'Clients connected', testLimits: 'Safe test limits', floorL: 'Deep test floor', minRuntime: 'Stop if runtime under',
      minVolt: 'Stop if battery under', autoVolt: 'auto ({0} V)', maxDur: 'Longest test', upsSettings: 'Settings stored in the UPS', sensitivity: 'Input sensitivity',
      transferLow: 'Transfer to battery below', transferHigh: 'Transfer to battery above', chargeLowL: 'Low battery at', runtimeLowL: 'Low battery when runtime under',
      readOnly: 'Shown as the UPS reports them; change them with the UPS\'s own tools.',
      nutVars: 'Variables', nutCmds: 'Instant commands', name: 'Name', value: 'Value', description: 'Description', writable: 'writable', usedByApp: 'used by UPS Insight',
      nutVarsHelp: 'Everything NUT\'s driver reads from the UPS over USB, with NUT\'s descriptions. Updated every hour; refresh to read again.', refresh: 'Refresh',
      // service
      stoppedTitle: 'The monitoring service is not running',
      stoppedText: 'Monitoring runs as a system service that DSM starts and stops with this package. If it does not start within a minute, stop UPS Insight in Package Center and run it again.',
      lostText: 'UPS Insight cannot read the UPS from the NUT server ({0}). Check that the UPS is connected by USB and that UPS support is enabled in Control Panel › Hardware & Power › UPS.',
      diag: 'Download diagnostic file', loading: 'Loading…', sessionExpired: 'Your DSM session has expired or you are not an administrator.',
      // power events
      powerIntro: 'Every outage, voltage and frequency incident the UPS has seen, with the voltage history. Kept for {0} days (Alerts & shutdown › History).',
      r24h: '24 h', r7d: '7 days', r30d: '30 days', r90d: '90 days', r1y: '1 year', exportEvents: 'Export (CSV)',
      cOutages: 'Outages', cOutagesSub: '{0} on battery in total', cSags: 'Voltage sags', cSagsSub: 'lowest {0} V', cSwells: 'Voltage surges', cSwellsSub: 'highest {0} V',
      cFreq: 'Frequency incidents', cFreqSub: '{0}–{1} Hz', noneSub: 'none in this period',
      cEnergy: 'Energy used', cEnergySub: 'over {0} measured', cAvgW: 'Average power', cAvgWSub: 'peak {0} W', cYear: 'Per year at this rate',
      cCost: 'Cost over the period', cCostSub: 'at {0} per kWh', cCostOff: 'Set a price per kWh in Alerts & shutdown › Power quality.', cPerYear: '{0} per year',
      estPower: 'est.: from the NAS power entered in the battery profile',
      voltChart: 'Input voltage', avgV: 'average', rangeV: 'min–max', limitsV: 'incident limits', onBattBand: 'on battery',
      freqChart: 'Input frequency', noFreq: 'This UPS does not report the input frequency.',
      incidentsT: 'Incidents', fAll: 'All', fOther: 'Other', inc_outage: 'Outage', inc_sag: 'Voltage sag', inc_swell: 'Voltage surge', inc_frequency: 'Frequency',
      inc_overload: 'Overload', inc_lowBattery: 'Low battery', inc_linkLost: 'UPS link lost', startCol: 'Start', extreme: 'Extreme', details: 'Details',
      inProgress: 'in progress', lessThan: '< {0} s', dOutage: 'charge {0} → {1} %', dReason: 'cause: {0}', dReasonGuess: 'cause (from the input voltage): {0}', dIr: 'battery resistance {0} mΩ', cause_blackout: 'power cut', cause_lowVoltage: 'low voltage', cause_highVoltage: 'high voltage', dAvr: 'AVR {0} s', dLimit: 'limit {0} V',
      dFreq: 'nominal {0} Hz ± {1}', dRuntime: 'runtime down to {0} min', dBefore: 'input {0} V before',
      noIncidents: 'No incident in this period.', resolution: 'Read every {0} s: shorter incidents only show through the UPS\'s own flags (AVR, on battery).',
      // history & diagnostics
      histTitle: 'History & diagnostics', histTitleStable: 'History', keepFor: 'Keep history and events', days: 'days',
      keepHelp: '1 to 365 days (1 month by default): voltage per minute, incidents and events. The daily battery summary is kept for good.',
      storageUsed: 'Disk used: history {0} · debug log {1}', storageUsedStable: 'Disk used: history {0}', debugLog: 'Detailed debug log (beta)',
      debugHelp: 'Records the UPS readings, commands and test steps in debug.log (at most 8 MB). Send the diagnostic file with any problem report.',
      powerTitle: 'Power quality', sagL: 'Sag: more than', swellL: 'Surge: more than', belowNom: '% below nominal', aboveNom: '% above nominal',
      priceL: 'Electricity price', perKwh: 'per kWh', curPh: '€', priceHelp: 'For the energy cost on Power events. 0 hides it.',
      freqL: 'Frequency off by more than', powerHelp: 'Nominal {0} V · {1} Hz, as the UPS reports. Recorded while on utility.',
      // events
      ev_onBattery: 'On battery — input {0} V', ev_onBatteryReason: 'On battery — {1}', ev_powerRestored: 'Utility power restored after {0}',
      ev_lowBattery: 'Low battery: {0} %, {1} min left', ev_replaceBattery: 'The UPS asks for battery replacement', ev_linkLost: 'UPS link lost ({0})',
      ev_linkRestored: 'UPS link restored', ev_inputOut: 'Input voltage {0} V outside {1}–{2} V', ev_overload: 'Overload: {0} %',
      ev_testResult: 'Self-test by the UPS: {0}', ev_testStarted: '{0} test started ({1})', ev_testDone: '{0} test {1}{2}', ev_sohLow: 'State of Health {0} %',
      ev_irHigh: 'Internal resistance up {0} %', ev_batteryOld: 'Battery is {0} old', ev_newBattery: 'New battery installed ({0})',
      ev_sag: 'Voltage sag: {0} V for {1}', ev_swell: 'Voltage surge: {0} V for {1}', ev_frequency: 'Frequency {0}–{1} Hz for {2}', ev_alarm: 'UPS alarm: {0}',
      ev_outletOff: 'Outlet switched off by the UPS: {0}', ev_outletOn: 'Outlet switched back on: {0}',
      outletOn: 'on', outletOff: 'off', outletEco: 'energy saving', outletMain: 'Main outlet', outletN: 'Outlet {0}',
      ecoWarn: 'Energy saving is on: the UPS switches off {0} whenever the Main outlet draws less than {1} VA. Keep the NAS off these outlets.',
      manual: 'manual', scheduled: 'scheduled', passedEv: 'passed', ago: '{0} ago', inDays: 'in {0}',
      y: 'y', m: 'm', d: 'd', h: 'h', min: 'min', s: 's', quarter: 'Q{0} {1}',
      months: ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'],
      monthsLong: ['January', 'February', 'March', 'April', 'May', 'June', 'July', 'August', 'September', 'October', 'November', 'December']
    },
    fre: {
      overview: 'Vue d\'ensemble', health: 'Santé de la batterie', tests: 'Tests de batterie', power: 'Événements secteur', profile: 'Profil de batterie', alerts: 'Alertes et arrêt',
      polling: 'Lecture toutes les {0} s', demo: 'Données de démonstration',
      stOnline: 'En ligne · Sur secteur', stOnBattery: 'Sur batterie · Coupure secteur', stTest: 'Sur batterie · Test de batterie',
      stLow: 'Batterie faible · Arrêt imminent', stBypass: 'En dérivation (bypass)', stOff: 'Sortie de l\'onduleur coupée', stLost: 'Onduleur injoignable', stUnknown: 'État inconnu',
      fullyCharged: 'Batterie chargée', charging: 'En charge · {0} %', discharging: 'En décharge · {0} %',
      lastTestAgo: 'Dernier autotest {0} {1}', passedW: 'réussi', failedW: 'échoué', abortedW: 'interrompu', warningW: 'avec avertissement',
      quickTest: 'Test rapide (10 s)', deepTest: 'Test profond sûr…', mute: 'Couper le bip de l\'onduleur', muted: 'Bip coupé', unmute: 'Réactiver le bip de l\'onduleur', unmuted: 'Bip réactivé',
      battery: 'Batterie', charged: 'Chargée', chargingPill: 'En charge', onBatteryPill: 'Sur batterie', charge: 'charge',
      runtimeAtLoad: 'Autonomie à la charge actuelle', battVoltage: 'Tension batterie', nominal: '{0} V nominal', lowThreshold: 'Seuil de batterie faible',
      powerPath: 'Chemin de l\'énergie', input: 'Entrée', ups: 'Onduleur', output: 'Sortie', toNas: 'vers le NAS', line: 'Secteur', onBatt: 'Batterie', bypass: 'Bypass', off: 'Coupé',
      avrIdle: 'AVR inactif', avrTrim: 'AVR abaisse', avrBoost: 'AVR relève', load: 'Charge', ofW: '{0} W sur {1} W',
      transfers: 'Bascule sur batterie sous {0} V ou au-dessus de {1} V · {2} bascule(s) en 24 h',
      healthCard: 'Santé de la batterie', est: 'est.', sohWord: 'État de santé', good: 'Bon', fair: 'Moyen', poor: 'À remplacer', unknownW: 'Inconnu',
      internalRes: 'Résist. interne', age: 'Âge', since: 'depuis {0}', replaceBy: 'À remplacer vers', perYear: '{0} % / 1 an', viewHealth: 'Voir le détail de la santé →',
      loadVolt24: 'Charge et tension d\'entrée — 24 dernières heures', loadPct: 'Charge %', inputV: 'Entrée V', now: 'maintenant', sagNote: '{0} creux {1} V · {2} s sur batterie',
      runtime12: 'Autonomie à 100 W — 12 mois', recentEvents: 'Événements récents', device: 'Appareil', model: 'Modèle', serial: 'Numéro de série', firmware: 'Firmware',
      connection: 'Connexion', netServer: 'Serveur UPS réseau', clients: 'Activé · {0} client(s)', serverOff: 'Désactivé', safeMode: 'Mode sécurisé Synology',
      safeAfter: 'Après {0} min sur batterie', safeLow: 'Quand l\'onduleur signale une batterie faible', today: 'Aujourd\'hui', noData: 'Pas encore assez de données', none: '—',
      healthIntro: 'Les estimations combinent les relevés NUT, votre profil de batterie et l\'historique des tests. Les valeurs marquées est. sont calculées par UPS Insight.',
      exportCsv: 'Exporter le rapport (CSV)', runDeep: 'Lancer un test profond sûr…', soh: 'État de santé', sohSub: '{0} · autonomie comparée au modèle de Peukert',
      usable: 'Capacité utilisable', usableSub: 'sur {0} Wh nominaux ({1} × {2} V {3} Ah)', irCard: 'Résistance interne', irSub: '{0} % par rapport à la référence de {1} mΩ',
      irNone: 'Mesurée à chaque test profond sûr', battAge: 'Âge de la batterie', designLife: 'Durée de vie nominale {0}–{1} ans à 20–25 °C',
      irTrend: 'Évolution de la résistance interne', measured: 'Mesurée à chaque test', replaceAt: 'Remplacer à +50 %',
      irHelp: 'Saut de tension ÷ courant batterie quand un test profond sûr fait passer la charge sur batterie. La valeur inclut l\'écart de la tension de floating : seule sa hausse par rapport à la première mesure du pack est significative.',
      dischargeCurve: 'Courbe de décharge — dernier test sûr', whenNew: 'À neuf', stepNote: 'ΔV {0} V pour un saut de {1} A → {2} mΩ', stoppedAt: 'arrêté à {0} %', noCurve: 'Aucun test profond sûr pour l\'instant',
      advice: 'Conseils pour votre batterie', kPlan: 'Prévoir', kHeat: 'Chaleur', kOk: 'OK', kWarn: 'À vérifier', kTip: 'Astuce', kReplace: 'Remplacer',
      planIr: 'La résistance a augmenté de {0} % en {1}, ce qui est normal pour cette technologie à cet âge. Commandez un pack de remplacement quand elle atteint +50 % (≈ {2} mΩ) ou que l\'état de santé passe sous 70 % — prévu vers {3}.',
      planDate: 'Commandez un pack de remplacement vers {0} ({1}).', planUnknown: 'Lancez un test profond sûr et complétez le profil de batterie pour obtenir une date de remplacement.',
      whyAge: 'fin de la durée de vie attendue à votre température ambiante', whySoh: 'l\'état de santé atteindra 70 %', whyIr: 'la résistance atteindra +50 %', whyUps: 'l\'onduleur le demande',
      replaceNow: 'La batterie est usée : état de santé {0} %, résistance {1} % au-dessus de sa référence. Remplacez le pack.',
      replaceUps: 'L\'onduleur signale que sa batterie doit être remplacée (ups.status RB). Remplacez le pack.',
      heat: 'Votre profil indique que l\'onduleur est à {0} °C. La durée de vie du plomb est environ divisée par deux tous les 8–10 °C au-dessus de 25 °C ; l\'éloigner de l\'air chaud du NAS pourrait lui faire gagner environ {1} an(s).',
      runtimeOk: '{0} min d\'autonomie à {1} W couvrent largement un arrêt en mode sécurisé Synology (environ 3 min).{2}',
      runtimeShort: 'Seulement {0} min d\'autonomie à {1} W : un arrêt en mode sécurisé Synology prend environ 3 min après le déclenchement.{2} Raccourcissez le délai ou réduisez la charge.',
      runtimeOkNL: '{0} min d\'autonomie couvrent largement un arrêt en mode sécurisé Synology (environ 3 min).{2}',
      runtimeShortNL: 'Seulement {0} min d\'autonomie : un arrêt en mode sécurisé Synology prend environ 3 min après le déclenchement.{2} Raccourcissez le délai ou réduisez la charge.',
      noInputV: 'Cet onduleur ne transmet pas la tension d\'entrée par USB : les creux de tension et surtensions ne peuvent pas être enregistrés. Les coupures le sont.',
      keepTrigger: ' Vous pouvez garder le déclenchement de l\'arrêt à {0} min sur batterie.', triggerIs: ' Le déclenchement est à {0} min sur batterie.',
      tipDeep: 'Limitez les tests profonds à un par trimestre et arrêtez-les à 50–60 % : chaque décharge profonde consomme des cycles. Un test rapide de 10 secondes par mois suffit entre les deux.',
      tipProfile: 'Indiquez la date d\'installation du pack dans le profil de batterie : l\'âge affiché vient de ce que l\'onduleur enregistre.',
      pack: 'Pack de batterie', editProfile: 'Modifier le profil', chemistry: 'Technologie', configuration: 'Configuration', series: '{0} × {1} V en série',
      capacity: 'Capacité', upsReports: 'L\'onduleur indique', installed: 'Installée', entered: '(saisie)', manufactured: 'Fabriquée',
      replacementRef: 'Réf. de remplacement', cycles: 'Cycles de charge', cyclesLogged: '{0} enregistrés (≥ 20 %)',
      testsIntro: 'Les tests ne vident jamais la batterie jusqu\'à 0 %. Un test profond s\'arrête automatiquement au seuil choisi.',
      schedule: 'Planification : rapide {0}, profond {1}', fOff: 'désactivé', fWeekly: 'hebdomadaire', fMonthly: 'mensuel', fQuarterly: 'trimestriel', fYearly: 'annuel',
      startTest: 'Lancer un test', quickName: 'Autotest rapide · ~10 s', quickDesc: 'Vérifie que la batterie supporte la charge. Décharge quasi nulle.',
      deepName: 'Test profond sûr · ~{0} min', deepDesc: 'Fonctionne sur batterie avec la charge réelle et s\'arrête à votre seuil. Mesure la résistance interne, la capacité et l\'état de santé.',
      calName: 'Calibration de l\'autonomie · désactivée', calDesc: 'Descend presque à 0 %. Désactivée par défaut : elle use la batterie VRLA et laisse le NAS sans protection.',
      stopWhen: 'Arrêter quand la charge atteint', alsoStops: 'La protection est la charge restante, pas une durée. S\'arrête aussi si l\'autonomie passe sous {0} min, la batterie sous {1} V, si ups.status indique LB ou si le secteur est coupé pendant le test.',
      floorMinNote: 'Jamais sous {0} % : l\'onduleur signale une batterie faible à {1} %.',
      dsmTimeWarn: 'DSM passe en mode sécurisé après {0} min sur batterie et ce test devrait durer environ {1} min : DSM arrêterait le NAS pendant le test. Relevez le seuil, ou réglez le mode sécurisé sur « jusqu\'à batterie faible » dans Panneau de configuration › Matériel et alimentation › UPS.',
      startSafe: 'Lancer le test sûr', startQuick: 'Lancer le test rapide', alreadyRunning: 'Un test est déjà en cours',
      unplugName: 'Test guidé par débranchement · ~{0} min', unplugDesc: 'Pour les onduleurs qui ne savent pas se tester : vous débranchez l\'onduleur du mur, UPS Insight suit la décharge et vous dit quand le rebrancher. Compare la vitesse de décharge avec le premier test guidé.',
      unplugT: 'Guidé', unplugTestName: 'Test guidé par débranchement', startUnplug: 'Lancer le test guidé',
      confirmUnplug: 'Test guidé : débranchez l\'onduleur de la prise murale dans les 5 minutes, en laissant le NAS branché sur l\'onduleur. Il vous sera demandé de le rebrancher à {0} % (environ {1} min). Continuer ?',
      unplugDsmWarn: 'DSM verra une coupure de courant. Vérifiez d\'abord Panneau de configuration › Matériel et alimentation › UPS : si DSM passe en mode sécurisé après moins d\'environ {0} min sur batterie, il arrêtera le NAS pendant le test. UPS Insight ne peut pas lire ce réglage.',
      dateIgnored: '(valeur d\'usine, ignorée)', clientsTestWarn: 'Ce NAS est un serveur UPS réseau avec {0} client(s) : ils verront aussi l\'onduleur sur batterie pendant le test, et chacun suit son propre réglage de mode sécurisé. Vérifiez-les aussi.',
      unplugAck: 'J\'ai vérifié le réglage du mode sécurisé de DSM', unplugNow: 'Débranchez maintenant l\'onduleur de la prise murale, en laissant le NAS branché sur l\'onduleur. Le test attend jusqu\'à 5 minutes.',
      plugBackNow: 'Rebranchez maintenant l\'onduleur sur la prise murale.', capIdx: 'capacité {0} %',
      reason_not_unplugged: 'pas débranché à temps', reason_plugged_early: 'rebranché trop tôt', reason_not_plugged_back: 'pas rebranché', reason_stopped: 'UPS Insight arrêté', reason_no_charge: 'pas de mesure de charge',
      ev_plugBack: 'Demande de rebrancher l\'onduleur (charge {0} %)',
      knownLoad: 'Consommation du NAS', knownLoadNote: 'W · si l\'onduleur indique 0 W (DS920+ : environ 32 W)', fromProfile: 'd\'après le profil',
      running: '{0} en cours', deepTestName: 'Test profond sûr', quickTestName: 'Autotest rapide', onBattTest: 'Sur batterie · test', elapsed: 'écoulé', stopsAt: 'arrêt à {0} % · environ {1} min restantes', floorAt: 'seuil {0} %',
      voltStart: 'Tension batterie · départ {0} V', stepTo: 'saut à {0} V → RI {1} mΩ', projected: 'arrêt prévu {0}',
      voltage: 'Tension', current: 'Courant', runtimeLeft: 'Autonomie restante', usedSoFar: 'Consommé', stopTest: 'Arrêter le test et revenir sur secteur',
      stopNote: 'Envoie test.battery.stop. Le NAS continue de fonctionner.', stopping: 'Arrêt…', waitingOB: 'En attente du passage sur batterie…',
      lastTest: 'Dernier test', noTestYet: 'Aucun test n\'a encore été lancé.', history: 'Historique des tests', date: 'Date', type: 'Type', duration: 'Durée',
      chargeEnd: 'Charge finale', irCol: 'RI', sohCol: 'Santé', result: 'Résultat', quickT: 'Rapide', deepT: 'Profond sûr', scheduledT: '(planifié)',
      rPassed: 'Réussi', rWarning: 'Avertissement', rFailed: 'Échoué', rAborted: 'Interrompu', atFloor: 'arrêté au seuil', floorSuffix: '(seuil)',
      reason_floor: 'arrêté au seuil', reason_user: 'arrêté par vous', reason_utility: 'coupure secteur', reason_low_battery: 'batterie faible atteinte',
      reason_voltage: 'limite de tension', reason_runtime: 'limite d\'autonomie', reason_timeout: 'durée maximale', reason_ups: 'terminé par l\'onduleur',
      reason_not_started: 'l\'onduleur n\'est pas passé sur batterie', reason_ups_refused: 'refusé par l\'onduleur', reason_stop_ignored: 'arrêt ignoré par l\'onduleur', reason_link: 'liaison avec l\'onduleur perdue',
      confirmDeep: 'Lancer un test profond sûr ? Le NAS fonctionne sur batterie jusqu\'à {0} % de charge (environ {1} min). Le test s\'arrête aussitôt en cas de coupure secteur.',
      confirmQuick: 'Lancer un test rapide de 10 secondes ?', testStarted: 'Test lancé', testFailedMsg: 'Le test ne peut pas démarrer : {0}',
      why_no_ups: 'l\'onduleur est injoignable', why_test_running: 'un test est déjà en cours', why_not_supported: 'cet onduleur ne propose pas ce test par USB',
      why_no_stop_command: 'cet onduleur ne sait pas arrêter un test sur commande : un test profond sûr est impossible', why_not_on_utility: 'l\'onduleur n\'est pas sur secteur',
      why_low_battery: 'la batterie est faible', why_not_charged: 'la batterie doit être chargée à au moins 90 % et 20 points au-dessus du seuil', why_runtime_short: 'l\'autonomie est trop courte pour un test sûr',
      why_no_charge: 'l\'onduleur ne transmet pas la charge de la batterie, sur laquelle repose le test sûr', reason_no_charge: 'charge de la batterie plus transmise',
      why_no_helper: 'les commandes vers l\'onduleur ne sont pas activées sur ce NAS (voir Tests de batterie)',
      noHelper: 'La surveillance fonctionne. Les commandes vers l\'onduleur (tests de batterie, bip) demandent une étape unique par un administrateur, car DSM ne donne pas les droits root aux paquets tiers :',
      noHelperSteps: ['Panneau de configuration › Planificateur de tâches › Créer › Tâche déclenchée › Script défini par l\'utilisateur.', 'Général : utilisateur root, événement Démarrage.', 'Paramètres de tâche › Exécuter la commande : collez la ligne ci-dessous (bouton Copier), puis OK.', 'Sélectionnez la tâche et cliquez sur Exécuter. Elle se relance ensuite seule à chaque démarrage.'],
      noHelperAfter: 'La tâche lance un petit superviseur root, qui maintient la surveillance avec une partie root réduite au droit d\'atteindre le pilote de l\'onduleur, y compris après les mises à jour du paquet ; la surveillance elle-même tourne sans privilège. Rien n\'est exécuté en root sans correspondre à l\'empreinte du paquet installé. Le service et les réglages UPS de DSM ne sont pas modifiés. Pour annuler : supprimez la tâche et redémarrez le NAS.', copyCmd: 'Copier', copied: 'Copié', rootTaskLast: 'Tâche root : {0} ({1})', driverUnreachable: 'Les commandes vers l\'onduleur sont configurées, mais la dernière vérification n\'a pas pu joindre le pilote UPS de DSM ({0}). Vérifiez que l\'onduleur est branché et activé dans Panneau de configuration › Matériel et alimentation › UPS.',
      cmdRoute: 'Commandes vers l\'onduleur', routehelper: 'activées (partie root du service)', routeroot: 'activées (root)', routenone: 'non activées : surveillance seule',
      why_utility_unstable: 'la tension d\'entrée est proche du seuil de bascule',
      reason_dsm_trigger: 'terminé avant le déclenchement du mode sécurisé de DSM', why_service_not_running: 'le service de surveillance est arrêté',
      schedTitle: 'Planification des tests', quickEvery: 'Test rapide', deepEvery: 'Test profond sûr', onDay: 'Jour du mois', atHour: 'Heure de début', save: 'Enregistrer', cancel: 'Annuler',
      profileTitle: 'Profil de batterie et règles', profileIntro: 'Ce que l\'onduleur ne peut pas transmettre par USB, vous le saisissez une fois. UPS Insight s\'en sert pour les estimations et les conseils.',
      tabBattery: 'Batterie et alertes', tabShutdown: 'Arrêt et réseau', tabNut: 'Variables NUT',
      chemAgm: 'VRLA AGM (durée de vie standard)', chemAgmLong: 'VRLA AGM (longue durée)', chemGel: 'VRLA gel', chemLfp: 'Lithium fer phosphate (LiFePO4)',
      packVoltage: 'Tension nominale du pack', blocks: 'Blocs en série', capPerBlock: 'Capacité par bloc', ahAt: 'Ah à C20 → pack de {0} Wh',
      installedOn: 'Installée le', brandRef: 'Marque / référence', roomTemp: 'Température ambiante', noSensor: '°C · l\'onduleur n\'a pas de sonde de température',
      hasSensor: '°C · l\'onduleur indique {0} °C', expectedLife: 'Durée de vie attendue', lifeText: '{0}–{1} ans à 20–25 °C · environ {2} ans à {3} °C',
      swapText: 'Après un changement de batterie, cliquez sur Nouvelle batterie installée : la référence de résistance, le nombre de cycles et battery.date sur l\'onduleur (si le pilote le permet) sont réinitialisés.',
      newBattery: 'Nouvelle batterie installée…', newBatteryTitle: 'Nouvelle batterie installée', newBatteryDate: 'Date d\'installation', setUpsDate: 'Écrire aussi la date dans l\'onduleur (battery.date)',
      newBatteryDone: 'Nouvelle batterie enregistrée', alertsTitle: 'Alertes', alertsInfo: 'Envoyées par le Centre de notifications de DSM (bureau, e-mail, push, SMS).',
      aOnBattery: 'Onduleur sur batterie (ups.status OB)', aLow: 'Batterie faible (LB) ou autonomie sous', aReplace: 'L\'onduleur demande le remplacement de la batterie (RB)',
      aSoh: 'État de santé sous', aIr: 'Résistance interne en hausse de plus de', aAge: 'Batterie plus vieille que', years: 'ans', minutes: 'min',
      aTest: 'Test de batterie échoué ou interrompu', aInput: 'Tension d\'entrée hors de', aLink: 'Liaison USB avec l\'onduleur perdue', aFreq: 'Fréquence d\'entrée hors de sa tolérance',
      reset: 'Réinitialiser', apply: 'Appliquer', saved: 'Paramètres enregistrés', saveFailed: 'Impossible d\'enregistrer les paramètres',
      shutdownTitle: 'Arrêt (mode sécurisé DSM)', shutdownText: 'DSM arrête le NAS en mode sécurisé ; UPS Insight ne le modifie jamais. Réglez-le dans Panneau de configuration › Matériel et alimentation › UPS.',
      safeTrigger: 'Déclenchement du mode sécurisé', runtimeNow: 'Autonomie à la charge actuelle', margin: 'Marge', unknownSyno: 'introuvable dans les réglages de DSM',
      nutConn: 'Serveur NUT', nutHost: 'Serveur', nutPort: 'Port', nutUps: 'Nom de l\'onduleur', autoUps: 'automatique', pollEvery: 'Lire toutes les', seconds: 's',
      nutConnHelp: 'DSM fait tourner upsd de NUT pour un onduleur USB : gardez 127.0.0.1. Pour un onduleur servi par un autre NAS, saisissez son adresse (lecture seule ; les tests demandent un onduleur local).',
      netTitle: 'Serveur UPS réseau', netClients: 'Clients connectés', testLimits: 'Limites des tests sûrs', floorL: 'Seuil du test profond', minRuntime: 'Arrêter si l\'autonomie passe sous',
      minVolt: 'Arrêter si la batterie passe sous', autoVolt: 'auto ({0} V)', maxDur: 'Durée maximale', upsSettings: 'Réglages enregistrés dans l\'onduleur', sensitivity: 'Sensibilité d\'entrée',
      transferLow: 'Bascule sur batterie sous', transferHigh: 'Bascule sur batterie au-dessus de', chargeLowL: 'Batterie faible à', runtimeLowL: 'Batterie faible quand l\'autonomie passe sous',
      readOnly: 'Affichés tels que l\'onduleur les transmet ; modifiez-les avec les outils de l\'onduleur.',
      nutVars: 'Variables', nutCmds: 'Commandes instantanées', name: 'Nom', value: 'Valeur', description: 'Description', writable: 'modifiable', usedByApp: 'utilisée par UPS Insight',
      nutVarsHelp: 'Tout ce que le pilote NUT lit dans l\'onduleur par USB, avec les descriptions de NUT (en anglais). Mis à jour toutes les heures ; actualisez pour relire.', refresh: 'Actualiser',
      stoppedTitle: 'Le service de surveillance est arrêté',
      stoppedText: 'La surveillance est un service système que DSM démarre et arrête avec ce paquet. S\'il ne démarre pas dans la minute, arrêtez UPS Insight dans le Centre de paquets puis relancez-le.',
      lostText: 'UPS Insight ne peut pas lire l\'onduleur sur le serveur NUT ({0}). Vérifiez que l\'onduleur est branché en USB et que la prise en charge UPS est activée dans Panneau de configuration › Matériel et alimentation › UPS.',
      diag: 'Télécharger le fichier de diagnostic', loading: 'Chargement…', sessionExpired: 'Votre session DSM a expiré ou vous n\'êtes pas administrateur.',
      powerIntro: 'Toutes les coupures et tous les incidents de tension et de fréquence vus par l\'onduleur, avec l\'historique de la tension. Conservés {0} jours (Alertes et arrêt › Historique).',
      r24h: '24 h', r7d: '7 jours', r30d: '30 jours', r90d: '90 jours', r1y: '1 an', exportEvents: 'Exporter (CSV)',
      cOutages: 'Coupures', cOutagesSub: '{0} sur batterie au total', cSags: 'Creux de tension', cSagsSub: 'minimum {0} V', cSwells: 'Surtensions', cSwellsSub: 'maximum {0} V',
      cFreq: 'Incidents de fréquence', cFreqSub: '{0}–{1} Hz', noneSub: 'aucun sur la période',
      cEnergy: 'Énergie consommée', cEnergySub: 'sur {0} mesurés', cAvgW: 'Puissance moyenne', cAvgWSub: 'pic {0} W', cYear: 'Sur un an à ce rythme',
      cCost: 'Coût sur la période', cCostSub: 'à {0} le kWh', cCostOff: 'Indiquez le prix du kWh dans Alertes et arrêt › Qualité du secteur.', cPerYear: '{0} par an',
      estPower: 'est. : d\'après la puissance du NAS saisie dans le profil de batterie',
      voltChart: 'Tension d\'entrée', avgV: 'moyenne', rangeV: 'min–max', limitsV: 'seuils d\'incident', onBattBand: 'sur batterie',
      freqChart: 'Fréquence d\'entrée', noFreq: 'Cet onduleur ne transmet pas la fréquence d\'entrée.',
      incidentsT: 'Incidents', fAll: 'Tous', fOther: 'Autres', inc_outage: 'Coupure', inc_sag: 'Creux de tension', inc_swell: 'Surtension', inc_frequency: 'Fréquence',
      inc_overload: 'Surcharge', inc_lowBattery: 'Batterie faible', inc_linkLost: 'Liaison perdue', startCol: 'Début', extreme: 'Extrême', details: 'Détails',
      inProgress: 'en cours', lessThan: '< {0} s', dOutage: 'charge {0} → {1} %', dReason: 'cause : {0}', dReasonGuess: 'cause (d\'après la tension d\'entrée) : {0}', dIr: 'résistance batterie {0} mΩ', cause_blackout: 'coupure', cause_lowVoltage: 'sous-tension', cause_highVoltage: 'surtension', dAvr: 'AVR {0} s', dLimit: 'seuil {0} V',
      dFreq: 'nominale {0} Hz ± {1}', dRuntime: 'autonomie jusqu\'à {0} min', dBefore: 'entrée {0} V avant',
      noIncidents: 'Aucun incident sur la période.', resolution: 'Lecture toutes les {0} s : les incidents plus courts n\'apparaissent que par les indicateurs de l\'onduleur (AVR, sur batterie).',
      histTitle: 'Historique et diagnostic', histTitleStable: 'Historique', keepFor: 'Conserver l\'historique et les événements', days: 'jours',
      keepHelp: 'De 1 à 365 jours (1 mois par défaut) : tension minute par minute, incidents et événements. Le résumé quotidien de la batterie est conservé sans limite.',
      storageUsed: 'Espace utilisé : historique {0} · journal de débogage {1}', storageUsedStable: 'Espace utilisé : historique {0}', debugLog: 'Journal de débogage détaillé (bêta)',
      debugHelp: 'Enregistre les relevés de l\'onduleur, les commandes et les étapes des tests dans debug.log (8 Mo au plus). Joignez le fichier de diagnostic à tout signalement de problème.',
      powerTitle: 'Qualité du secteur', sagL: 'Creux : plus de', swellL: 'Surtension : plus de', belowNom: '% sous la valeur nominale', aboveNom: '% au-dessus de la valeur nominale',
      priceL: 'Prix de l\'électricité', perKwh: 'le kWh', curPh: '€', priceHelp: 'Pour le coût de l\'énergie dans Événements secteur. 0 le masque.',
      freqL: 'Fréquence décalée de plus de', powerHelp: 'Nominal {0} V · {1} Hz, selon l\'onduleur. Enregistré quand l\'onduleur est sur secteur.',
      ev_onBattery: 'Sur batterie — entrée {0} V', ev_onBatteryReason: 'Sur batterie — {1}', ev_powerRestored: 'Secteur rétabli après {0}',
      ev_lowBattery: 'Batterie faible : {0} %, {1} min restantes', ev_replaceBattery: 'L\'onduleur demande le remplacement de la batterie', ev_linkLost: 'Liaison avec l\'onduleur perdue ({0})',
      ev_linkRestored: 'Liaison avec l\'onduleur rétablie', ev_inputOut: 'Tension d\'entrée {0} V hors de {1}–{2} V', ev_overload: 'Surcharge : {0} %',
      ev_testResult: 'Autotest de l\'onduleur : {0}', ev_testStarted: 'Test {0} lancé ({1})', ev_testDone: 'Test {0} {1}{2}', ev_sohLow: 'État de santé {0} %',
      ev_irHigh: 'Résistance interne en hausse de {0} %', ev_batteryOld: 'La batterie a {0}', ev_newBattery: 'Nouvelle batterie installée ({0})',
      ev_sag: 'Creux de tension : {0} V pendant {1}', ev_swell: 'Surtension : {0} V pendant {1}', ev_frequency: 'Fréquence {0}–{1} Hz pendant {2}', ev_alarm: 'Alarme de l\'onduleur : {0}',
      ev_outletOff: 'Prise coupée par l\'onduleur : {0}', ev_outletOn: 'Prise rallumée : {0}',
      outletOn: 'allumée', outletOff: 'coupée', outletEco: 'économie d\'énergie', outletMain: 'Prise principale', outletN: 'Prise {0}',
      ecoWarn: 'L\'économie d\'énergie est active : l\'onduleur coupe {0} dès que la prise principale consomme moins de {1} VA. N\'y branchez pas le NAS.',
      manual: 'manuel', scheduled: 'planifié', passedEv: 'réussi', ago: 'il y a {0}', inDays: 'dans {0}',
      y: 'a', m: 'm', d: 'j', h: 'h', min: 'min', s: 's', quarter: 'T{0} {1}',
      months: ['janv.', 'févr.', 'mars', 'avr.', 'mai', 'juin', 'juil.', 'août', 'sept.', 'oct.', 'nov.', 'déc.'],
      monthsLong: ['janvier', 'février', 'mars', 'avril', 'mai', 'juin', 'juillet', 'août', 'septembre', 'octobre', 'novembre', 'décembre']
    }
  };

  function dsmLang() {
    var l = '';
    try { l = (window.SYNO && SYNO.SDS && SYNO.SDS.Session && SYNO.SDS.Session.lang) || (typeof window._S === 'function' && window._S('lang')) || ''; } catch (e) { l = ''; }
    if (!l || l === 'def') l = /^fr/i.test(navigator.language || '') ? 'fre' : 'enu';
    return T[l] ? l : 'enu';
  }

  function fmt(s) {
    var a = arguments;
    return String(s).replace(/\{(\d)\}/g, function (m, i) { return a[+i + 1] === undefined || a[+i + 1] === null ? '' : a[+i + 1]; });
  }

  // ---------------------------------------------------------------- API
  var clientErrors = [];
  function noteError(msg) {
    msg = String(msg).slice(0, 1500);
    if (clientErrors.length >= 30) return;
    clientErrors.push(new Date().toISOString() + ' ' + msg);
    try { api('POST', 'm=clientlog', { message: msg }); } catch (e) { /* nothing more to do */ }
  }
  window.addEventListener('error', function (ev) {
    if (ev && ev.filename && String(ev.filename).indexOf('upsinsight') !== -1) noteError(ev.message + ' at ' + ev.filename + ':' + ev.lineno);
  });

  function api(method, query, body) {
    var headers = { 'X-Requested-With': 'XMLHttpRequest' };
    try { if (SYNO.SDS.Session.SynoToken) headers['X-SYNO-TOKEN'] = SYNO.SDS.Session.SynoToken; } catch (e) { /* dev harness */ }
    var opt = { method: method, credentials: 'same-origin', headers: headers, cache: 'no-store' };
    if (body !== undefined) { headers['Content-Type'] = 'application/json'; opt.body = JSON.stringify(body); }
    return fetch(BASE + 'api.cgi?' + query, opt).then(function (r) {
      return r.json().then(function (j) { j.httpStatus = r.status; return j; }, function () { return { ok: false, error: 'http_' + r.status, httpStatus: r.status }; });
    }, function (e) { return { ok: false, error: String(e) }; });
  }

  var ICONS = {
    overview: '<rect x="4" y="4" width="6.5" height="6.5" rx="1"/><rect x="13.5" y="4" width="6.5" height="6.5" rx="1"/><rect x="4" y="13.5" width="6.5" height="6.5" rx="1"/><rect x="13.5" y="13.5" width="6.5" height="6.5" rx="1"/>',
    health: '<rect x="3" y="7.5" width="16" height="9" rx="2"/><path d="M21 10.5v3"/><path d="M6.5 12h5"/>',
    tests: '<path d="M9.5 3.5h5M10.5 3.5v6L5.2 18.2A1.5 1.5 0 0 0 6.5 20.5h11a1.5 1.5 0 0 0 1.3-2.3L13.5 9.5v-6"/><path d="M7.5 15h9"/>',
    profile: '<path d="M4 7h10M18 7h2M4 12h4M12 12h8M4 17h12M20 17h0"/><circle cx="16" cy="7" r="2"/><circle cx="10" cy="12" r="2"/><circle cx="18" cy="17" r="2"/>',
    alerts: '<path d="M18 16v-5a6 6 0 0 0-12 0v5l-2 2h16z"/><path d="M10 21h4"/>',
    power: '<path d="M2.5 12h3l2.5-6 4 12 3-9 2 3h4.5"/>',
    bolt: '<path d="M13 3L5 14h6l-1 7 8-11h-6z"/>',
    mute: '<path d="M4 9.5h3.5L12 6v12l-4.5-3.5H4z"/><path d="M16 9.5l5 5M21 9.5l-5 5"/>',
    cal: '<rect x="4" y="5.5" width="16" height="14" rx="2"/><path d="M4 10h16M8.5 3.5v4M15.5 3.5v4"/>'
  };

  // ---------------------------------------------------------------- template
  var TEMPLATE = [
    '<v-app-instance class-name="' + APP + '.Instance">',
    '<v-app-window ref="win" :width="1312" :height="790" :min-width="980" :min-height="600" :resizable="true" syno-id="' + APP + '.Window">',
    '<div class="upsi-app" ref="root">',

    // sidebar
    '<div class="upsi-side">',
    '  <a v-for="v in views" :key="v" class="upsi-nav" :class="{on: navOn(v)}" @click="go(v)"><svg viewBox="0 0 24 24" v-html="icons[v]"></svg><span>{{ t[v] }}</span></a>',
    '  <div class="upsi-foot"><span v-if="nutText">{{ nutText }}<br></span>{{ fmtT(\'polling\', pollSeconds) }}<span v-if="demo"><br>{{ t.demo }}</span></div>',
    '</div>',

    '<div class="upsi-main">',
    '<div v-if="toast" class="upsi-toast" :class="toast.kind">{{ toast.text }}</div>',
    '<div v-if="!loaded" class="upsi-center">{{ authError ? t.sessionExpired : t.loading }}</div>',
    '<div v-else-if="!serviceRunning && view!==\'profile\'" class="upsi-pad"><div class="upsi-card"><h2>{{ t.stoppedTitle }}</h2><p>{{ t.stoppedText }}</p>',
    '  <a v-if="beta" class="upsi-link" @click="diagnostic">{{ t.diag }}</a></div></div>',

    // ======================================================= Overview
    '<div v-else-if="view===\'overview\'" class="upsi-pad">',
    '  <div class="upsi-card upsi-statusbar"><i class="upsi-led" :class="status.level"></i><div class="grow"><div class="upsi-status-title">{{ status.title }}</div><div class="upsi-muted upsi-small">{{ status.sub }}</div></div>',
    '    <button class="upsi-btn" :disabled="busy || !!can.quick" :title="whyNot(can.quick)" @click="startTest(\'quick\')"><svg viewBox="0 0 24 24" v-html="icons.bolt"></svg>{{ t.quickTest }}</button>',
    '    <button class="upsi-btn primary" :disabled="busy || !!can.deep" :title="whyNot(can.deep)" @click="go(\'tests\')">{{ t.deepTest }}</button>',
    '    <button class="upsi-btn icon" :class="{on: beeperOff}" :disabled="busy || (beeperOff ? !can.beeperOn : !can.beeper)" :title="beeperOff ? (can.beeperOn ? t.unmute : t.muted) : t.mute" @click="mute"><svg viewBox="0 0 24 24" v-html="icons.mute"></svg></button></div>',
    '  <div v-if="!connected" class="upsi-card upsi-warnbox">{{ fmtT(\'lostText\', nut.error || nut.host) }}</div>',
    '  <div class="upsi-row3">',
    // battery
    '    <div class="upsi-card"><div class="upsi-card-head"><h3>{{ t.battery }}</h3><span class="upsi-pill" :class="battPill.cls">{{ battPill.text }}</span></div>',
    '      <div class="upsi-battery"><svg class="upsi-ring" viewBox="0 0 120 120"><circle cx="60" cy="60" r="52" class="track"/><circle cx="60" cy="60" r="52" class="val" :class="ringClass" :stroke-dasharray="ringDash" transform="rotate(-90 60 60)"/>',
    '        <text x="60" y="62" text-anchor="middle" class="big">{{ dash(u.charge) }}%</text><text x="60" y="80" text-anchor="middle" class="sub">{{ t.charge }}</text></svg>',
    '      <div class="upsi-kpis"><div class="upsi-label">{{ t.runtimeAtLoad }}</div><div class="upsi-kpi"><b>{{ u.runtimeS!=null ? Math.round(u.runtimeS/60) : \'—\' }}</b> {{ t.min }}</div>',
    '        <div class="upsi-label">{{ t.battVoltage }}</div><div class="upsi-kpi sm"><b>{{ volt(u.battV) }}</b><span class="upsi-muted"> / {{ fmtT(\'nominal\', u.battVnom || health.packVolts) }}</span></div>',
    '        <div class="upsi-label">{{ t.lowThreshold }}</div><div class="upsi-kpi sm"><b>{{ dash(u.chargeLow) }} % · {{ dash(u.runtimeLow) }} {{ t.s }}</b></div></div></div></div>',
    // power path
    '    <div class="upsi-card"><h3>{{ t.powerPath }}</h3><div class="upsi-path">',
    '      <div class="upsi-node"><div class="upsi-muted">{{ t.input }}</div><b>{{ volt0(u.inV) }}</b><div class="upsi-small upsi-muted">{{ u.inHz!=null ? u.inHz.toFixed(1)+\' Hz\' : \'—\' }}</div></div><span class="upsi-arrow" :class="{off: u.mode===\'battery\'}">→</span>',
    '      <div class="upsi-node mid" :class="u.mode"><div class="upsi-muted">{{ t.ups }}</div><b>{{ modeWord }}</b><div class="upsi-small upsi-muted">{{ avrWord }}</div></div><span class="upsi-arrow">→</span>',
    '      <div class="upsi-node"><div class="upsi-muted">{{ t.output }}</div><b>{{ volt0(u.outV!=null ? u.outV : u.inV) }}</b><div class="upsi-small upsi-muted">{{ t.toNas }}</div></div></div>',
    '      <div class="upsi-loadline"><span>{{ t.load }} <b>{{ dash(u.loadPct) }} %</b></span><span class="upsi-muted">{{ u.nominalW ? fmtT(\'ofW\', dash(u.loadW), u.nominalW) : \'\' }}</span></div>',
    '      <div class="upsi-meter"><i :style="{width: Math.min(100, u.loadPct||0)+\'%\'}" :class="{hot: u.loadPct>80}"></i></div>',
    '      <p class="upsi-small upsi-muted">{{ fmtT(\'transfers\', dash(u.transferLow), dash(u.transferHigh), state.transfers24h||0) }}</p>',
    '      <div v-if="outletRows.length" class="upsi-outlets upsi-small"><span v-for="o in outletRows" :key="o.n"><i class="upsi-led sm" :class="o.cls"></i> {{ o.name }}<template v-if="o.state"> · {{ o.state }}</template> <span v-if="o.eco" class="upsi-tag">{{ t.outletEco }}</span></span></div>',
    '      <p v-if="ecoWarn" class="upsi-small upsi-warnbox upsi-note">{{ ecoWarn }}</p></div>',
    // health
    '    <div class="upsi-card"><div class="upsi-card-head"><h3>{{ t.healthCard }}</h3><span class="upsi-tag">{{ t.est }}</span></div>',
    '      <div class="upsi-soh"><b>{{ health.soh!=null ? health.soh+\'%\' : \'—\' }}</b> <span class="upsi-muted">{{ t.sohWord }} · {{ sohWord }}</span></div>',
    '      <div class="upsi-meter thick"><i :class="health.sohLevel" :style="{width: (health.soh||0)+\'%\'}"></i></div>',
    '      <div class="upsi-grid3"><div><div class="upsi-label">{{ t.internalRes }}</div><b>{{ health.ir!=null ? health.ir+\' mΩ\' : \'—\' }}</b><div class="upsi-small" :class="irClass">{{ irRate }}</div></div>',
    '        <div><div class="upsi-label">{{ t.age }}</div><b>{{ ageText }}</b><div class="upsi-small upsi-muted">{{ health.ageStart ? fmtT(\'since\', monthYear(health.ageStart)) : \'\' }}</div></div>',
    '        <div><div class="upsi-label">{{ t.replaceBy }}</div><b>{{ health.replaceBy ? \'~ \' + quarter(health.replaceBy) : \'—\' }}</b><div class="upsi-small upsi-muted">{{ chemName }}</div></div></div>',
    '      <a class="upsi-link" @click="go(\'health\')">{{ t.viewHealth }}</a></div>',
    '  </div>',
    // charts
    '  <div class="upsi-row2">',
    '    <div class="upsi-card"><div class="upsi-card-head"><h3>{{ t.loadVolt24 }}</h3><span class="upsi-legend"><i class="blue"></i>{{ t.loadPct }} <i class="orange"></i>{{ t.inputV }}</span></div>',
    '      <svg class="upsi-chart" viewBox="0 0 660 120" preserveAspectRatio="none"><line v-for="y in [30,60,90]" :key="y" x1="0" x2="660" :y1="y" :y2="y" class="grid"/>',
    '        <rect v-for="(b,i) in day.bands" :key="\'b\'+i" :x="b.x-6" y="0" width="12" height="120" class="band"/>',
    '        <path :d="day.inPath" class="orange"/><path :d="day.loadPath" class="blue"/></svg>',
    '      <div class="upsi-axis upsi-small upsi-muted"><span v-for="(l,i) in day.labels" :key="i" :class="{warn: l.warn}">{{ l.text }}</span></div>',
    '      <div v-if="!day.loadPath" class="upsi-muted upsi-small">{{ t.noData }}</div></div>',
    '    <div class="upsi-card"><h3>{{ t.runtime12 }}</h3>',
    '      <svg class="upsi-chart" viewBox="0 0 320 120" preserveAspectRatio="none"><line v-for="y in [30,60,90]" :key="y" x1="0" x2="320" :y1="y" :y2="y" class="grid"/><path :d="year.path" class="blue"/><circle v-if="year.last" :cx="year.last[0]" :cy="year.last[1]" r="2.5" class="dotb"/></svg>',
    '      <div class="upsi-axis upsi-small upsi-muted"><span>{{ year.from }}</span><span>{{ year.to }}</span></div>',
    '      <div v-if="!year.path" class="upsi-muted upsi-small">{{ t.noData }}</div></div>',
    '  </div>',
    '  <div class="upsi-row2 b">',
    '    <div class="upsi-card"><h3>{{ t.recentEvents }}</h3><div class="upsi-events"><div v-for="(e,i) in eventRows.slice(0,5)" :key="i"><span class="upsi-muted when">{{ e.when }}</span><i class="upsi-led sm" :class="e.cls"></i><span>{{ e.text }}</span></div>',
    '      <div v-if="!eventRows.length" class="upsi-muted">{{ t.none }}</div></div></div>',
    '    <div class="upsi-card"><h3>{{ t.device }}</h3><div class="upsi-kv2">',
    '      <div><span class="upsi-label">{{ t.model }}</span>{{ u.model || \'—\' }}</div><div><span class="upsi-label">{{ t.serial }}</span>{{ u.serial || \'—\' }}</div>',
    '      <div><span class="upsi-label">{{ t.firmware }}</span>{{ u.firmware || \'—\' }}</div><div><span class="upsi-label">{{ t.connection }}</span>{{ connText }}</div>',
    '      <div><span class="upsi-label">{{ t.netServer }}</span>{{ netText }}</div><div><span class="upsi-label">{{ t.safeMode }}</span>{{ safeText }}</div></div></div>',
    '  </div>',
    '</div>',

    // ======================================================= Battery health
    '<div v-else-if="view===\'health\'" class="upsi-pad">',
    '  <div class="upsi-head"><div class="grow"><h1>{{ t.health }}</h1><div class="upsi-muted">{{ t.healthIntro }}</div></div>',
    '    <button class="upsi-btn" @click="exportCsv">{{ t.exportCsv }}</button><button class="upsi-btn primary" :disabled="!!can.deep" :title="whyNot(can.deep)" @click="go(\'tests\')">{{ t.runDeep }}</button></div>',
    '  <div class="upsi-row4">',
    '    <div class="upsi-card"><div class="upsi-card-head"><span class="upsi-muted">{{ t.soh }}</span><span class="upsi-tag">{{ t.est }}</span></div><div class="upsi-big">{{ health.soh!=null ? health.soh : \'—\' }} <small>%</small></div><div class="upsi-small upsi-muted">{{ fmtT(\'sohSub\', sohWord) }}</div></div>',
    '    <div class="upsi-card"><div class="upsi-card-head"><span class="upsi-muted">{{ t.usable }}</span><span class="upsi-tag">{{ t.est }}</span></div><div class="upsi-big">{{ dash(health.usableWh) }} <small>Wh</small></div><div class="upsi-small upsi-muted">{{ fmtT(\'usableSub\', health.packWh, p.blocks, p.blockVolts, p.blockAh) }}</div></div>',
    '    <div class="upsi-card"><div class="upsi-card-head"><span class="upsi-muted">{{ t.irCard }}</span><span class="upsi-tag">{{ t.est }}</span></div><div class="upsi-big">{{ dash(health.ir) }} <small>mΩ</small></div><div class="upsi-small" :class="irClass">{{ health.irDeltaPct!=null ? fmtT(\'irSub\', signed(health.irDeltaPct), health.irBaseline) : t.irNone }}</div></div>',
    '    <div class="upsi-card"><div class="upsi-card-head"><span class="upsi-muted">{{ t.battAge }}</span><span class="upsi-tag">{{ health.ageSource===\'installed\' ? t.entered.replace(/[()]/g,\'\') : health.ageSource || \'—\' }}</span></div><div class="upsi-big">{{ ageText }}</div><div class="upsi-small upsi-muted">{{ fmtT(\'designLife\', health.lifeMin, health.lifeMax) }}</div></div>',
    '  </div>',
    '  <div class="upsi-row2 even">',
    '    <div class="upsi-card"><div class="upsi-card-head"><h3>{{ t.irTrend }}</h3><span class="upsi-legend"><i class="blue"></i>{{ t.measured }} <i class="red dashed"></i>{{ t.replaceAt }}</span></div>',
    '      <svg class="upsi-chart tall" viewBox="0 0 480 150" preserveAspectRatio="none"><g v-for="g in irChart.grid" :key="g.v"><line x1="34" x2="480" :y1="g.y" :y2="g.y" class="grid"/></g>',
    '        <line v-if="irChart.limitY!=null" x1="34" x2="480" :y1="irChart.limitY" :y2="irChart.limitY" class="limit"/><path :d="irChart.path" class="blue"/></svg>',
    '      <div class="upsi-yaxis upsi-small upsi-muted"><span v-for="g in irChart.grid" :key="g.v" :style="{top: (g.y/150*100)+\'%\'}">{{ g.v }}</span></div>',
    '      <div class="upsi-axis upsi-small upsi-muted pad"><span v-for="(l,i) in irChart.labels" :key="i">{{ l }}</span></div>',
    '      <p v-if="!irChart.path" class="upsi-muted upsi-small">{{ t.irNone }}</p><p class="upsi-small upsi-muted upsi-help">{{ t.irHelp }}</p></div>',
    '    <div class="upsi-card"><div class="upsi-card-head"><h3>{{ t.dischargeCurve }}</h3><span class="upsi-legend"><i class="grey"></i>{{ t.whenNew }} <i class="blue"></i>{{ lastDeep ? dateShort(lastDeep.t) : \'\' }}</span></div>',
    '      <svg v-if="curve.path" class="upsi-chart tall" viewBox="0 0 480 150" preserveAspectRatio="none"><g v-for="g in curve.grid" :key="g.v"><line x1="34" x2="480" :y1="g.y" :y2="g.y" class="grid"/></g>',
    '        <line :x1="curve.stepX" :x2="curve.stepX" y1="0" y2="150" class="step"/><path :d="curve.newPath" class="grey"/><path :d="curve.path" class="blue"/></svg>',
    '      <div v-if="curve.path" class="upsi-yaxis upsi-small upsi-muted"><span v-for="g in curve.grid" :key="g.v" :style="{top: (g.y/150*100)+\'%\'}">{{ g.v }} V</span></div>',
    '      <div v-if="curve.path" class="upsi-axis upsi-small upsi-muted pad"><span>100 %</span><span class="warn">{{ curve.note }}</span><span>{{ fmtT(\'stoppedAt\', lastDeep.chargeEnd) }}</span></div>',
    '      <p v-else class="upsi-muted">{{ t.noCurve }}</p></div>',
    '  </div>',
    '  <div class="upsi-row2 b">',
    '    <div class="upsi-card"><h3>{{ t.advice }}</h3><div class="upsi-advice"><div v-for="(a,i) in adviceRows" :key="i"><span class="upsi-ktag" :class="a.kind">{{ a.label }}</span><span v-html="a.html"></span></div></div></div>',
    '    <div class="upsi-card"><div class="upsi-card-head"><h3>{{ t.pack }}</h3><a class="upsi-link" @click="go(\'profile\')">{{ t.editProfile }}</a></div><div class="upsi-kv2">',
    '      <div><span class="upsi-label">{{ t.chemistry }}</span>{{ chemShort }}</div><div><span class="upsi-label">{{ t.configuration }}</span>{{ fmtT(\'series\', p.blocks, p.blockVolts) }}</div>',
    '      <div><span class="upsi-label">{{ t.capacity }}</span>{{ p.blockAh }} Ah · {{ health.packWh }} Wh</div><div><span class="upsi-label">{{ t.upsReports }}</span>battery.type {{ u.batteryType || \'—\' }}</div>',
    '      <div><span class="upsi-label">{{ t.installed }}</span>{{ p.installed ? monthYear(p.installed) + \' \' + t.entered : !u.batteryDate ? \'—\' : health.ageSource === \'battery.date\' ? u.batteryDate : u.batteryDate + \' \' + t.dateIgnored }}</div><div><span class="upsi-label">{{ t.manufactured }}</span>{{ u.batteryMfrDate ? monthYear(u.batteryMfrDate) + \' (battery.mfr.date)\' : \'—\' }}</div>',
    '      <div><span class="upsi-label">{{ t.replacementRef }}</span>{{ p.reference || \'—\' }}</div><div><span class="upsi-label">{{ t.cycles }}</span>{{ fmtT(\'cyclesLogged\', health.cycles||0) }}</div></div></div>',
    '  </div>',
    '</div>',

    // ======================================================= Battery tests
    '<div v-else-if="view===\'tests\'" class="upsi-pad">',
    '  <div class="upsi-head"><div class="grow"><h1>{{ t.tests }}</h1><div class="upsi-muted">{{ t.testsIntro }}</div></div>',
    '    <span class="upsi-menu"><button class="upsi-btn" @click="openSched"><svg viewBox="0 0 24 24" v-html="icons.cal"></svg>{{ schedText }}</button>',
    '    <div v-if="sched" class="upsi-pop"><h3>{{ t.schedTitle }}</h3>',
    '      <div class="upsi-field"><span>{{ t.quickEvery }}</span><select v-model="sched.quick"><option value="off">{{ t.fOff }}</option><option value="weekly">{{ t.fWeekly }}</option><option value="monthly">{{ t.fMonthly }}</option></select></div>',
    '      <div class="upsi-field"><span>{{ t.deepEvery }}</span><select v-model="sched.deep"><option value="off">{{ t.fOff }}</option><option value="monthly">{{ t.fMonthly }}</option><option value="quarterly">{{ t.fQuarterly }}</option><option value="yearly">{{ t.fYearly }}</option></select></div>',
    '      <div class="upsi-field"><span>{{ t.onDay }}</span><select v-model.number="sched.day"><option v-for="n in 28" :key="n" :value="n">{{ n }}</option></select></div>',
    '      <div class="upsi-field"><span>{{ t.atHour }}</span><select v-model.number="sched.hour"><option v-for="n in 24" :key="n" :value="n-1">{{ (n-1<10?\'0\':\'\')+(n-1) }}:00</option></select></div>',
    '      <div class="upsi-popact"><button class="upsi-btn" @click="sched=null">{{ t.cancel }}</button><button class="upsi-btn primary" @click="saveSched">{{ t.save }}</button></div></div></span></div>',
    '  <div v-if="noHelper" class="upsi-card upsi-warnbox upsi-small"><p>{{ t.noHelper }}</p><ol><li v-for="(x, i) in t.noHelperSteps" :key="i">{{ x }}</li></ol>',
    '    <div class="upsi-cmdrow"><code class="upsi-cmdline">{{ rootTaskCmd }}</code><button class="upsi-btn" @click="copyRootCmd">{{ cmdCopied ? t.copied : t.copyCmd }}</button></div>',
    '    <p v-if="nut.rootTask" :class="{warn: !nut.rootTask.ok}"><b>{{ fmtT(\'rootTaskLast\', nut.rootTask.event, dateTime(nut.rootTask.at)) }}</b></p><p>{{ t.noHelperAfter }}</p></div>',
    '  <div v-if="nut.commands && nut.driverProbe && nut.driverProbe.ok === false" class="upsi-card upsi-warnbox upsi-small"><p class="warn">{{ fmtT(\'driverUnreachable\', nut.driverProbe.result) }}</p></div>',
    '  <div class="upsi-row2 tests">',
    '    <div class="upsi-card upsi-start"><h3>{{ t.startTest }}</h3>',
    '      <label class="upsi-radio" :class="{on: kind===\'quick\'}"><input type="radio" value="quick" v-model="kind"><span><b>{{ t.quickName }}</b><br><span class="upsi-muted">{{ t.quickDesc }}</span></span></label>',
    '      <label class="upsi-radio" :class="{on: kind===\'deep\'}"><input type="radio" value="deep" v-model="kind"><span><b>{{ fmtT(\'deepName\', deepMinutes) }}</b><br><span class="upsi-muted">{{ t.deepDesc }}</span></span></label>',
    '      <label v-if="showUnplug" class="upsi-radio" :class="{on: kind===\'unplug\'}"><input type="radio" value="unplug" v-model="kind"><span><b>{{ fmtT(\'unplugName\', deepMinutes) }}</b><br><span class="upsi-muted">{{ t.unplugDesc }}</span></span></label>',
    '      <label class="upsi-radio disabled"><input type="radio" disabled><span><b>{{ t.calName }}</b><br><span>{{ t.calDesc }}</span></span></label>',
    '      <div class="upsi-floor" :class="{dim: kind===\'quick\'}"><div class="upsi-card-head flat"><span>{{ t.stopWhen }}</span><b>{{ floor }} %</b></div>',
    '        <input type="range" :min="floorLow" max="90" step="5" v-model.number="floor" :disabled="kind===\'quick\'">',
    '        <p class="upsi-small upsi-muted">{{ fmtT(\'alsoStops\', settings.tests.minRuntimeMin, state.minVoltage) }}<span v-if="state.floorMin"> {{ fmtT(\'floorMinNote\', state.floorMin, u.chargeLow) }}</span></p>',
    '        <p v-if="kind===\'deep\' && dsmTimeRisk" class="upsi-small upsi-warnbox upsi-note">{{ fmtT(\'dsmTimeWarn\', dsmTimeRisk, deepMinutes) }}</p>',
    '        <p v-if="kind!==\'quick\' && syno.clients > 0" class="upsi-small upsi-warnbox upsi-note">{{ fmtT(\'clientsTestWarn\', syno.clients) }}</p>',
    '        <div v-if="kind===\'unplug\'" class="upsi-small upsi-warnbox upsi-note">{{ fmtT(\'unplugDsmWarn\', deepMinutes) }}<label class="upsi-check"><input type="checkbox" v-model="unplugAck"> {{ t.unplugAck }}</label></div></div>',
    '      <div class="upsi-startrow"><button class="upsi-btn primary" :disabled="busy || !!can[kind] || (kind===\'unplug\' && !unplugAck)" @click="startTest(kind)">{{ kind===\'deep\' ? t.startSafe : kind===\'unplug\' ? t.startUnplug : t.startQuick }}</button>',
    '        <span class="upsi-muted upsi-small">{{ test.active ? t.alreadyRunning : whyNot(can[kind]) }}</span></div></div>',
    // running test / last test
    '    <div v-if="test.active" class="upsi-card upsi-run">',
    '      <div class="upsi-card-head flat"><span><i class="upsi-led warn"></i> <b>{{ fmtT(\'running\', test.kind===\'deep\' ? t.deepTestName : test.kind===\'unplug\' ? t.unplugTestName : t.quickTestName) }}</b> <span v-if="test.onBattery" class="upsi-pill warn">{{ t.onBattTest }}</span></span><span class="upsi-mono">{{ clockDur(test.elapsedS) }} {{ t.elapsed }}</span></div>',
    '      <p v-if="test.kind===\'unplug\' && test.stopping" class="upsi-card upsi-warnbox upsi-plug">{{ t.plugBackNow }}</p>',
    '      <p v-else-if="test.kind===\'unplug\' && !test.onBattery" class="upsi-card upsi-warnbox upsi-plug">{{ t.unplugNow }}</p>',
    '      <template v-if="test.kind!==\'quick\'">',
    '      <div class="upsi-card-head flat mt"><span>{{ t.charge }} <b>{{ dash(u.charge) }} %</b></span><span class="upsi-muted">{{ fmtT(\'stopsAt\', test.floor, minutesLeft) }}</span></div>',
    '      <div class="upsi-meter big"><i :style="{width: (u.charge||0)+\'%\'}"></i><em :style="{left: test.floor+\'%\'}"></em></div>',
    '      <div class="upsi-axis upsi-small upsi-muted"><span>0 %</span><span :style="{marginLeft: (test.floor-12)+\'%\'}">{{ fmtT(\'floorAt\', test.floor) }}</span><span>100 %</span></div>',
    '      <svg class="upsi-chart run" viewBox="0 0 600 130" preserveAspectRatio="none"><line v-for="y in [40,72,104]" :key="y" x1="0" x2="600" :y1="y" :y2="y" class="grid"/><path :d="runChart.path" class="blue"/><path :d="runChart.proj" class="proj"/><line v-if="runChart.stopX" :x1="runChart.stopX" :x2="runChart.stopX" y1="0" y2="130" class="step"/></svg>',
    '      <div class="upsi-axis upsi-small upsi-muted"><span>{{ test.v0 > 0 ? fmtT(\'voltStart\', test.v0) : \'\' }}</span><span v-if="test.ir">{{ fmtT(\'stepTo\', test.stepV, test.ir) }}</span><span v-else-if="!test.onBattery">{{ t.waitingOB }}</span><span class="warn">{{ test.projectedStop ? fmtT(\'projected\', clock(test.projectedStop)) : \'\' }}</span></div>',
    '      <div class="upsi-stats"><div><span class="upsi-label">{{ t.voltage }}</span><b>{{ volt(u.battV) }}</b></div><div><span class="upsi-label">{{ t.load }}</span><b>{{ dash(u.loadW) }} W</b></div>',
    '        <div><span class="upsi-label">{{ t.current }} <span class="upsi-tag">{{ t.est }}</span></span><b>{{ u.currentA!=null ? u.currentA+\' A\' : \'—\' }}</b></div>',
    '        <div><span class="upsi-label">{{ t.runtimeLeft }}</span><b>{{ u.runtimeS!=null ? Math.round(u.runtimeS/60)+\' min\' : \'—\' }}</b></div><div><span class="upsi-label">{{ t.usedSoFar }}</span><b>{{ test.usedWh }} Wh</b></div></div>',
    '      </template>',
    '      <div class="upsi-startrow end"><button class="upsi-btn danger" :disabled="busy || test.stopping" @click="stopTest">{{ test.stopping ? t.stopping : t.stopTest }}</button><span class="upsi-muted upsi-small">{{ t.stopNote }}</span></div></div>',
    '    <div v-else class="upsi-card"><h3>{{ t.lastTest }}</h3><div v-if="testRows.length" class="upsi-kv1">',
    '      <div><span class="upsi-label">{{ t.date }}</span>{{ testRows[0].date }}</div><div><span class="upsi-label">{{ t.type }}</span>{{ testRows[0].type }}</div>',
    '      <div><span class="upsi-label">{{ t.duration }}</span>{{ testRows[0].dur }}</div><div><span class="upsi-label">{{ t.result }}</span><span :class="testRows[0].cls">{{ testRows[0].result }}</span></div></div>',
    '      <p v-else class="upsi-muted">{{ t.noTestYet }}</p>',
    '      <svg v-if="curve.path" class="upsi-chart" viewBox="0 0 480 150" preserveAspectRatio="none"><path :d="curve.newPath" class="grey"/><path :d="curve.path" class="blue"/></svg></div>',
    '  </div>',
    '  <div class="upsi-card nopad"><div class="upsi-card-head pad"><h3>{{ t.history }}</h3></div><table class="upsi-table"><thead><tr><th>{{ t.date }}</th><th>{{ t.type }}</th><th>{{ t.duration }}</th><th>{{ t.chargeEnd }}</th><th>{{ t.irCol }}</th><th>{{ t.sohCol }}</th><th>{{ t.result }}</th></tr></thead>',
    '    <tbody><tr v-for="(r,i) in testRows" :key="i"><td>{{ r.date }}</td><td>{{ r.type }}</td><td>{{ r.dur }}</td><td>{{ r.end }}</td><td>{{ r.ir }}</td><td>{{ r.soh }}</td><td :class="r.cls">{{ r.result }}</td></tr>',
    '    <tr v-if="!testRows.length"><td colspan="7" class="upsi-muted">{{ t.noTestYet }}</td></tr></tbody></table></div>',
    '</div>',

    // ======================================================= Power events
    '<div v-else-if="view===\'power\'" class="upsi-pad">',
    '  <div class="upsi-head"><div class="grow"><h1>{{ t.power }}</h1><div class="upsi-muted">{{ fmtT(\'powerIntro\', retention) }}</div></div>',
    '    <span class="upsi-seg"><a v-for="r in ranges" :key="r.k" :class="{on: range===r.k, off: r.days > retention}" @click="setRange(r)">{{ t[\'r\'+r.k] }}</a></span>',
    '    <button class="upsi-btn" @click="exportPower">{{ t.exportEvents }}</button></div>',
    '  <div class="upsi-row4">',
    '    <div v-for="c in powerCards" :key="c.k" class="upsi-card upsi-sum" :class="{active: incFilter===c.k}" @click="incFilter = incFilter===c.k ? \'all\' : c.k"><span class="upsi-muted">{{ c.title }}</span><div class="upsi-big">{{ c.count }}</div><div class="upsi-small" :class="c.count ? \'warn\' : \'upsi-muted\'">{{ c.sub }}</div></div>',
    '  </div>',
    '  <div v-if="energyCards.length" class="upsi-row4">',
    '    <div v-for="c in energyCards" :key="c.k" class="upsi-card"><span class="upsi-muted">{{ c.title }}</span> <span v-if="c.est" class="upsi-tag" :title="t.estPower">{{ t.est }}</span><div class="upsi-big">{{ c.value }}</div><div class="upsi-small upsi-muted">{{ c.sub }}</div></div>',
    '  </div>',
    '  <div class="upsi-card"><div class="upsi-card-head"><h3>{{ t.voltChart }}</h3><span class="upsi-legend"><i class="blue"></i>{{ t.avgV }} <i class="area"></i>{{ t.rangeV }} <i class="red dashed"></i>{{ t.limitsV }} <i class="band"></i>{{ t.onBattBand }}</span></div>',
    '    <svg v-if="vChart.avg" class="upsi-chart tall" viewBox="0 0 960 150" preserveAspectRatio="none"><g v-for="g in vChart.grid" :key="g.v"><line x1="40" x2="960" :y1="g.y" :y2="g.y" class="grid"/></g>',
    '      <rect v-for="(b,i) in vChart.bands" :key="\'b\'+i" :x="b.x" y="0" :width="b.w" height="150" class="band"/>',
    '      <path :d="vChart.area" class="area"/><line v-for="(l,i) in vChart.limits" :key="\'l\'+i" x1="40" x2="960" :y1="l" :y2="l" class="limit thin"/><path :d="vChart.avg" class="blue"/></svg>',
    '    <div v-if="vChart.avg" class="upsi-yaxis upsi-small upsi-muted"><span v-for="g in vChart.grid" :key="g.v" :style="{top: (g.y/150*100)+\'%\'}">{{ g.v }} V</span></div>',
    '    <div v-if="vChart.avg" class="upsi-axis upsi-small upsi-muted pad"><span v-for="(l,i) in vChart.labels" :key="i">{{ l }}</span></div>',
    '    <p v-else class="upsi-muted">{{ connected && u.inV == null ? t.noInputV : t.noData }}</p></div>',
    '  <div class="upsi-row2 b">',
    '    <div class="upsi-card nopad"><div class="upsi-card-head pad"><h3>{{ t.incidentsT }}</h3><span class="upsi-seg sm"><a v-for="f in incFilters" :key="f" :class="{on: incFilter===f}" @click="incFilter=f">{{ f===\'all\' ? t.fAll : f===\'other\' ? t.fOther : t[\'inc_\'+f] }}</a></span></div>',
    '      <table class="upsi-table"><thead><tr><th>{{ t.startCol }}</th><th>{{ t.type }}</th><th>{{ t.duration }}</th><th>{{ t.extreme }}</th><th>{{ t.details }}</th></tr></thead><tbody>',
    '      <tr v-for="(r,i) in incidentRows.slice(0, 200)" :key="i"><td>{{ r.when }}</td><td><i class="upsi-led sm" :class="r.cls"></i> {{ r.type }}</td><td>{{ r.dur }}</td><td>{{ r.extreme }}</td><td class="upsi-muted">{{ r.details }}</td></tr>',
    '      <tr v-if="!incidentRows.length"><td colspan="5" class="upsi-muted">{{ t.noIncidents }}</td></tr></tbody></table>',
    '      <p class="upsi-small upsi-muted upsi-padx">{{ fmtT(\'resolution\', pollSeconds) }}</p></div>',
    '    <div class="upsi-card"><h3>{{ t.freqChart }}</h3>',
    '      <svg v-if="fChart.avg" class="upsi-chart" viewBox="0 0 480 120" preserveAspectRatio="none"><g v-for="g in fChart.grid" :key="g.v"><line x1="40" x2="480" :y1="g.y" :y2="g.y" class="grid"/></g>',
    '        <path :d="fChart.area" class="area"/><line v-for="(l,i) in fChart.limits" :key="\'l\'+i" x1="40" x2="480" :y1="l" :y2="l" class="limit thin"/><path :d="fChart.avg" class="blue"/></svg>',
    '      <div v-if="fChart.avg" class="upsi-yaxis upsi-small upsi-muted short"><span v-for="g in fChart.grid" :key="g.v" :style="{top: (g.y/120*100)+\'%\'}">{{ g.v }}</span></div>',
    '      <div v-if="fChart.avg" class="upsi-axis upsi-small upsi-muted pad"><span>{{ vChart.labels[0] }}</span><span>{{ t.now }}</span></div>',
    '      <p v-else class="upsi-muted">{{ t.noFreq }}</p>',
    '      <div class="upsi-kv1"><div><span class="upsi-label">{{ t.input }}</span>{{ volt0(u.inV) }} · {{ u.inHz!=null ? u.inHz.toFixed(1)+\' Hz\' : \'—\' }}</div><div><span class="upsi-label">AVR</span>{{ avrWord }}</div>',
    '        <div><span class="upsi-label">{{ t.transferLow }}</span>{{ dash(u.transferLow) }} V</div><div><span class="upsi-label">{{ t.transferHigh }}</span>{{ dash(u.transferHigh) }} V</div></div></div>',
    '  </div>',
    '</div>',

    // ======================================================= Profile & policy
    '<div v-else-if="view===\'profile\' && form" class="upsi-profile">',
    '  <div class="upsi-pad tight"><h1>{{ t.profileTitle }}</h1><div class="upsi-muted">{{ t.profileIntro }}</div></div>',
    '  <div class="upsi-tabs"><a v-for="x in tabs" :key="x" :class="{on: tab===x}" @click="tab=x">{{ t[\'tab\'+x] }}</a></div>',
    '  <div class="upsi-pad grow scroll">',
    // battery & alerts
    '  <div v-if="tab===\'Battery\'" class="upsi-row2 even">',
    '    <div class="upsi-card upsi-form"><h3>{{ t.profile }}</h3>',
    '      <div class="upsi-field"><span>{{ t.chemistry }}</span><select v-model="form.profile.chemistry" class="wide"><option value="agm">{{ t.chemAgm }}</option><option value="agm_long">{{ t.chemAgmLong }}</option><option value="gel">{{ t.chemGel }}</option><option value="lifepo4">{{ t.chemLfp }}</option></select></div>',
    '      <div class="upsi-field"><span>{{ t.packVoltage }}</span><b>{{ form.profile.blocks * form.profile.blockVolts }} V</b><code v-if="u.battVnom">battery.voltage.nominal {{ u.battVnom }}</code></div>',
    '      <div class="upsi-field"><span>{{ t.blocks }}</span><input type="number" min="1" max="40" v-model.number="form.profile.blocks"> × <select v-model.number="form.profile.blockVolts"><option :value="6">6 V</option><option :value="12">12 V</option><option :value="12.8">12.8 V</option><option :value="24">24 V</option></select></div>',
    '      <div class="upsi-field"><span>{{ t.capPerBlock }}</span><input type="number" min="1" max="1000" step="0.1" v-model.number="form.profile.blockAh"><span class="upsi-muted">{{ fmtT(\'ahAt\', Math.round(form.profile.blocks*form.profile.blockVolts*form.profile.blockAh)) }}</span></div>',
    '      <div class="upsi-field"><span>{{ t.installedOn }}</span><input type="month" v-model="form.profile.installed" class="mid"></div>',
    '      <div class="upsi-field"><span>{{ t.manufactured }}</span><b>{{ u.batteryMfrDate ? monthYear(u.batteryMfrDate) : \'—\' }}</b><code>battery.mfr.date</code></div>',
    '      <div class="upsi-field"><span>{{ t.brandRef }}</span><input type="text" maxlength="80" v-model="form.profile.reference" class="wide"></div>',
    '      <div class="upsi-field"><span>{{ t.knownLoad }}</span><input type="number" min="0" max="5000" v-model.number="form.profile.loadW"><span class="upsi-muted">{{ t.knownLoadNote }}</span></div>',
    '      <div class="upsi-field"><span>{{ t.roomTemp }}</span><input type="number" min="0" max="50" v-model.number="form.profile.roomTemp"><span class="upsi-muted">{{ u.temperature!=null ? fmtT(\'hasSensor\', u.temperature) : t.noSensor }}</span></div>',
    '      <div class="upsi-field"><span>{{ t.expectedLife }}</span><span class="upsi-small">{{ lifeText }}</span></div>',
    '      <div class="upsi-info"><span v-html="t.swapText.replace(t.newBattery.replace(\'…\',\'\'), \'<b>\'+t.newBattery.replace(\'…\',\'\')+\'</b>\')"></span><br><button class="upsi-btn" @click="nb={date: todayIso(), setUps: !!can.setBatteryDate}">{{ t.newBattery }}</button>',
    '        <div v-if="nb" class="upsi-nb"><div class="upsi-field"><span>{{ t.newBatteryDate }}</span><input type="date" v-model="nb.date"></div>',
    '        <label v-if="can.setBatteryDate" class="upsi-check"><input type="checkbox" v-model="nb.setUps"> {{ t.setUpsDate }}</label>',
    '        <div class="upsi-popact"><button class="upsi-btn" @click="nb=null">{{ t.cancel }}</button><button class="upsi-btn primary" :disabled="busy" @click="newBattery">{{ t.save }}</button></div></div></div></div>',
    '    <div class="upsi-card"><h3>{{ t.alertsTitle }}</h3><p class="upsi-muted upsi-small">{{ t.alertsInfo }}</p><div class="upsi-checks">',
    '      <label class="upsi-check"><input type="checkbox" v-model="form.alerts.onBattery"> {{ t.aOnBattery }}</label>',
    '      <label class="upsi-check"><input type="checkbox" v-model="form.alerts.lowBattery"> {{ t.aLow }} <input type="number" min="1" max="120" v-model.number="form.alerts.lowRuntimeMin"> {{ t.minutes }}</label>',
    '      <label class="upsi-check"><input type="checkbox" v-model="form.alerts.replace"> {{ t.aReplace }}</label>',
    '      <label class="upsi-check"><input type="checkbox" v-model="form.alerts.soh"> {{ t.aSoh }} <input type="number" min="10" max="95" v-model.number="form.alerts.sohBelow"> %</label>',
    '      <label class="upsi-check"><input type="checkbox" v-model="form.alerts.ir"> {{ t.aIr }} <input type="number" min="10" max="200" v-model.number="form.alerts.irAbove"> %</label>',
    '      <label class="upsi-check"><input type="checkbox" v-model="form.alerts.age"> {{ t.aAge }} <input type="number" min="1" max="15" v-model.number="form.alerts.ageYears"> {{ t.years }}</label>',
    '      <label class="upsi-check"><input type="checkbox" v-model="form.alerts.testFailed"> {{ t.aTest }}</label>',
    '      <label class="upsi-check"><input type="checkbox" v-model="form.alerts.inputRange"> {{ t.aInput }} <input type="number" min="80" max="260" v-model.number="form.alerts.inputLow">–<input type="number" min="100" max="300" v-model.number="form.alerts.inputHigh"> V</label>',
    '      <label class="upsi-check"><input type="checkbox" v-model="form.alerts.frequency"> {{ t.aFreq }} (± {{ form.power.freqTol }} Hz)</label>',
    '      <label class="upsi-check"><input type="checkbox" v-model="form.alerts.linkLost"> {{ t.aLink }}</label></div></div>',
    '  </div>',
    // shutdown & network
    '  <div v-if="tab===\'Shutdown\'" class="upsi-row2 even">',
    '    <div class="upsi-stack"><div class="upsi-card"><h3>{{ t.shutdownTitle }}</h3><p class="upsi-muted upsi-small">{{ t.shutdownText }}</p><div class="upsi-kv1">',
    '      <div><span class="upsi-label">{{ t.safeTrigger }}</span>{{ safeText }}</div><div><span class="upsi-label">{{ t.runtimeNow }}</span>{{ u.runtimeS!=null ? Math.round(u.runtimeS/60)+\' min\' : \'—\' }}</div>',
    '      <div><span class="upsi-label">{{ t.lowThreshold }}</span>{{ dash(u.chargeLow) }} % · {{ dash(u.runtimeLow) }} s</div></div></div>',
    '    <div class="upsi-card upsi-form"><h3>{{ t.testLimits }}</h3>',
    '      <div class="upsi-field"><span>{{ t.floorL }}</span><input type="number" min="40" max="90" step="5" v-model.number="form.tests.floor"> %</div>',
    '      <div class="upsi-field"><span>{{ t.minRuntime }}</span><input type="number" min="5" max="120" v-model.number="form.tests.minRuntimeMin"> {{ t.minutes }}</div>',
    '      <div class="upsi-field"><span>{{ t.minVolt }}</span><input type="number" min="0" max="600" step="0.1" v-model.number="form.tests.minVoltage"> V <span class="upsi-muted upsi-small">0 = {{ fmtT(\'autoVolt\', state.minVoltage) }}</span></div>',
    '      <div class="upsi-field"><span>{{ t.maxDur }}</span><input type="number" min="5" max="90" v-model.number="form.tests.maxMinutes"> {{ t.minutes }}</div></div></div>',
    '    <div class="upsi-stack"><div class="upsi-card upsi-form"><h3>{{ t.nutConn }}</h3><p class="upsi-muted upsi-small">{{ t.nutConnHelp }}</p>',
    '      <div class="upsi-field"><span>{{ t.nutHost }}</span><input type="text" v-model="form.nut.host" class="mid"></div>',
    '      <div class="upsi-field"><span>{{ t.nutPort }}</span><input type="number" min="1" max="65535" v-model.number="form.nut.port"></div>',
    '      <div class="upsi-field"><span>{{ t.nutUps }}</span><select v-model="form.nut.ups" class="mid"><option value="">{{ t.autoUps }}{{ nut.ups ? \' (\' + nut.ups + \')\' : \'\' }}</option><option v-for="n in (nut.list||[])" :key="n" :value="n">{{ n }}</option></select></div>',
    '      <div class="upsi-field"><span>{{ t.pollEvery }}</span><input type="number" min="2" max="60" v-model.number="form.nut.pollSeconds"> {{ t.seconds }}</div>',
    '      <div class="upsi-kv1"><div><span class="upsi-label">{{ t.netTitle }}</span>{{ netText }}</div><div><span class="upsi-label">{{ t.cmdRoute }}</span>{{ t[\'route\' + (nut.route || \'none\')] }}</div></div></div>',
    '    <div class="upsi-card"><h3>{{ t.upsSettings }}</h3><div class="upsi-kv1">',
    '      <div><span class="upsi-label">{{ t.sensitivity }}</span>{{ u.sensitivity || \'—\' }}</div><div><span class="upsi-label">{{ t.transferLow }}</span>{{ dash(u.transferLow) }} V</div>',
    '      <div><span class="upsi-label">{{ t.transferHigh }}</span>{{ dash(u.transferHigh) }} V</div><div><span class="upsi-label">{{ t.chargeLowL }}</span>{{ dash(u.chargeLow) }} %</div>',
    '      <div><span class="upsi-label">{{ t.runtimeLowL }}</span>{{ dash(u.runtimeLow) }} s</div></div><p class="upsi-muted upsi-small">{{ t.readOnly }}</p></div></div>',
    '    <div class="upsi-stack"><div class="upsi-card upsi-form"><h3>{{ t.powerTitle }}</h3><p class="upsi-muted upsi-small">{{ fmtT(\'powerHelp\', nominalV, nominalHz) }}</p>',
    '      <div class="upsi-field"><span>{{ t.sagL }}</span><input type="number" min="3" max="30" v-model.number="form.power.sagPct"><span class="upsi-muted">{{ t.belowNom }}</span></div>',
    '      <div class="upsi-field"><span>{{ t.swellL }}</span><input type="number" min="3" max="30" v-model.number="form.power.swellPct"><span class="upsi-muted">{{ t.aboveNom }}</span></div>',
    '      <div class="upsi-field"><span>{{ t.freqL }}</span><input type="number" min="0.2" max="5" step="0.1" v-model.number="form.power.freqTol"> Hz</div>',
    '      <div class="upsi-field"><span>{{ t.priceL }}</span><input type="number" min="0" max="100" step="0.0001" v-model.number="form.power.price"><input type="text" maxlength="6" class="upsi-cur" v-model="form.power.currency" :placeholder="t.curPh"><span class="upsi-muted">{{ t.perKwh }}</span></div>',
    '      <p class="upsi-muted upsi-small">{{ t.priceHelp }}</p></div></div>',
    '    <div class="upsi-stack"><div class="upsi-card upsi-form"><h3>{{ beta ? t.histTitle : t.histTitleStable }}</h3>',
    '      <div class="upsi-field"><span>{{ t.keepFor }}</span><input type="number" min="1" max="365" v-model.number="form.history.days"> {{ t.days }}</div>',
    '      <p class="upsi-muted upsi-small">{{ t.keepHelp }}</p>',
    '      <template v-if="beta"><label class="upsi-check"><input type="checkbox" v-model="form.history.debug"> {{ t.debugLog }}</label>',
    '      <p class="upsi-muted upsi-small mt">{{ t.debugHelp }}</p></template>',
    '      <p class="upsi-small">{{ beta ? fmtT(\'storageUsed\', bytes(storage.historyBytes), bytes(storage.debugBytes)) : fmtT(\'storageUsedStable\', bytes(storage.historyBytes)) }}</p>',
    '      <button v-if="beta" class="upsi-btn" @click="diagnostic">{{ t.diag }}</button></div></div>',
    '  </div>',
    // NUT variables
    '  <div v-if="tab===\'Nut\'"><div class="upsi-head"><p class="upsi-muted grow">{{ t.nutVarsHelp }}</p><button class="upsi-btn" :disabled="busy" @click="refreshNut">{{ t.refresh }}</button></div>',
    '    <div class="upsi-card nopad"><table class="upsi-table"><thead><tr><th>{{ t.name }}</th><th>{{ t.value }}</th><th>{{ t.description }}</th></tr></thead><tbody>',
    '      <tr v-for="v in (nutInfo.vars||[])" :key="v.name"><td class="upsi-mono">{{ v.name }} <span v-if="v.rw" class="upsi-tag">{{ t.writable }}</span></td><td class="upsi-mono">{{ v.value }}<span v-if="v.enum" class="upsi-muted"> ({{ v.enum.join(\' / \') }})</span><span v-if="v.range" class="upsi-muted"> ({{ v.range.map(function(r){return r[0]+\'–\'+r[1]}).join(\', \') }})</span></td><td class="upsi-muted">{{ v.desc }}</td></tr>',
    '      <tr v-if="!(nutInfo.vars||[]).length"><td colspan="3" class="upsi-muted">{{ t.noData }}</td></tr></tbody></table></div>',
    '    <h3 class="mt">{{ t.nutCmds }}</h3><div class="upsi-card nopad"><table class="upsi-table"><tbody>',
    '      <tr v-for="c in (nutInfo.cmds||[])" :key="c.name"><td class="upsi-mono">{{ c.name }} <span v-if="c.usedByApp" class="upsi-tag blue">{{ t.usedByApp }}</span></td><td class="upsi-muted">{{ c.desc }}</td></tr></tbody></table></div></div>',
    '  </div>',
    '  <div class="upsi-actions" v-if="tab!==\'Nut\'"><button class="upsi-btn" :disabled="busy" @click="resetForm">{{ t.reset }}</button><button class="upsi-btn primary" :disabled="busy" @click="save">{{ t.apply }}</button></div>',
    '</div>',

    '</div></div>',
    '</v-app-window></v-app-instance>'
  ].join('\n');

  function pathOf(pts) {
    return pts.map(function (p, i) { return (i ? 'L' : 'M') + p[0].toFixed(1) + ' ' + p[1].toFixed(1); }).join(' ');
  }
  function niceGrid(lo, hi, n) {
    var span = Math.max(1e-6, hi - lo), raw = span / n, mag = Math.pow(10, Math.floor(Math.log(raw) / Math.LN10));
    var step = [1, 2, 2.5, 5, 10].map(function (k) { return k * mag; }).filter(function (s) { return s >= raw; })[0] || 10 * mag;
    var out = [];
    for (var v = Math.ceil(lo / step) * step; v <= hi + 1e-9; v += step) out.push(Math.round(v * 100) / 100);
    return out;
  }

  var Instance = {
    template: TEMPLATE,
    data: function () {
      var lang = dsmLang();
      return {
        lang: lang, t: T[lang], icons: ICONS, views: ['overview', 'health', 'tests', 'power', 'profile', 'alerts'],
        view: 'overview', tab: 'Battery', tabs: ['Battery', 'Shutdown', 'Nut'],
        loaded: false, authError: false, busy: false, toast: null, beta: true,
        state: {}, settings: null, form: null, serviceRunning: false, version: '',
        recent: [], daily: [], allTests: null, nutInfo: {}, kind: 'deep', unplugAck: false, cmdCopied: false, floor: 60, floorTouched: false, sched: null, nb: null,
        storage: {}, range: '7d', ranges: [{ k: '24h', days: 1 }, { k: '7d', days: 7 }, { k: '30d', days: 30 }, { k: '90d', days: 90 }, { k: '1y', days: 365 }],
        powerHist: null, incidents: [], openIncidents: [], incFilter: 'all', incFilters: ['all', 'outage', 'sag', 'swell', 'frequency', 'other']
      };
    },
    computed: {
      u: function () { return (this.state && this.state.ups) || {}; },
      nut: function () { return (this.state && this.state.nut) || {}; },
      health: function () { return (this.state && this.state.health) || {}; },
      syno: function () { return (this.state && this.state.synology) || {}; },
      test: function () { return (this.state && this.state.test) || {}; },
      can: function () { return (this.state && this.state.can) || { quick: 'no_ups', deep: 'no_ups' }; },
      p: function () { return (this.settings && this.settings.profile) || {}; },
      demo: function () { return !!(this.state && this.state.demo); },
      connected: function () { return !!this.nut.connected; },
      noHelper: function () { return this.nut.commands === false; },
      // the DSM Task Scheduler command: runs `upsi root` only if the program matches the fingerprint
      // that DSM installed, owned by root, with the package (see engine/src/rootcmd.cpp)
      rootTaskCmd: function () {
        var p = '/var/packages/upsinsight';
        return 'B=' + p + '/target/bin/upsi; if grep -qx "# upsi-sha256: $(sha256sum $B | cut -c1-64)" ' + p +
          '/conf/systemd/pkg-upsinsight-monitor.service; then $B root; else echo "UPS Insight: the program does not match the package fingerprint"; fi';
      },
      pollSeconds: function () { return (this.settings && this.settings.nut.pollSeconds) || 5; },
      nutText: function () {
        var m = /upsd ([0-9.]+)/.exec(this.nut.server || ''), d = this.u.driver;
        return (m ? 'NUT ' + m[1] : '') + (d ? (m ? ' · ' : '') + d : '');
      },
      beeperOff: function () { return this.u.beeper === 'muted' || this.u.beeper === 'disabled'; },
      status: function () {
        var t = this.t, u = this.u, sub = [];
        if (!this.connected) return { level: 'bad', title: t.stLost, sub: this.nut.error || '' };
        var testOn = this.test.active && u.onBattery;
        var title = u.lowBattery ? t.stLow : testOn ? t.stTest : u.onBattery ? t.stOnBattery : u.mode === 'bypass' ? t.stBypass : u.mode === 'off' ? t.stOff : u.online ? t.stOnline : t.stUnknown;
        var level = u.lowBattery || u.replaceBattery ? 'bad' : u.onBattery ? 'warn' : u.online ? 'good' : 'unknown';
        sub.push(((u.mfr || '').indexOf('American Power') === 0 ? 'APC ' : '') + (u.model || ''));
        if (u.charge != null) sub.push(u.onBattery ? fmt(t.discharging, u.charge) : u.charge >= 99 && !u.charging ? t.fullyCharged : fmt(t.charging, u.charge));
        var last = this.lastTestOf(null);
        if (last) sub.push(fmt(t.lastTestAgo, { passed: t.passedW, failed: t.failedW, aborted: t.abortedW, warning: t.warningW }[last.result] || last.result, this.ago(last.t)));
        return { level: level, title: title, sub: sub.filter(Boolean).join(' · ') };
      },
      battPill: function () {
        var u = this.u, t = this.t;
        if (u.onBattery) return { cls: 'warn', text: t.onBatteryPill };
        if (u.charging || (u.charge != null && u.charge < 99)) return { cls: 'blue', text: t.chargingPill };
        return { cls: 'good', text: t.charged };
      },
      ringDash: function () { var c = 2 * Math.PI * 52, v = Math.max(0, Math.min(100, this.u.charge || 0)); return (c * v / 100).toFixed(1) + ' ' + c.toFixed(1); },
      ringClass: function () { var c = this.u.charge; return c == null ? '' : c <= 20 ? 'bad' : c <= 50 || this.u.onBattery ? 'warn' : 'good'; },
      modeWord: function () { return { line: this.t.line, battery: this.t.onBatt, bypass: this.t.bypass, off: this.t.off }[this.u.mode] || '—'; },
      avrWord: function () { return { trim: this.t.avrTrim, boost: this.t.avrBoost }[this.u.avr] || this.t.avrIdle; },
      sohWord: function () { return { good: this.t.good, fair: this.t.fair, poor: this.t.poor }[this.health.sohLevel] || this.t.unknownW; },
      irClass: function () { var d = this.health.irDeltaPct; return d == null ? 'upsi-muted' : d >= 50 ? 'bad' : d >= 10 ? 'warn' : 'upsi-muted'; },
      irRate: function () {
        var tr = this.health.irTrend || [];
        if (tr.length < 2) return '';
        var lastT = tr[tr.length - 1][0], ref = tr[0];
        for (var i = tr.length - 1; i >= 0; i--) if (lastT - tr[i][0] >= 330 * 86400) { ref = tr[i]; break; }
        var yrs = Math.max(0.25, (lastT - ref[0]) / (365 * 86400)), pct = (tr[tr.length - 1][1] / ref[1] - 1) * 100 / yrs;
        return fmt(this.t.perYear, this.signed(Math.round(pct)));
      },
      ageText: function () { return this.health.ageMonths == null ? '—' : this.ym(this.health.ageMonths); },
      chemName: function () { return { agm: 'VRLA AGM', agm_long: 'VRLA AGM', gel: 'VRLA gel', lifepo4: 'LiFePO4' }[this.p.chemistry] || ''; },
      chemShort: function () { var t = this.t; return { agm: t.chemAgm, agm_long: t.chemAgmLong, gel: t.chemGel, lifepo4: t.chemLfp }[this.p.chemistry] || '—'; },
      connText: function () {
        var d = this.u.driver || '', usb = d.indexOf('usb') !== -1;
        var local = /^(127\.|::1|localhost)/.test(this.nut.host || '');
        return (usb && local ? 'USB · ' : (this.nut.host || '') + ' · ') + (d || '—');
      },
      netText: function () {
        var s = (this.state && this.state.synology) || {};
        if (s.networkServer === false) return this.t.serverOff;
        if (s.networkServer === true || s.clients) return fmt(this.t.clients, s.clients || 0);
        return '—';
      },
      safeText: function () {
        var s = (this.state && this.state.synology) || {};
        return s.safeModeLowBattery ? this.t.safeLow : s.safeModeMinutes ? fmt(this.t.safeAfter, s.safeModeMinutes) : this.t.unknownSyno;
      },
      retention: function () { return (this.settings && this.settings.history && this.settings.history.days) || 30; },
      floorLow: function () { var m = (this.state && this.state.floorMin) || 0; return Math.max(40, Math.ceil(m / 5) * 5); },
      // DSM set to "after N minutes on battery" and a deep test that would last longer
      // the guided test: for UPSs that cannot run a battery test themselves
      showUnplug: function () { var c = this.can || {}; return c.unplug != null && c.deep !== '' && c.quick !== ''; },
      dsmTimeRisk: function () {
        var s = (this.state && this.state.synology) || {}, d = this.deepMinutes;
        return s.safeModeMinutes && !s.safeModeLowBattery && typeof d === 'number' && d >= s.safeModeMinutes ? s.safeModeMinutes : 0;
      },
      nominalV: function () { return this.u.inVnom || (this.u.inV > 160 ? 230 : this.u.inV ? 120 : '—'); },
      nominalHz: function () { return this.u.inHz ? (this.u.inHz < 55 ? 50 : 60) : '—'; },
      powerSpan: function () {
        var days = (this.ranges.filter(function (r) { return r.k === this.range; }, this)[0] || { days: 7 }).days;
        var to = Math.floor(Date.now() / 1000);
        return { from: to - days * 86400, to: to, days: days };
      },
      allIncidents: function () {
        var open = this.openIncidents || [], from = this.powerSpan.from;
        return this.incidents.concat(open).filter(function (i) { return i.end >= from; }).sort(function (a, b) { return b.start - a.start; });
      },
      powerCards: function () {
        var t = this.t, self = this, by = function (k) { return self.allIncidents.filter(function (i) { return i.type === k; }); };
        var out = by('outage'), sag = by('sag'), sw = by('swell'), fr = by('frequency');
        var sum = 0, lo = Infinity, hi = -Infinity, flo = Infinity, fhi = -Infinity;
        out.forEach(function (i) { sum += i.durationS || 0; });
        sag.forEach(function (i) { if (i.min != null) lo = Math.min(lo, i.min); });
        sw.forEach(function (i) { if (i.max != null) hi = Math.max(hi, i.max); });
        fr.forEach(function (i) { if (i.min != null) flo = Math.min(flo, i.min); if (i.max != null) fhi = Math.max(fhi, i.max); });
        return [
          { k: 'outage', title: t.cOutages, count: out.length, sub: out.length ? fmt(t.cOutagesSub, this.durText(sum)) : t.noneSub },
          { k: 'sag', title: t.cSags, count: sag.length, sub: sag.length && lo < Infinity ? fmt(t.cSagsSub, Math.round(lo)) : t.noneSub },
          { k: 'swell', title: t.cSwells, count: sw.length, sub: sw.length && hi > -Infinity ? fmt(t.cSwellsSub, Math.round(hi)) : t.noneSub },
          { k: 'frequency', title: t.cFreq, count: fr.length, sub: fr.length && flo < Infinity ? fmt(t.cFreqSub, flo.toFixed(1), fhi.toFixed(1)) : t.noneSub }
        ];
      },
      outletRows: function () {
        var t = this.t;
        return (this.u.outlets || []).map(function (o) {
          return { n: o.n, name: o.desc || (o.n ? fmt(t.outletN, o.n) : t.outletMain), eco: o.eco,
            state: [o.status === 'off' ? t.outletOff : o.status === 'on' ? t.outletOn : '', o.w != null ? Math.round(o.w) + ' W' : o.va != null ? Math.round(o.va) + ' VA' : ''].filter(Boolean).join(' · '),
            cls: o.status === 'off' ? 'warn' : o.status === 'on' ? 'good' : '' };
        });
      },
      ecoWarn: function () {
        var eco = this.outletRows.filter(function (o) { return o.eco; }).map(function (o) { return o.name; });
        return eco.length ? fmt(this.t.ecoWarn, eco.join(', '), this.u.ecoThresholdVA != null ? this.u.ecoThresholdVA : '—') : '';
      },
      energyCards: function () {
        var h = this.powerHist, t = this.t;
        if (!h || !h.energyMinutes) return [];
        var pw = (this.settings && this.settings.power) || {}, price = pw.price || 0, cur = pw.currency || '';
        var money = function (x) { return (Math.round(x * 100) / 100).toFixed(2) + (cur ? ' ' + cur : ''); };
        var kwh = h.energyWh / 1000, avgW = h.energyWh * 60 / h.energyMinutes, yearKwh = avgW * 8.766;
        var kw = function (x) { return (x < 10 ? x.toFixed(2) : x < 100 ? x.toFixed(1) : Math.round(x)) + ' kWh'; };
        var est = this.u.loadSource === 'profile';
        return [
          { k: 'energy', title: t.cEnergy, value: kw(kwh), sub: fmt(t.cEnergySub, h.energyMinutes >= 2880 ? Math.round(h.energyMinutes / 1440) + ' ' + t.days : this.durText(h.energyMinutes * 60)), est: est },
          { k: 'avg', title: t.cAvgW, value: Math.round(avgW) + ' W', sub: fmt(t.cAvgWSub, Math.round(h.peakW || 0)), est: est },
          { k: 'year', title: t.cYear, value: kw(yearKwh), sub: price > 0 ? fmt(t.cPerYear, money(yearKwh * price)) : '', est: est },
          { k: 'cost', title: t.cCost, value: price > 0 ? money(kwh * price) : '—', sub: price > 0 ? fmt(t.cCostSub, price + (cur ? ' ' + cur : '')) : t.cCostOff, est: est && price > 0 }
        ];
      },
      incidentRows: function () {
        var self = this, t = this.t, f = this.incFilter, main = ['outage', 'sag', 'swell', 'frequency'];
        return this.allIncidents.filter(function (i) { return f === 'all' || i.type === f || (f === 'other' && main.indexOf(i.type) < 0); }).map(function (i) {
          var ex = '—', det = [], d = i.durationS || 0, res = i.resolutionS || 0;
          switch (i.type) {
            case 'outage':
              ex = fmt(t.dOutage, i.chargeStart != null ? i.chargeStart : '—', i.min != null ? i.min : '—');
              if (i.reason) det.push(fmt(i.reasonGuessed ? t.dReasonGuess : t.dReason, t['cause_' + i.reason] || i.reason));
              if (i.ir) det.push(fmt(t.dIr, i.ir));
              if (i.inVBefore) det.push(fmt(t.dBefore, Math.round(i.inVBefore)));
              if (i.runtimeMinS != null) det.push(fmt(t.dRuntime, Math.round(i.runtimeMinS / 60)));
              break;
            case 'sag': ex = i.min != null ? Math.round(i.min) + ' V' : '—'; det.push(fmt(t.dLimit, Math.round(i.limit))); if (i.avrS) det.push(fmt(t.dAvr, i.avrS)); break;
            case 'swell': ex = i.max != null ? Math.round(i.max) + ' V' : '—'; det.push(fmt(t.dLimit, Math.round(i.limit))); if (i.avrS) det.push(fmt(t.dAvr, i.avrS)); break;
            case 'frequency': ex = i.min != null ? i.min.toFixed(1) + (i.max !== i.min ? '–' + i.max.toFixed(1) : '') + ' Hz' : '—'; det.push(fmt(t.dFreq, i.nominal, i.limit)); break;
            case 'overload': ex = i.max != null ? i.max + ' %' : '—'; break;
            case 'lowBattery': ex = i.min != null ? i.min + ' %' : '—'; break;
            case 'linkLost': if (i.error) det.push(i.error); break;
          }
          var dur = i.open ? self.durText(d) + ' · ' + t.inProgress : d < res ? fmt(t.lessThan, res) : self.durText(d);
          return { when: self.dateTime(i.start), type: t['inc_' + i.type] || i.type, dur: dur, extreme: ex, details: det.join(' · '),
            cls: i.type === 'outage' || i.type === 'lowBattery' ? 'bad' : i.open ? 'warn' : 'warn' };
        });
      },
      vChart: function () {
        var h = this.powerHist, out = { avg: '', area: '', bands: [], limits: [], grid: [], labels: [] };
        if (!h || !h.points || h.points.length < 2) return out;
        var c = h.columns, I = function (k) { return c.indexOf(k); }, pts = h.points.filter(function (p) { return p[I('inV')] > 0; });
        if (pts.length < 2) return out;
        var sp = this.powerSpan, W = 960, X = function (t) { return 40 + (t - sp.from) / (sp.to - sp.from) * (W - 40); };
        var pw = (this.settings && this.settings.power) || { sagPct: 10, swellPct: 10 }, nom = this.u.inVnom || 230;
        var lowL = nom * (1 - pw.sagPct / 100), highL = nom * (1 + pw.swellPct / 100);
        var lo = lowL, hi = highL;
        pts.forEach(function (p) { if (p[I('inMin')] > 0) lo = Math.min(lo, p[I('inMin')]); hi = Math.max(hi, p[I('inMax')]); });
        lo -= 4; hi += 4;
        var y = function (v) { return 146 - (v - lo) / (hi - lo) * 140; };
        out.avg = pathOf(pts.map(function (p) { return [X(p[0]), y(p[I('inV')])]; }));
        var top = pts.map(function (p) { return [X(p[0]), y(p[I('inMax')] || p[I('inV')])]; });
        var bot = pts.slice().reverse().map(function (p) { return [X(p[0]), y(p[I('inMin')] || p[I('inV')])]; });
        out.area = pathOf(top.concat(bot)) + ' Z';
        out.limits = [y(lowL), y(highL)];
        var bw = Math.max(2, (h.bucketS || 60) / (sp.to - sp.from) * (W - 40));
        h.points.forEach(function (p) { if (p[I('obS')] > 0) out.bands.push({ x: X(p[0]), w: bw }); });
        out.grid = niceGrid(lo, hi, 4).map(function (v) { return { v: v, y: y(v) }; });
        for (var i = 0; i < 5; i++) {
          var ts = sp.from + (sp.to - sp.from) * i / 5;
          out.labels.push(sp.days <= 1 ? this.clock(ts) : this.dateShort(ts).replace(/ \d{4}$/, ''));
        }
        out.labels.push(this.t.now);
        return out;
      },
      fChart: function () {
        var h = this.powerHist, out = { avg: '', area: '', limits: [], grid: [] };
        if (!h || !h.points) return out;
        var c = h.columns, I = function (k) { return c.indexOf(k); }, pts = h.points.filter(function (p) { return p[I('hz')] > 0; });
        if (pts.length < 2) return out;
        var sp = this.powerSpan, W = 480, X = function (t) { return 40 + (t - sp.from) / (sp.to - sp.from) * (W - 40); };
        var nom = this.nominalHz === '—' ? 50 : this.nominalHz, tol = ((this.settings && this.settings.power) || {}).freqTol || 1;
        var lo = nom - tol - 0.3, hi = nom + tol + 0.3;
        pts.forEach(function (p) { lo = Math.min(lo, p[I('hzMin')] || p[I('hz')]); hi = Math.max(hi, p[I('hzMax')] || p[I('hz')]); });
        var y = function (v) { return 116 - (v - lo) / (hi - lo) * 112; };
        out.avg = pathOf(pts.map(function (p) { return [X(p[0]), y(p[I('hz')])]; }));
        var top = pts.map(function (p) { return [X(p[0]), y(p[I('hzMax')] || p[I('hz')])]; });
        var bot = pts.slice().reverse().map(function (p) { return [X(p[0]), y(p[I('hzMin')] || p[I('hz')])]; });
        out.area = pathOf(top.concat(bot)) + ' Z';
        out.limits = [y(nom - tol), y(nom + tol)];
        out.grid = niceGrid(lo, hi, 3).map(function (v) { return { v: v, y: y(v) }; });
        return out;
      },
      lifeText: function () {
        var h = this.health, f = this.form && this.form.profile;
        return fmt(this.t.lifeText, h.lifeMin, h.lifeMax, h.lifeAtTemp != null ? (Math.round(h.lifeAtTemp * 2) / 2) : '—', f ? f.roomTemp : '');
      },
      day: function () {
        var pts = this.recent, out = { loadPath: '', inPath: '', bands: [], labels: [] };
        if (pts.length < 2) return out;
        var t1 = Math.floor(Date.now() / 1000), t0 = t1 - 86400, W = 660;
        var x = function (t) { return Math.max(0, Math.min(W, (t - t0) / 86400 * W)); };
        var lmax = 0, vlo = Infinity, vhi = -Infinity;
        pts.forEach(function (p) { lmax = Math.max(lmax, p[1]); if (p[2] > 0) { vlo = Math.min(vlo, p[3] > 0 ? p[3] : p[2]); vhi = Math.max(vhi, p[2]); } });
        lmax = Math.max(20, Math.ceil(lmax * 1.6 / 10) * 10);
        var vmid = (vlo + vhi) / 2, vspan = Math.max(40, (vhi - vlo) * 1.4);
        out.loadPath = pathOf(pts.map(function (p) { return [x(p[0]), 116 - p[1] / lmax * 100]; }));
        out.inPath = pathOf(pts.filter(function (p) { return p[2] > 0; }).map(function (p) { var v = p[8] > 0 && p[3] > 0 ? p[3] : p[2]; return [x(p[0]), 30 - (v - vmid) / vspan * 50]; }));
        var self = this, sag = null;
        pts.forEach(function (p) { if (p[8] > 0) { out.bands.push({ x: x(p[0]) }); sag = p; } });
        for (var h = 0; h < 4; h++) out.labels.push({ text: this.clock(t0 + h * 6 * 3600) });
        if (sag) out.labels.push({ text: fmt(this.t.sagNote, this.clock(sag[0]), Math.round(sag[3]), sag[8]), warn: true });
        out.labels.push({ text: this.t.now });
        return out;
      },
      year: function () {
        var rows = this.daily.filter(function (r) { return r[1] > 0; }), out = { path: '', from: '', to: '', last: null };
        if (rows.length < 2) return out;
        var t0 = rows[0][0], t1 = rows[rows.length - 1][0], lo = Infinity, hi = -Infinity;
        rows.forEach(function (r) { lo = Math.min(lo, r[1]); hi = Math.max(hi, r[1]); });
        var pad = Math.max(4, (hi - lo) * 0.6);
        var y = function (v) { return 110 - (v - (lo - pad)) / ((hi + pad) - (lo - pad)) * 100; };
        // weekly average for a calm line
        var pts = [], acc = [];
        rows.forEach(function (r, i) { acc.push(r); if (acc.length === 7 || i === rows.length - 1) { var s = 0; acc.forEach(function (a) { s += a[1]; }); pts.push([acc[acc.length - 1][0], s / acc.length]); acc = []; } });
        var X = function (t) { return (t - t0) / Math.max(1, t1 - t0) * 316; };
        out.path = pathOf(pts.map(function (p) { return [X(p[0]), y(p[1])]; }));
        out.last = [X(pts[pts.length - 1][0]), y(pts[pts.length - 1][1])];
        out.from = this.monthYearTs(t0) + ' · ' + Math.round(pts[0][1]) + ' min';
        out.to = this.t.now + ' · ' + Math.round(pts[pts.length - 1][1]) + ' min';
        return out;
      },
      irChart: function () {
        var tr = this.health.irTrend || [], out = { path: '', grid: [], labels: [], limitY: null };
        var base = this.health.irBaseline;
        if (!tr.length) return out;
        var lo = Infinity, hi = -Infinity;
        tr.forEach(function (p) { lo = Math.min(lo, p[1]); hi = Math.max(hi, p[1]); });
        if (base) { lo = Math.min(lo, base); hi = Math.max(hi, base * 1.5); }
        lo = lo * 0.92; hi = hi * 1.04;
        var t0 = tr[0][0], t1 = Math.max(tr[tr.length - 1][0], t0 + 86400);
        var y = function (v) { return 145 - (v - lo) / (hi - lo) * 135; }, X = function (t) { return 40 + (t - t0) / (t1 - t0) * 436; };
        out.path = pathOf(tr.map(function (p) { return [X(p[0]), y(p[1])]; }));
        if (base) out.limitY = y(base * 1.5);
        out.grid = niceGrid(lo, hi, 4).map(function (v) { return { v: v, y: y(v) }; });
        for (var i = 0; i < 4; i++) out.labels.push(this.monthYearTs(t0 + (t1 - t0) * i / 4));
        out.labels.push(this.t.now);
        return out;
      },
      lastDeep: function () {
        var tests = (this.state && this.state.tests) || [];
        for (var i = tests.length - 1; i >= 0; i--) if (tests[i].kind === 'deep' && tests[i].curve && tests[i].curve.length > 2) return tests[i];
        return null;
      },
      curve: function () {
        var d = this.lastDeep, out = { path: '', newPath: '', grid: [], stepX: 0, note: '' };
        if (!d) return out;
        var c = d.curve, endC = d.chargeEnd != null ? d.chargeEnd : c[c.length - 1][2];
        var amps = d.loadW / (0.85 * (d.stepV || 25)), base = this.health.irBaseline, ir = d.ir;
        var lift = ir && base ? (ir - base) / 1000 * amps : 0;   // what a new pack would hold at this current
        var vs = c.map(function (p) { return p[1]; }).concat([d.v0 || c[0][1]]);
        var lo = Math.min.apply(null, vs) - 0.3, hi = Math.max.apply(null, vs) + 0.3;
        var X = function (ch) { return 40 + (100 - ch) / Math.max(1, 100 - endC) * 436; }, y = function (v) { return 145 - (v - lo) / (hi - lo) * 135; };
        var pts = [[X(100), y(d.v0 || c[0][1])]].concat(c.map(function (p) { return [X(p[2]), y(p[1])]; }));
        out.path = pathOf(pts);
        out.newPath = pathOf(c.map(function (p) { return [X(p[2]), y(p[1] + lift)]; }));
        out.stepX = X(100) + 6;
        out.grid = niceGrid(lo, hi, 3).map(function (v) { return { v: v, y: y(v) }; });
        if (d.ir) out.note = fmt(this.t.stepNote, ((d.v0 || 0) - (d.stepV || 0)).toFixed(2), amps.toFixed(1), d.ir);
        return out;
      },
      runChart: function () {
        var tt = this.test, c = tt.curve || [], out = { path: '', proj: '', stopX: 0 };
        if (c.length < 1) return out;
        var total = tt.projectedStop ? Math.max(tt.elapsedS + 30, tt.projectedStop - tt.startedAt) : Math.max(tt.elapsedS * 1.6, 300);
        var vs = c.map(function (p) { return p[1]; }).concat([tt.v0]);
        var lo = Math.min.apply(null, vs) - 0.6, hi = Math.max.apply(null, vs) + 0.2;
        var X = function (s) { return s / total * 590; }, y = function (v) { return 125 - (v - lo) / (hi - lo) * 115; };
        var pts = [[0, y(tt.v0)], [X(c[0][0]) || 2, y(tt.v0)]].concat(c.map(function (p) { return [X(p[0]), y(p[1])]; }));
        out.path = pathOf(pts);
        if (tt.projectedStop && c.length > 3) {
          var a = c[Math.max(0, c.length - 10)], b = c[c.length - 1], slope = (b[1] - a[1]) / Math.max(1, b[0] - a[0]);
          var endS = tt.projectedStop - tt.startedAt;
          out.proj = pathOf([[X(b[0]), y(b[1])], [X(endS), y(b[1] + slope * (endS - b[0]))]]);
          out.stopX = X(endS);
        }
        return out;
      },
      minutesLeft: function () {
        var tt = this.test;
        return tt.projectedStop ? Math.max(0, Math.round((tt.projectedStop - Date.now() / 1000) / 60)) : '?';
      },
      deepMinutes: function () {
        var rt = this.u.runtimeS, f = this.floor;
        return rt ? Math.max(1, Math.round(rt / 60 * (100 - f) / 100 * 0.9)) : '?';
      },
      schedText: function () {
        var s = (this.settings && this.settings.tests) || {}, t = this.t;
        var w = function (f) { return { off: t.fOff, weekly: t.fWeekly, monthly: t.fMonthly, quarterly: t.fQuarterly, yearly: t.fYearly }[f] || f; };
        return fmt(t.schedule, w(s.quick), w(s.deep));
      },
      testRows: function () {
        var self = this, t = this.t, list = (this.allTests || (this.state && this.state.tests) || []).slice().reverse();
        return list.map(function (r) {
          var res = { passed: t.rPassed, warning: t.rWarning, failed: t.rFailed, aborted: t.rAborted }[r.result] || r.result;
          if (r.reason && r.kind !== 'quick') res += ' · ' + (t['reason_' + r.reason] || r.reason);
          return {
            date: self.dateTime(r.t), type: self.kindT(r.kind) + (r.by === 'scheduled' ? ' ' + t.scheduledT : ''),
            dur: self.durText(r.durationS), end: r.chargeEnd == null ? '—' : r.chargeEnd + ' %' + (r.reason === 'floor' ? ' ' + t.floorSuffix : ''),
            ir: r.ir ? r.ir + ' mΩ' : '—', soh: r.capacityIdx ? fmt(t.capIdx, r.capacityIdx) : r.soh ? r.soh + ' %' : '—', result: res,
            cls: r.result === 'passed' ? 'good' : r.result === 'failed' ? 'bad' : 'warn'
          };
        });
      },
      eventRows: function () {
        var self = this, t = this.t, ev = ((this.state && this.state.events) || []).slice().reverse();
        return ev.map(function (e) {
          var a = e.args || [], txt;
          switch (e.code) {
            case 'onBattery': txt = a[0] ? fmt(t.ev_onBattery, Math.round(a[0])) : fmt(t.ev_onBatteryReason, '', t['cause_' + a[1]] || a[1] || ''); break;
            case 'powerRestored': txt = fmt(t.ev_powerRestored, self.durText(a[0])); break;
            case 'testStarted': txt = fmt(t.ev_testStarted, self.kindT(a[0]), t[a[1]] || a[1]); break;
            case 'testDone':
              txt = fmt(t.ev_testDone, self.kindT(a[0]), ({ passed: t.passedEv, failed: t.failedW, aborted: t.abortedW, warning: t.warningW }[a[1]] || a[1]),
                a[0] !== 'quick' && a[2] ? ' — ' + (t['reason_' + a[2]] || a[2]) + (a[3] != null ? ' (' + a[3] + ' %' + (a[4] ? ', ' + a[4] + ' mΩ' : '') + ')' : '') : '');
              break;
            case 'batteryOld': txt = fmt(t.ev_batteryOld, self.ym(a[0])); break;
            case 'sag': case 'swell': txt = fmt(t['ev_' + e.code], a[0] != null ? Math.round(a[0]) : '—', self.durText(a[1])); break;
            case 'frequency': txt = fmt(t.ev_frequency, a[0] != null ? Number(a[0]).toFixed(1) : '—', a[1] != null ? Number(a[1]).toFixed(1) : '—', self.durText(a[2])); break;
            default: txt = fmt(t['ev_' + e.code] || e.code, a[0], a[1], a[2]);
          }
          return { when: self.dateTime(e.t, true), text: txt, cls: e.level === 'error' ? 'bad' : e.level === 'warning' ? 'warn' : (e.code === 'testStarted' ? 'blue' : 'good') };
        });
      },
      adviceRows: function () {
        var self = this, t = this.t, h = this.health, s = (this.state && this.state.synology) || {};
        var esc = function (x) { return String(x == null ? '—' : x).replace(/[&<>"]/g, function (c) { return { '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]; }); };
        return ((this.state && this.state.advice) || []).map(function (a) {
          var g = a.args || [], text;
          switch (a.code) {
            case 'planIr': text = fmt(esc(t.planIr), esc(self.signed(g[0])), esc(self.ym(g[1])), esc(g[2]), '<b>' + esc(g[3] ? self.quarter(g[3]) : '—') + '</b>'); break;
            case 'planDate': text = fmt(esc(t.planDate), '<b>' + esc(self.quarter(g[0])) + '</b>', esc(t['why' + String(g[1]).charAt(0).toUpperCase() + String(g[1]).slice(1)] || g[1])); break;
            case 'runtimeOk': case 'runtimeShort':
              text = fmt(esc(t[a.code + (g[1] == null ? 'NL' : '')]), esc(g[0]), esc(g[1]), g[2] ? esc(fmt(a.code === 'runtimeOk' ? t.keepTrigger : t.triggerIs, g[2])) : ''); break;
            default: text = fmt(esc(t[a.code] || a.code), esc(g[0]), esc(g[1]), esc(g[2]));
          }
          var label = { plan: t.kPlan, heat: t.kHeat, ok: t.kOk, warn: t.kWarn, tip: t.kTip, replace: t.kReplace }[a.kind] || a.kind;
          return { kind: a.kind, label: label, html: text };
        });
      }
    },
    watch: {
      showUnplug: { immediate: true, handler: function (v) { if (v && this.kind !== 'unplug' && this.can[this.kind] === 'not_supported') this.kind = 'unplug'; } },
      view: function (v) {
        if (v === 'alerts') { this.view = 'profile'; this.tab = 'Shutdown'; return; }
        if (v === 'tests') this.loadTests();
        if (v === 'power') this.loadPower();
        if (v === 'overview' || v === 'health') { this.loadRecent(); this.loadDaily(); }
      },
      tab: function (x) { if (x === 'Nut') this.loadNut(); }
    },
    mounted: function () {
      var self = this;
      this.load().then(function () { self.loadRecent(); self.loadDaily(); });
      this.timer = setInterval(function () { self.load(); }, 5000);
      this.slowTimer = setInterval(function () { if (self.view === 'overview') self.loadRecent(); if (self.view === 'power') self.loadPower(); }, 60000);
      this.onResize = function () { self.fit(); };
      window.addEventListener('resize', this.onResize);
      this.$nextTick(function () {
        self.fit();
        setTimeout(self.onResize, 300); setTimeout(self.onResize, 1500);   // after DSM's opening animation
        if (window.ResizeObserver && self.fitAnchor) { self.resizeObs = new ResizeObserver(self.onResize); self.resizeObs.observe(self.fitAnchor); }
      });
    },
    beforeDestroy: function () {
      clearInterval(this.timer); clearInterval(this.slowTimer);
      window.removeEventListener('resize', this.onResize);
      if (this.resizeObs) this.resizeObs.disconnect();
    },
    errorCaptured: function (err, vm, info) { noteError('vue: ' + (err && err.stack || err) + ' (' + info + ')'); },
    methods: {
      fmtT: function (k, a, b, c, d) { return fmt(this.t[k], a, b, c, d); },
      dash: function (v) { return v === null || v === undefined || v === '' ? '—' : v; },
      volt: function (v) { return v == null ? '—' : Number(v).toFixed(1) + ' V'; },
      volt0: function (v) { return v == null ? '—' : Math.round(v) + ' V'; },
      signed: function (v) { return v == null ? '—' : (v > 0 ? '+' : '') + v; },
      navOn: function (v) {
        if (this.view === 'profile' && (v === 'profile' || v === 'alerts')) return (this.tab === 'Shutdown') === (v === 'alerts');
        return this.view === v;
      },
      go: function (v) { if (v === 'profile') this.tab = 'Battery'; this.view = v; },
      kindT: function (k) { return k === 'deep' ? this.t.deepT : k === 'unplug' ? this.t.unplugT : this.t.quickT; },
      whyNot: function (code) { return code ? (this.t['why_' + String(code).split(':')[0]] || code) : ''; },
      locale: function () { return this.lang === 'fre' ? 'fr-FR' : 'en-GB'; },
      clock: function (ts) { var d = new Date(ts * 1000); return ('0' + d.getHours()).slice(-2) + ':' + ('0' + d.getMinutes()).slice(-2); },
      clockDur: function (s) { s = Math.max(0, s || 0); return ('0' + Math.floor(s / 60)).slice(-2) + ':' + ('0' + (s % 60)).slice(-2); },
      dateShort: function (ts) { var d = new Date(ts * 1000); return ('0' + d.getDate()).slice(-2) + ' ' + this.t.months[d.getMonth()] + ' ' + d.getFullYear(); },
      dateTime: function (ts, short) {
        var d = new Date(ts * 1000), n = new Date();
        var day = d.toDateString() === n.toDateString() ? this.t.today : ('0' + d.getDate()).slice(-2) + ' ' + this.t.months[d.getMonth()] + (short ? '' : ' ' + d.getFullYear());
        return day + ' ' + this.clock(ts);
      },
      monthYearTs: function (ts) { var d = new Date(ts * 1000); return this.t.months[d.getMonth()] + ' ' + d.getFullYear(); },
      monthYear: function (s) {
        var m = /^(\d{4})[-\/](\d{2})/.exec(s || ''), a = /^(\d{2})\/(\d{2})\/(\d{2})$/.exec(s || '');
        if (m) return m[2] + '/' + m[1];
        if (a) return a[1] + '/20' + a[3];
        return s || '—';
      },
      quarter: function (ts) { var d = new Date(ts * 1000); return fmt(this.t.quarter, Math.floor(d.getMonth() / 3) + 1, d.getFullYear()); },
      ym: function (months) { if (months == null) return '—'; var y = Math.floor(months / 12), m = months % 12; return (y ? y + ' ' + this.t.y + ' ' : '') + m + ' ' + this.t.m; },
      durText: function (s) {
        if (s == null) return '—';
        if (s < 60) return s + ' ' + this.t.s;
        if (s < 3600) return Math.floor(s / 60) + ' ' + this.t.min + ' ' + (s % 60) + ' ' + this.t.s;
        return Math.floor(s / 3600) + ' ' + this.t.h + ' ' + Math.round(s % 3600 / 60) + ' ' + this.t.min;
      },
      ago: function (ts) {
        var s = Date.now() / 1000 - ts, t = this.t;
        var v = s < 3600 ? Math.max(1, Math.round(s / 60)) + ' ' + t.min : s < 86400 ? Math.round(s / 3600) + ' ' + t.h : Math.round(s / 86400) + ' ' + t.d;
        return fmt(t.ago, v);
      },
      todayIso: function () { var d = new Date(); return d.getFullYear() + '-' + ('0' + (d.getMonth() + 1)).slice(-2) + '-' + ('0' + d.getDate()).slice(-2); },
      lastTestOf: function (kind) {
        var tests = (this.state && this.state.tests) || [];
        for (var i = tests.length - 1; i >= 0; i--) if (!kind || tests[i].kind === kind) return tests[i];
        return null;
      },
      say: function (text, kind) {
        var self = this;
        this.toast = { text: text, kind: kind || 'ok' };
        clearTimeout(this.toastTimer);
        this.toastTimer = setTimeout(function () { self.toast = null; }, 5000);
      },
      load: function () {
        var self = this;
        return api('GET', 'm=state').then(function (j) {
          if (!j.ok) { self.authError = j.httpStatus === 401 || j.httpStatus === 403; if (!self.authError) self.loaded = true; return; }
          self.authError = false;
          self.state = j.state || {}; self.settings = j.settings; self.serviceRunning = j.serviceRunning; self.version = j.version; self.beta = j.beta !== false; self.storage = j.storage || {};
          if (!self.form) self.form = JSON.parse(JSON.stringify(j.settings));
          if (!self.floorTouched) self.floor = j.settings.tests.floor;
          self.loaded = true;
        });
      },
      loadRecent: function () { var self = this; api('GET', 'm=recent').then(function (j) { if (j.ok && j.recent) self.recent = j.recent.points || []; }); },
      loadDaily: function () { var self = this; api('GET', 'm=daily&days=365').then(function (j) { if (j.ok) self.daily = j.rows || []; }); },
      loadTests: function () { var self = this; api('GET', 'm=tests').then(function (j) { if (j.ok) self.allTests = j.tests; }); },
      setRange: function (r) { if (r.days > this.retention) return; this.range = r.k; this.loadPower(); },
      loadPower: function () {
        var self = this, sp = this.powerSpan;
        api('GET', 'm=history&from=' + sp.from + '&to=' + sp.to + '&max=900').then(function (j) { if (j.ok) self.powerHist = j; });
        api('GET', 'm=incidents&from=' + sp.from + '&to=' + sp.to).then(function (j) { if (j.ok) { self.incidents = j.incidents || []; self.openIncidents = j.open || []; } });
      },
      bytes: function (n) {
        if (n == null) return '—';
        return n < 1024 * 1024 ? Math.max(1, Math.round(n / 1024)) + ' KB' : (n / 1048576).toFixed(1) + ' MB';
      },
      exportPower: function () {
        var self = this, q = function (v) { v = v == null ? '' : String(v); return /[",;\n]/.test(v) ? '"' + v.replace(/"/g, '""') + '"' : v; };
        var L = [['UPS Insight ' + this.version, new Date().toISOString(), this.u.model || ''], [], ['incident', 'start', 'end', 'duration s', 'min', 'max', 'unit', 'details']];
        this.allIncidents.slice().reverse().forEach(function (i) {
          var det = Object.keys(i).filter(function (k) { return ['type', 'start', 'end', 'durationS', 'min', 'max', 'unit', 'open'].indexOf(k) < 0; }).map(function (k) { return k + '=' + i[k]; }).join(' ');
          L.push([i.type, new Date(i.start * 1000).toISOString(), i.open ? '' : new Date(i.end * 1000).toISOString(), i.durationS, i.min, i.max, i.unit, det]);
        });
        var h = this.powerHist;
        if (h && h.points) {
          L.push([]);
          L.push(['time'].concat(h.columns.slice(1)));
          h.points.forEach(function (p) { L.push([new Date(p[0] * 1000).toISOString()].concat(p.slice(1))); });
        }
        this.download(L.map(function (r) { return r.map(q).join(','); }).join('\r\n') + '\r\n', 'UPS-Insight-power-' + this.range + '-' + this.todayIso() + '.csv', 'text/csv;charset=utf-8', true);
      },
      download: function (text, name, type, bom) {
        var a = document.createElement('a');
        a.href = URL.createObjectURL(new Blob([(bom ? '\ufeff' : '') + text], { type: type }));
        a.download = name;
        document.body.appendChild(a); a.click();
        setTimeout(function () { URL.revokeObjectURL(a.href); a.remove(); }, 1000);
      },
      loadNut: function () { var self = this; api('GET', 'm=nut').then(function (j) { if (j.ok) self.nutInfo = j.nut || {}; }); },
      refreshNut: function () {
        var self = this;
        this.busy = true;
        api('POST', 'm=refresh', {}).then(function () { self.busy = false; setTimeout(function () { self.loadNut(); }, 1500); });
      },
      copyRootCmd: function () {
        var self = this, text = this.rootTaskCmd, done = function () { self.cmdCopied = true; setTimeout(function () { self.cmdCopied = false; }, 2000); };
        if (navigator.clipboard && window.isSecureContext) { navigator.clipboard.writeText(text).then(done); return; }
        var ta = document.createElement('textarea');   // DSM over plain http: no clipboard API
        ta.value = text; ta.style.position = 'fixed'; ta.style.opacity = '0';
        document.body.appendChild(ta); ta.select();
        try { document.execCommand('copy'); done(); } catch (e) {}
        document.body.removeChild(ta);
      },
      startTest: function (kind) {
        var self = this, t = this.t;
        if (kind === 'deep' && !window.confirm(fmt(t.confirmDeep, this.floor, this.deepMinutes))) return;
        if (kind === 'quick' && !window.confirm(t.confirmQuick)) return;
        if (kind === 'unplug' && !window.confirm(fmt(t.confirmUnplug, this.floor, this.deepMinutes))) return;
        this.busy = true;
        api('POST', 'm=test', { kind: kind, floor: this.floor }).then(function (j) {
          self.busy = false;
          self.say(j.ok ? t.testStarted : fmt(t.testFailedMsg, self.whyNot(j.error) || j.error), j.ok ? 'ok' : 'err');
          if (j.ok && kind !== 'quick') self.view = 'tests';
          return self.load();
        });
      },
      stopTest: function () {
        var self = this;
        this.busy = true;
        api('POST', 'm=stoptest', {}).then(function () { self.busy = false; self.loadTests(); return self.load(); });
      },
      mute: function () {
        var self = this;
        this.busy = true;
        var on = this.beeperOff;
        api('POST', 'm=beeper', { command: on ? this.can.beeperOn : this.can.beeper }).then(function (j) { self.busy = false; if (j.ok) self.say(on ? self.t.unmuted : self.t.muted); self.load(); });
      },
      openSched: function () { var s = this.settings.tests; this.sched = { quick: s.quick, deep: s.deep, day: s.day, hour: s.hour }; },
      saveSched: function () {
        var f = JSON.parse(JSON.stringify(this.settings));
        Object.keys(this.sched).forEach(function (k) { f.tests[k] = this.sched[k]; }, this);
        this.sched = null;
        this.post(f);
      },
      newBattery: function () {
        var self = this;
        this.busy = true;
        api('POST', 'm=newbattery', this.nb).then(function (j) {
          self.busy = false;
          self.nb = null;
          self.say(j.ok ? self.t.newBatteryDone : self.t.saveFailed, j.ok ? 'ok' : 'err');
          self.form = null;
          return self.load();
        });
      },
      resetForm: function () { this.form = JSON.parse(JSON.stringify(this.settings)); },
      save: function () { this.post(this.form); },
      post: function (body) {
        var self = this;
        this.busy = true;
        api('POST', 'm=settings', body).then(function (j) {
          self.busy = false;
          if (!j.ok) { self.say(self.t.saveFailed, 'err'); return; }
          self.settings = j.settings; self.form = JSON.parse(JSON.stringify(j.settings));
          self.say(self.t.saved, 'ok');
          return self.load();
        });
      },
      exportCsv: function () {
        var h = this.health, u = this.u, p = this.p, q = function (v) { v = v == null ? '' : String(v); return /[",;\n]/.test(v) ? '"' + v.replace(/"/g, '""') + '"' : v; };
        var L = [['UPS Insight ' + this.version, new Date().toISOString()], [], ['metric', 'value', 'source'],
          ['model', u.model, 'ups.model'], ['serial', u.serial, 'ups.serial'], ['firmware', u.firmware, 'ups.firmware'],
          ['charge %', u.charge, 'battery.charge'], ['runtime s', u.runtimeS, 'battery.runtime'], ['load W', u.loadW, 'ups.load × ups.realpower.nominal'],
          ['battery V', u.battV, 'battery.voltage'], ['state of health %', h.soh, 'est.'], ['usable capacity Wh', h.usableWh, 'est.'],
          ['pack Wh', h.packWh, 'profile'], ['internal resistance mOhm', h.ir, 'est.'], ['resistance change %', h.irDeltaPct, 'est.'],
          ['age months', h.ageMonths, h.ageSource], ['replace by', h.replaceBy ? new Date(h.replaceBy * 1000).toISOString().slice(0, 10) : '', 'est. (' + (h.replaceWhy || '') + ')'],
          ['charge cycles', h.cycles, 'logged'], ['chemistry', p.chemistry, 'profile'], ['reference', p.reference, 'profile'], [],
          ['test date', 'kind', 'by', 'duration s', 'charge start %', 'charge end %', 'IR mOhm', 'SoH %', 'used Wh', 'result', 'reason']];
        (this.allTests || this.state.tests || []).forEach(function (r) {
          L.push([new Date(r.t * 1000).toISOString(), r.kind, r.by, r.durationS, r.chargeStart, r.chargeEnd, r.ir, r.soh, r.usedWh, r.result, r.reason]);
        });
        var blob = new Blob(['﻿' + L.map(function (r) { return r.map(q).join(','); }).join('\r\n') + '\r\n'], { type: 'text/csv;charset=utf-8' });
        var a = document.createElement('a');
        a.href = URL.createObjectURL(blob);
        a.download = 'UPS-Insight-' + (u.model || 'ups').replace(/[^A-Za-z0-9]+/g, '_') + '-' + this.todayIso() + '.csv';
        document.body.appendChild(a); a.click(); document.body.removeChild(a);
        setTimeout(function () { URL.revokeObjectURL(a.href); }, 1000);
      },
      // The content fills the window below DSM's title bar (which must stay reachable).
      fit: function () {
        var el = this.$refs.root;
        if (!el || !el.parentElement) return;
        el.style.height = '0px';
        var anc = el.parentElement;
        while (anc && anc !== document.body && anc.clientHeight < 200) anc = anc.parentElement;
        if (!anc || anc === document.body) { el.style.height = ''; return; }
        this.fitAnchor = anc;
        var h = Math.floor(anc.getBoundingClientRect().bottom - el.getBoundingClientRect().top - (parseFloat(getComputedStyle(anc).borderBottomWidth) || 0));
        el.style.height = (h > 200 ? h : 600) + 'px';
      },
      // The bundle comes from the API (logs, debug log, state, settings, NUT, history files); the
      // browser adds what only it knows.
      diagnostic: function () {
        var self = this, headers = { 'X-Requested-With': 'XMLHttpRequest' };
        try { if (SYNO.SDS.Session.SynoToken) headers['X-SYNO-TOKEN'] = SYNO.SDS.Session.SynoToken; } catch (e) { /* dev harness */ }
        fetch(BASE + 'api.cgi?m=diag', { credentials: 'same-origin', headers: headers, cache: 'no-store' }).then(function (r) { return r.text(); }, function (e) { return 'download failed: ' + e; }).then(function (body) {
          var head = ['===== browser', 'UPS Insight ' + self.version + ' · ' + navigator.userAgent, 'vue ' + (window.Vue && window.Vue.version) + ' · language ' + dsmLang(),
            'window ' + window.innerWidth + '×' + window.innerHeight, '', '===== errors seen by the application', clientErrors.join('\n') || '(none)', ''].join('\n');
          self.download(body + '\n' + head, 'upsinsight-diagnostic-' + self.todayIso() + '.txt', 'text/plain');
        });
      }
    }
  };

  if (window.SYNO && typeof SYNO.namespace === 'function') SYNO.namespace(APP);
  var ns = window.SYNO.SDS.App.UPSInsight = window.SYNO.SDS.App.UPSInsight || {};
  ns.Instance = window.Vue.extend(Instance);
})();
