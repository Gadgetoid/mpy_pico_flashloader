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

# SDK header search paths, shared by stage1 (this module) and the stage2 blob.
# stage2/shim provides pico/version.h, which CMake would normally generate.
PICO_INC  = -Istage2/shim
PICO_INC += -I${PICO_SDK_DIR}/src/${CHIP}/pico_platform/include
PICO_INC += -I${PICO_SDK_DIR}/src/${CHIP}/hardware_regs/include
PICO_INC += -I${PICO_SDK_DIR}/src/${CHIP}/hardware_structs/include
PICO_INC += -I${PICO_SDK_DIR}/src/common/pico_base_headers/include
PICO_INC += -I${PICO_SDK_DIR}/src/rp2_common/pico_bootrom/include
PICO_INC += -I${PICO_SDK_DIR}/src/rp2_common/boot_bootrom_headers/include
PICO_INC += -I${PICO_SDK_DIR}/src/rp2_common/pico_flash/include
PICO_INC += -I${PICO_SDK_DIR}/src/rp2_common/hardware_base/include
PICO_INC += -I${PICO_SDK_DIR}/src/rp2_common/hardware_boot_lock/include
PICO_INC += -I${PICO_SDK_DIR}/src/rp2_common/hardware_flash/include
PICO_INC += -I${PICO_SDK_DIR}/src/rp2_common/hardware_sync/include
PICO_INC += -I${PICO_SDK_DIR}/src/rp2_common/hardware_sync_spin_lock/include
PICO_INC += -I${PICO_SDK_DIR}/src/rp2_common/hardware_xip_cache/include
PICO_INC += -I${PICO_SDK_DIR}/src/rp2_common/pico_platform_compiler/include
PICO_INC += -I${PICO_SDK_DIR}/src/rp2_common/pico_platform_sections/include
PICO_INC += -I${PICO_SDK_DIR}/src/rp2_common/pico_platform_panic/include

# stage1 also needs the shared copy-map header (lives under stage2/).
CFLAGS += ${PICO_INC} -Istage2

# Include to get the rules for compiling and linking the module
include $(MPY_DIR)/py/dynruntime.mk

# Override the arch flags chosen by dynruntime.mk with the exact CPU/profile
CFLAGS += ${CFLAGS_TARGET}

# Stage2 flashloader: a freestanding, position-independent RAM blob built with a
# bare arm-none-eabi-gcc (no SDK runtime/CMake), so it carries no fixed-address
# startup and can be relocated to wherever stage1 loads it.
STAGE2_DIR = build-${CHIP}/stage2
STAGE2_ELF = ${STAGE2_DIR}/flashloader_stage2.elf
STAGE2_BIN = ${STAGE2_DIR}/flashloader_stage2.bin
STAGE2_LD  = stage2/stage2.ld

STAGE2_CFLAGS  = -fpic -ffreestanding -nostdlib -Os -mthumb
STAGE2_CFLAGS += -ffunction-sections -fdata-sections -fno-exceptions
STAGE2_CFLAGS += -fvisibility=hidden -fomit-frame-pointer
STAGE2_CFLAGS += -fno-builtin -fno-tree-loop-distribute-patterns
STAGE2_CFLAGS += ${CFLAGS_TARGET} ${PICO_INC} -Istage2
ifeq (${CHIP}, rp2040)
STAGE2_CFLAGS += -DPICO_RP2040
else
STAGE2_CFLAGS += -DPICO_RP2350 -DPICO_PLATFORM=rp2350-arm-s
endif

${STAGE2_BIN}: stage2/main.c stage2/payload_map.h ${STAGE2_LD}
	mkdir -p ${STAGE2_DIR}
	arm-none-eabi-gcc ${STAGE2_CFLAGS} -T ${STAGE2_LD} -Wl,--gc-sections -Wl,-e,_start -o ${STAGE2_ELF} stage2/main.c
	arm-none-eabi-objcopy -O binary ${STAGE2_ELF} ${STAGE2_BIN}

# ld derives the _binary_payload_bin_* symbols (used in main.c) from the input
# filename, so the stage2 blob must be presented to ld as a file literally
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
