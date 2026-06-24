# Location of top-level MicroPython directory
MPY_DIR ?= ../micropython/
PICO_SDK_DIR = ${MPY_DIR}/lib/pico-sdk

# Name of module

# Source files (.c or .py)
SRC = main.c

# Target chip: RP2350 (default) or RP2040
CHIP ?= rp2350

CFLAGS = -Wno-discarded-qualifiers -DL_thumb1_case_uqi -DL_thumb1_case_shi -DL_thumb1_case_sqi -DL_udivsi3 -DL_dvmd_tls

ifeq (${CHIP}, rp2040)
	ARCH = armv6m
	CFLAGS += -DPICO_RP2040
	# Applied after the dynruntime include below
	CFLAGS_TARGET = -mcpu=cortex-m0plus -mthumb -march=armv6-m
else
	ARCH = armv7m
	CFLAGS += -DPICO_RP2350
	CFLAGS += -DPICO_PLATFORM=rp2350-arm-s
	CFLAGS += -Wno-unused-function
	CFLAGS += -D__ARM_ARCH_8M_MAIN__
	CFLAGS += -Wno-return-type
	# Applied after the dynruntime include below
	CFLAGS_TARGET = -mcpu=cortex-m33 -mthumb -march=armv8-m.main+fp+dsp
endif

SRC_O = build-${CHIP}/payload.o
MOD = bootstrap-${CHIP}

# Extend the inherited `clean` rule (dynruntime.mk) to also remove this chip's
# build dir, without redefining the rule itself. ($(MOD).mpy is already cleaned
# by dynruntime.mk via its own CLEAN_EXTRA.)
CLEAN_EXTRA += build-${CHIP}

CFLAGS += -I${PICO_SDK_DIR}/src/${CHIP}/pico_platform/include
CFLAGS += -I${PICO_SDK_DIR}/src/${CHIP}/hardware_regs/include
CFLAGS += -I${PICO_SDK_DIR}/src/${CHIP}/hardware_structs/include

CFLAGS += -I${PICO_SDK_DIR}/src/common/pico_base_headers/include

CFLAGS += -I${PICO_SDK_DIR}/src/rp2_common/pico_bootrom/include
CFLAGS += -I${PICO_SDK_DIR}/src/rp2_common/boot_bootrom_headers/include
CFLAGS += -I${PICO_SDK_DIR}/src/rp2_common/pico_flash/include
CFLAGS += -I${PICO_SDK_DIR}/src/rp2_common/hardware_base/include
CFLAGS += -I${PICO_SDK_DIR}/src/rp2_common/hardware_boot_lock/include
CFLAGS += -I${PICO_SDK_DIR}/src/rp2_common/hardware_flash/include
CFLAGS += -I${PICO_SDK_DIR}/src/rp2_common/hardware_sync/include
CFLAGS += -I${PICO_SDK_DIR}/src/rp2_common/hardware_sync_spin_lock/include
CFLAGS += -I${PICO_SDK_DIR}/src/rp2_common/hardware_xip_cache/include


CFLAGS += -I${PICO_SDK_DIR}/src/rp2_common/pico_platform_compiler/include
CFLAGS += -I${PICO_SDK_DIR}/src/rp2_common/pico_platform_sections/include
CFLAGS += -I${PICO_SDK_DIR}/src/rp2_common/pico_platform_panic/include

# Include to get the rules for compiling and linking the module
include $(MPY_DIR)/py/dynruntime.mk

# Override the arch flags chosen by dynruntime.mk with the exact CPU/profile
CFLAGS += ${CFLAGS_TARGET}

# Stage2 flashloader, built for the same chip via its own CMake project
STAGE2_DIR = build-${CHIP}/stage2
STAGE2_BIN = ${STAGE2_DIR}/flashloader_stage2.bin

${STAGE2_BIN}: stage2/main.c stage2/CMakeLists.txt
	cmake -S stage2 -B ${STAGE2_DIR} -DCHIP=${CHIP}
	cmake --build ${STAGE2_DIR}

# ld derives the _binary_payload_bin_* symbols (used in main.c) from the input
# filename, so the stage2 output must be presented to ld as a file literally
# named "payload.bin", with ld run from that directory.
build-${CHIP}/payload.o: ${STAGE2_BIN}
	cp ${STAGE2_BIN} build-${CHIP}/payload.bin
	cd build-${CHIP} && arm-none-eabi-ld -r -b binary -o payload.o payload.bin
	arm-none-eabi-objcopy --rename-section=.data=.text,noload,contents build-${CHIP}/payload.o

# Remove all per-chip build dirs and outputs, regardless of the current CHIP,
# plus the shared dynruntime build dir.
.PHONY: clean-all
clean-all:
	$(RM) -rf build build-rp2040 build-rp2350 bootstrap-rp2040.mpy bootstrap-rp2350.mpy
