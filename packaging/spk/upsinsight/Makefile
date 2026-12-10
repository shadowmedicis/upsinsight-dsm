SPK_NAME = upsinsight
SPK_VERS = 0.1.0
SPK_REV = 15
SPK_ICON = src/upsinsight.png

# Set by the top-level Makefile: 1 for a beta (Package Center shows it as beta, with the report link), empty for stable.
BETA = 1
REPORT_URL = https://github.com/shadowmedicis/upsinsight-dsm/issues

DEPENDS = cross/upsinsight

# DSM 7 desktop application (Vue based).
REQUIRED_MIN_DSM = 7.0
REQUIRED_MIN_SRM = 99.0

MAINTAINER = shadowmedicis
DISPLAY_NAME = UPS Insight
DESCRIPTION = UPS battery health inside DSM: live power path, State of Health and internal resistance estimates, safe battery tests that never drain the battery, power events history: outages, voltage sags and surges, frequency; replacement planning and alerts. Works alongside DSM\'s own UPS support and never changes it.
DESCRIPTION_FRE = Santé de la batterie de l\'onduleur dans DSM : chemin de l\'énergie en direct, estimation de l\'état de santé et de la résistance interne, tests de batterie sûrs qui ne la vident jamais, historique des événements secteur : coupures, creux de tension, surtensions, fréquence ; prévision du remplacement et alertes. Fonctionne à côté de la prise en charge UPS de DSM, sans jamais la modifier.
CHANGELOG = "First stable release: live power path, battery State of Health, internal resistance and replacement planning, safe battery tests governed by the remaining charge, a guided unplug test for UPSs that cannot test themselves, power events history kept 1 to 365 days (outages, voltage sags and surges, frequency), DSM notifications. Commands to the UPS through a one-time DSM Task Scheduler step. Works alongside DSM's own UPS support and never changes it."
HOMEPAGE = https://github.com/shadowmedicis/upsinsight-dsm
LICENSE = MIT

# The application and its web API run inside DSM. The monitoring is a systemd unit that DSM
# installs from conf/systemd (see src/conf/systemd).
SSS_SCRIPT = src/start-stop-status.sh

DSM_UI_DIR = ui
DSM_UI_CONFIG = src/ui/config
DSM_APP_NAME = SYNO.SDS.App.UPSInsight.Instance

SPK_COMMANDS = bin/upsi

include ../../mk/spksrc.spk.mk

# spksrc copies only the top level of CONF_DIR; the systemd unit lives in conf/systemd.
SYSTEMD_UNITS = $(wildcard src/conf/systemd/pkg-*)
.PHONY: systemd-units
# The root task runs the program only if it matches this fingerprint (engine/src/rootcmd.cpp):
# taken from the stripped binary that goes into package.tgz.
systemd-units: strip
	@mkdir -p $(DSM_CONF_DIR)/systemd
	@install -m 0644 $(SYSTEMD_UNITS) $(DSM_CONF_DIR)/systemd/
	@h=$$(sha256sum $(STAGING_DIR)/bin/upsi | cut -c1-64) && [ $${#h} -eq 64 ] && \
	 sed -i "s/^# upsi-sha256: .*/# upsi-sha256: $$h/" $(DSM_CONF_DIR)/systemd/pkg-upsinsight-monitor.service && \
	 $(MSG) "upsi fingerprint $$h"
conf: systemd-units

