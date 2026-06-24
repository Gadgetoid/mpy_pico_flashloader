# Location of top-level MicroPython directory
MPY_DIR ?= ../micropython/
PICO_SDK_DIR = ${MPY_DIR}/lib/pico-sdk

# Name of module
MOD = bootstrap

# Source files (.c or .py)
SRC = main.c

SRC_O = build/payload.o

# Architecture to build for (x86, x64, armv7m, xtensa, xtensawin, rv32imc)
ARCH = armv7m

CFLAGS = -Wno-discarded-qualifiers -DL_thumb1_case_uqi -DL_thumb1_case_shi -DL_thumb1_case_sqi -DL_udivsi3 -DL_dvmd_tls
#CFLAGS += -DNO_PICO_PLATFORM
CFLAGS += -DPICO_RP2350
CFLAGS += -DPICO_PLATFORM=rp2350
CFLAGS += -Wno-unused-function
CFLAGS += -D__ARM_ARCH_8M_MAIN__
CFLAGS += -Wno-return-type

# For Pico pico_mem_ops
#CFLAGS += -I${PICO_SDK_DIR}/src/host/pico_runtime/include
#CFLAGS += -I${PICO_SDK_DIR}/src/rp2_common/pico_runtime_init/include

CFLAGS += -I${PICO_SDK_DIR}/src/rp2350/pico_platform/include
CFLAGS += -I${PICO_SDK_DIR}/src/rp2350/hardware_regs/include
CFLAGS += -I${PICO_SDK_DIR}/src/rp2350/hardware_structs/include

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

CFLAGS += -mcpu=cortex-m33 -mthumb -march=armv8-m.main+fp+dsp

build/payload.o:
	arm-none-eabi-ld -r -b binary -o build/payload.o payload.bin 
	arm-none-eabi-objcopy --rename-section=.data=.text,noload,contents build/payload.o
