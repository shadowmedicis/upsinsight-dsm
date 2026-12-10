# UPS Insight for DSM — developer entry points (everything runs in Docker).
#   make test    build the engine natively (dev image) and run the tests against the simulated UPS
#   make dev     UI harness with the simulated UPS and demo history: http://localhost:8765/
#   make shots   screenshots of every screen (English and French) in build/screenshots
#   make sync    copy the package into the spksrc tree (spksrc/cross + spksrc/spk)
#   make spk     build the SPK with the SynoCommunity toolchain (ARCH=x64-7.1 by default)
#   make release build the SPK for every CPU family (ARCHS)
#   make clean
# CHANNEL=stable: no diagnostic file and no debug log; CHANNEL=beta: both, and Package Center shows "beta".
VERSION  ?= 1.0.0
REV      ?= 1
CHANNEL  ?= stable
ARCH     ?= x64-7.1
ARCHS    ?= x64-7.1 aarch64-7.1 armv7-7.1 evansport-7.1
BETA     := $(if $(filter beta,$(CHANNEL)),1,0)
ROOT     := $(CURDIR)
DEV_IMG  := upsi-dsm-dev
UI_IMG   := upsi-dsm-uitest
CROSS    := build/spksrc/cross/upsinsight
SPK      := build/spksrc/spk/upsinsight

dev-image:
	docker build -q -t $(DEV_IMG) -f docker/dev.Dockerfile docker

ui-image: dev-image
	docker build -q -t $(UI_IMG) -f docker/uitest.Dockerfile docker

test: dev-image
	docker run --rm -v "$(ROOT)":/src -w /src/engine $(DEV_IMG) \
	  sh -c 'make -j8 BUILD=/tmp/b DEV=1 && make -j8 BUILD=/tmp/s DEV=1 BETA=0 && python3 tests/run_tests.py /tmp/b/upsi /tmp/s/upsi'

dev: dev-image
	docker run --rm -it -p 8765:8765 -v "$(ROOT)":/src -w /src $(DEV_IMG) \
	  sh -c 'make -s -C engine BUILD=/tmp/b DEV=1 -j8 && python3 tools/dev_server.py /tmp/b/upsi 8765'

shots: ui-image
	docker run --rm -v "$(ROOT)":/src $(UI_IMG) sh tools/screenshots.sh

sync:
	rm -rf $(CROSS) $(SPK)
	mkdir -p $(CROSS)/src/engine $(CROSS)/src/ui $(SPK)
	cp packaging/cross/upsinsight/Makefile packaging/cross/upsinsight/PLIST $(CROSS)/
	cp packaging/dist/Makefile LICENSE $(CROSS)/src/
	cp -R engine/Makefile engine/src $(CROSS)/src/engine/
	cp ui/src/upsinsight.js ui/src/style.css $(CROSS)/src/ui/
	cp -R ui/texts ui/images $(CROSS)/src/ui/
	cp -R packaging/spk/upsinsight/. $(SPK)/
	sed -i.bak -e 's/^PKG_VERS = .*/PKG_VERS = $(VERSION)/' -e 's/^UPSI_BETA = .*/UPSI_BETA = $(BETA)/' $(CROSS)/Makefile
	sed -i.bak -e 's/^SPK_VERS = .*/SPK_VERS = $(VERSION)/' -e 's/^SPK_REV = .*/SPK_REV = $(REV)/' \
	  -e 's/^BETA = .*/BETA = $(if $(filter 1,$(BETA)),1,)/' $(SPK)/Makefile
	rm -f $(CROSS)/Makefile.bak $(SPK)/Makefile.bak
	find build/spksrc -name .DS_Store -delete

spk: sync
	tools/build_spk.sh $(ARCH)

release: sync
	for a in $(ARCHS); do tools/build_spk.sh $$a || exit 1; done

clean:
	rm -rf build/spk build/spksrc build/screenshots

.PHONY: release dev-image ui-image test dev shots sync spk clean
