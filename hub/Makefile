# Host build (gcc/clang) for development and tests:   make test
# QNX build: set CC to qcc with your target, e.g.
#   make CC="qcc -Vgcc_ntoaarch64le"      (Raspberry Pi 4, 64-bit)
#   make CC="qcc -Vgcc_ntox86_64"         (QEMU on a PC)
CC ?= gcc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra -Wpedantic -Iinclude -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE
BUILD ?= build

CORE := $(BUILD)/sha256.o $(BUILD)/band_packet.o $(BUILD)/wear_detector.o $(BUILD)/qb1.o

PROC := $(BUILD)/wear_detector.o $(BUILD)/qb_time.o $(BUILD)/qb_msg.o $(BUILD)/qb_log.o $(BUILD)/qb_util.o \
        $(BUILD)/alarm_core.o $(BUILD)/analyzer_core.o $(BUILD)/linebuf.o $(BUILD)/input_core.o \
        $(BUILD)/qb1.o $(BUILD)/sha256.o $(BUILD)/band_packet.o $(BUILD)/http_core.o $(BUILD)/qb_status.o $(BUILD)/display_core.o
# IPC backend: posix (default, also builds on QNX) or qnx (native message passing, QNX only)
IPC ?= posix
IPCOBJ := $(BUILD)/ipc_$(IPC).o
APPS := alarm analyzer input super http display
LIBS ?=
SCREENLIBS ?=

all: $(BUILD)/replay $(BUILD)/test_core apps

apps: $(addprefix $(BUILD)/qb_,$(APPS)) $(BUILD)/qbctl $(BUILD)/qb_latency

$(BUILD)/qb_%: apps/qb_%.c $(PROC) $(IPCOBJ) | $(BUILD)
	$(CC) $(CFLAGS) $< $(PROC) $(IPCOBJ) $(LIBS) $(SCREENLIBS) -o $@

$(BUILD)/qbctl: apps/qbctl.c $(PROC) $(IPCOBJ) | $(BUILD)
	$(CC) $(CFLAGS) $< $(PROC) $(IPCOBJ) $(LIBS) -o $@

TESTS := alarm_core analyzer_core input_core log ipc http_core display_core
$(BUILD)/test_%: tests/test_%.c $(PROC) $(IPCOBJ) | $(BUILD)
	$(CC) $(CFLAGS) $< $(PROC) $(IPCOBJ) $(LIBS) -o $@

$(BUILD)/%.o: src/%.c | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/replay: tools/replay.c $(CORE) | $(BUILD)
	$(CC) $(CFLAGS) $< $(CORE) -o $@

$(BUILD)/test_core: tests/test_core.c $(CORE) | $(BUILD)
	$(CC) $(CFLAGS) $< $(CORE) -o $@

$(BUILD):
	mkdir -p $(BUILD)

test: $(BUILD)/test_core $(addprefix $(BUILD)/test_,$(TESTS))
	$(BUILD)/test_core
	@for t in $(TESTS); do $(BUILD)/test_$$t || exit 1; done

# Cross builds. Run these from a shell where the QNX SDP environment is set up
# (source ~/qnx800/qnxsdp-env.sh on Linux, qnxsdp-env.bat on Windows).
QNXFLAGS := -std=gnu11 -O2 -Wall -Wextra -Iinclude
pi:
	$(MAKE) apps CC="qcc -Vgcc_ntoaarch64le" CFLAGS="$(QNXFLAGS) -DQB_HAVE_SCREEN" LIBS="-lsocket" SCREENLIBS="-lscreen" BUILD=build-pi
pi-native-ipc:
	$(MAKE) apps CC="qcc -Vgcc_ntoaarch64le" CFLAGS="$(QNXFLAGS) -DQB_IPC_QNX" LIBS="-lsocket" IPC=qnx BUILD=build-pi-native
qemu:
	$(MAKE) apps CC="qcc -Vgcc_ntox86_64" CFLAGS="$(QNXFLAGS) -DQB_HAVE_SCREEN" LIBS="-lsocket" SCREENLIBS="-lscreen" BUILD=build-qemu

e2e: apps
	sh tests/e2e.sh $(BUILD)

clean:
	rm -rf build build-pi build-pi-native build-qemu

.PHONY: all apps test e2e pi pi-native-ipc qemu clean
