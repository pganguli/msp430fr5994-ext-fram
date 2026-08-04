# ext_FRAM tester -- build and flash from the command line, without CCS.
#
# TARGETS
#   make              build -> build/msp430fr5994.out
#   make flash        build + program the LaunchPad over eZ-FET
#   make hex          build + emit Intel HEX (for UniFlash)
#   make monitor      open the backchannel UART console (Ctrl-A then X to quit)
#   make clean        remove the build directory
#   make size         section sizes of the built image
#
# WHY THIS EXISTS
#   CCS 20 is Theia/Electron and no longer ships the old Eclipse headless
#   builder (-application com.ti.ccstudio.apps.projectBuild), so there is no
#   supported way to build the .ccsproject from a shell. This drives the TI
#   compiler directly instead. The GUI still works and produces the same image;
#   it just puts it in Debug/ rather than build/.
#
#   The flags below are not invented -- they are the ones recorded in
#   .cproject for the Debug configuration. If you change build settings in the
#   CCS GUI, they will NOT follow here automatically.
#
# VARIABLES  (override on the command line, e.g. `make CHIP=CHIP_116QSN`)
#
#   CHIP      which F-RAM is attached. Overrides the #define in main.c, so the
#             source does not have to be edited to switch parts:
#               CHIP_104Q    CY15B104Q    4-Mbit, 512K x 8
#               CHIP_108QI   CY15B108QI   8-Mbit, 1024K x 8   <- Excelon-LP click
#               CHIP_116QSN  CY15B116QSN 16-Mbit, 2048K x 8
#             Leave empty to use whatever main.c selects on its own.
#
#   CCS       CCS install root.        CGT  compiler root.
#             Both are auto-discovered, newest first; override if you have
#             several installs and want a specific one.
#   PORT      backchannel UART device. Auto-detected; set it to force one.

CHIP ?= CHIP_108QI

# Discovered rather than hard-coded, so a CCS upgrade does not silently leave
# this pointing at a version that is no longer installed. Same approach as
# ../NodPA/msp430/Makefile.
CCS ?= $(lastword $(sort $(wildcard $(HOME)/ti/ccs*/ccs)))
CGT ?= $(lastword $(sort $(wildcard $(CCS)/tools/compiler/ti-cgt-msp430_*)))

ifeq ($(CCS),)
  $(error No CCS found under $(HOME)/ti/ccs*/ccs. Set CCS explicitly.)
endif
ifeq ($(CGT),)
  $(error No ti-cgt-msp430_* compiler found under $(CCS). Set CGT explicitly.)
endif

CL430  = $(CGT)/bin/cl430
HEX430 = $(CGT)/bin/hex430
DSLITE = $(CCS)/ccs_base/DebugServer/bin/DSLite

# The artifact is named after the CCS PROJECT (.project says msp430fr5994),
# not after this directory. Kept identical so the GUI and the CLI agree.
PROJ   = msp430fr5994
BUILD  = build
OUT    = $(BUILD)/$(PROJ).out
MAP    = $(BUILD)/$(PROJ).map

CCXML  = targetConfigs/MSP430FR5994.ccxml
LNKCMD = lnk_msp430fr5994.cmd

SRCS = main.c
OBJS = $(BUILD)/main.obj

# The LaunchPad enumerates TWO CDC ports. The console is the SECOND (-if02);
# -if00 is the debug channel and stays silent, which looks exactly like broken
# firmware if you pick it.
PORT ?= $(firstword $(wildcard /dev/serial/by-id/usb-Texas_Instruments_MSP_Tools_Driver_*-if02))
BAUD  = 115200

# From .cproject, Debug configuration. --silicon_errata are the CPU21/22/40
# workarounds CCS enables for this part; dropping them silently miscompiles
# some code sequences rather than failing to build.
CFLAGS = \
  --silicon_version=mspx \
  --abi=eabi \
  --data_model=restricted \
  --use_hw_mpy=F5 \
  --silicon_errata=CPU21 \
  --silicon_errata=CPU22 \
  --silicon_errata=CPU40 \
  -g \
  --diag_wrap=off \
  --display_error_number \
  --include_path=$(CGT)/include \
  --include_path=$(CCS)/ccs_base/msp430/include \
  --define=__MSP430FR5994__
ifneq ($(CHIP),)
CFLAGS += --define=$(CHIP)
endif

# --rom_model is REQUIRED and is the one flag that is not in .cproject (CCS
# passes it implicitly). Without it the linker never pulls the C startup out of
# the runtime library: it emits only "warning: no suitable entry-point found;
# setting to 0", still writes an .out, and the board sits dead at reset because
# the reset vector points at address 0. A warning, not an error -- so it is
# very easy to flash a brick and blame the wiring.
#
# The second search_path is for msp430fr5994.cmd, the device memory map that
# lnk_msp430fr5994.cmd pulls in with `-l` at its very last line.
LDFLAGS = \
  --rom_model \
  --use_hw_mpy=F5 \
  --cinit_hold_wdt=on \
  --priority \
  --stack_size=160 \
  --heap_size=160 \
  --search_path=$(CGT)/lib \
  --search_path=$(CCS)/ccs_base/msp430/include

# No phony `build` target: it would collide with the build/ directory of the
# same name and make drops the rule as circular.
.PHONY: all flash hex monitor clean size

all: $(OUT)

# CHIP reaches main.c as a -D. The file only picks a default when nothing is
# defined yet, so the command line wins without editing the source.
$(BUILD)/main.obj: main.c
	@mkdir -p $(BUILD)
	$(CL430) $(CFLAGS) --compile_only --output_file=$@ main.c

$(OUT): $(OBJS) $(LNKCMD)
	$(CL430) $(CFLAGS) --run_linker --output_file=$(OUT) --map_file=$(MAP) \
	    $(LDFLAGS) $(OBJS) $(LNKCMD) --library=libc.a

flash: $(OUT)
	$(DSLITE) flash --config=$(CCXML) $(OUT)

# Intel HEX, for UniFlash or any programmer that will not take an .out.
hex: $(BUILD)/$(PROJ).hex
$(BUILD)/$(PROJ).hex: $(OUT)
	$(HEX430) --intel --romwidth=8 --memwidth=8 --fill=0xFF -o $@ $(OUT)

monitor:
	@test -n "$(PORT)" || { echo "no LaunchPad serial port found; is it plugged in?"; exit 1; }
	@echo "--- $(PORT) @$(BAUD), Ctrl-A then X to quit ---"
	picocom -b $(BAUD) $(PORT)

size: $(OUT)
	$(CGT)/bin/ofd430 --dwarf_display=off -x $(OUT) | \
	    grep -E "<name>|<size>" | head -40

clean:
	rm -rf $(BUILD)
