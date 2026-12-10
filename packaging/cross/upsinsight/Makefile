PKG_NAME = upsinsight
PKG_VERS = 0.1.0
# 1: beta build (diagnostic file, debug log); 0: stable. Set by the top-level Makefile (CHANNEL).
UPSI_BETA = 1
PKG_EXT = tar.gz
PKG_DIST_NAME = $(PKG_NAME)-dsm-$(PKG_VERS).$(PKG_EXT)
PKG_DIR = $(PKG_NAME)-dsm-$(PKG_VERS)

DEPENDS =

HOMEPAGE = https://github.com/shadowmedicis/upsinsight-dsm
COMMENT  = UPS Insight: UPS battery health, safe battery tests and alerts for DSM, on top of DSM's own NUT server.
LICENSE  = MIT

# The sources are kept in src/ until they have a release archive of their own.
PRE_DOWNLOAD_TARGET = upsinsight_create_tarball
CHECKSUM_TARGET = nop

CONFIGURE_TARGET = nop
COMPILE_TARGET = upsinsight_compile
INSTALL_TARGET = upsinsight_install

include ../../mk/spksrc.cross-cc.mk

.PHONY: upsinsight_create_tarball
upsinsight_create_tarball:
	@$(MSG) Creating source tarball for $(PKG_NAME)
	@mkdir -p $(DISTRIB_DIR)
	@rm -rf /tmp/$(PKG_DIR) && \
	 cp -r $(CURDIR)/src /tmp/$(PKG_DIR) && \
	 (cd /tmp && tar czf $(DISTRIB_DIR)/$(PKG_DIST_NAME) $(PKG_DIR)) && \
	 rm -rf /tmp/$(PKG_DIR)

.PHONY: upsinsight_compile
upsinsight_compile:
	@$(RUN) $(MAKE) VERSION=$(PKG_VERS) BETA=$(UPSI_BETA)

.PHONY: upsinsight_install
upsinsight_install:
	@$(RUN) $(MAKE) install VERSION=$(PKG_VERS) BETA=$(UPSI_BETA) PREFIX=$(STAGING_INSTALL_PREFIX)
