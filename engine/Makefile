# Engine build. Native by default; cross-compiles when CXX/CXXFLAGS/LDFLAGS come from spksrc.
CXX      ?= g++
BUILD    ?= build
VERSION  ?= 0.1.0
# BETA=1: diagnostic file and detailed debug log (beta packages, development); BETA=0: stable
BETA     ?= 1
CXXFLAGS ?= -O2
CXXFLAGS += -std=c++17 -Wall -Wextra -Wno-psabi -Isrc -DUPSI_PACKAGE_VERSION=\"$(VERSION)\" -DUPSI_BETA=$(BETA)
# DEV=1 adds the hooks of the development harness (never set for the package)
ifeq ($(DEV),1)
CXXFLAGS += -DUPSI_DEV
endif
LDFLAGS  += -static-libstdc++ -static-libgcc

SRC = src/main.cpp src/util.cpp src/settings.cpp src/nut.cpp src/model.cpp src/daemon.cpp src/cgi.cpp src/dump.cpp src/history.cpp src/rootcmd.cpp
OBJ = $(SRC:%.cpp=$(BUILD)/%.o)

all: $(BUILD)/upsi

$(BUILD)/upsi: $(OBJ)
	$(CXX) $(CXXFLAGS) -o $@ $(OBJ) $(LDFLAGS)

$(BUILD)/src/%.o: src/%.cpp $(wildcard src/*.h)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -rf $(BUILD)

.PHONY: all clean
