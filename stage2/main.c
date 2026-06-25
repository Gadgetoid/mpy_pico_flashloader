// Stage2 flashloader: a freestanding, position-independent RAM blob.
//
// Stage1 m_malloc()s a region, copies this blob into it, and calls the entry
// point (_start, at offset 0) as a plain function with a pointer to the copy
// map and a scratch buffer. We run with interrupts masked and never return --
// the work finishes with a watchdog reboot.
//
// IMPORTANT: this translation unit must compile to a *relocation-free* image.
// That means NO mutable globals, NO static storage, and no .rodata that has to
// be addressed at runtime -- everything the code touches is either a literal
// constant (MMIO addresses, bootrom lookups) or passed in by pointer. The
// linker script (stage2.ld) ASSERTs that .got/.data/.bss are empty, so if this
// rule is ever broken the build fails instead of the device hard-faulting.

#include <stdint.h>
#include <stddef.h>

#include "pico/bootrom.h"
#include "hardware/regs/addressmap.h"   // XIP_BASE, XIP_NOCACHE_NOALLOC_BASE
#include "hardware/structs/watchdog.h"
#include "hardware/structs/psm.h"

#include "payload_map.h"

#define FLASH_SECTOR_SIZE      4096u
#define FLASH_SECTOR_ERASE_CMD 0x20u   // 20h: 4KB sector erase

// Entry trampoline, forced to offset 0 of the image by the linker script.
// 'naked' + a tail branch preserves r0/r1 (map, scratch) for flashloader_main.
__attribute__((naked, section(".start"), used))
void _start(void) {
    __asm volatile("b flashloader_main");
}

// Hold core 1 in reset so it cannot execute (possibly from flash via XIP) while
// we erase/program. We deliberately never release it: the watchdog reboot at
// the end resets the whole chip and brings core 1 back up cleanly. Without this,
// a live core 1 (e.g. a MicroPython _thread) would fault the instant we drop XIP.
static inline void park_core1(void) {
    hw_set_bits(&psm_hw->frce_off, PSM_FRCE_OFF_PROC1_BITS);
    // psm_hw is volatile, so this read-back is preserved; it confirms the reset
    // has taken effect before we touch flash.
    while (!(psm_hw->frce_off & PSM_FRCE_OFF_PROC1_BITS)) {
    }
}

// Reboot the chip via the watchdog (matches the SDK's watchdog_reboot(0,0,0)).
// All register addresses are compile-time constants, so this stays PIC-safe.
static inline void reboot_now(void) {
#ifndef PICO_RP2040
    // RP2350 only: undo park_core1() first. The RP2350 watchdog reset does NOT
    // clear the PROC1 force-off, so without this core 1 stays held off after the
    // reboot and the firmware fails to come back up. (The bootrom rom_reboot()
    // HardFaults from this context, so it's not an option.) Not needed on RP2040,
    // whose watchdog reset clears the park; kept RP2350-only so RP2040 stays on
    // its already-validated reboot path.
    hw_clear_bits(&psm_hw->frce_off, PSM_FRCE_OFF_PROC1_BITS);
#endif

    watchdog_hw->scratch[4] = 0;
    hw_clear_bits(&watchdog_hw->ctrl, WATCHDOG_CTRL_ENABLE_BITS);
    // Reset everything apart from ROSC and XOSC
    hw_set_bits(&psm_hw->wdsel, PSM_WDSEL_BITS & ~(PSM_WDSEL_ROSC_BITS | PSM_WDSEL_XOSC_BITS));

    uint32_t dbg_bits = WATCHDOG_CTRL_PAUSE_DBG0_BITS |
                        WATCHDOG_CTRL_PAUSE_DBG1_BITS |
                        WATCHDOG_CTRL_PAUSE_JTAG_BITS;
    hw_clear_bits(&watchdog_hw->ctrl, dbg_bits);
    hw_set_bits(&watchdog_hw->ctrl, WATCHDOG_CTRL_TRIGGER_BITS);
}

// Validate every slot before we erase anything. The bootrom flash erase/program
// require sector-aligned addresses and sector-multiple lengths; a misaligned map
// would otherwise corrupt the wrong sectors part-way through. Returns non-zero if
// the whole map is safe to apply.
static inline int map_is_valid(const payload_map_t *map, uint32_t count) {
    const uint32_t mask = FLASH_SECTOR_SIZE - 1u;
    for (uint32_t s = 0; s < count; s++) {
        uint32_t dst = map->slots[s].dst;
        uint32_t len = map->slots[s].length;
        if (len == 0u) return 0;          // nothing to copy / probably a mistake
        if (dst & mask) return 0;         // destination not sector-aligned
        if (!(map->slots[s].flags & PAYLOAD_SLOT_SRC_RAM)) {
            // Flash source: must be sector-aligned and a whole number of sectors,
            // since we read it a full sector at a time over XIP.
            if (map->slots[s].src & mask) return 0;
            if (len & mask) return 0;
        }
        // RAM source: src may be any address and length any size; the final
        // partial sector is 0xFF-padded when assembled below.
    }
    return 1;
}

// Copy each requested region, one flash sector at a time. For every sector we
// re-enable a readable XIP mapping to source the data, then drop into serial
// command mode to erase+program the destination.
//
// scratch must point at >= FLASH_SECTOR_SIZE bytes of RAM (supplied by stage1).
__attribute__((noreturn, used))
void flashloader_main(const payload_map_t *map, uint8_t *scratch) {
    __asm volatile("cpsid i" ::: "memory");   // mask interrupts before touching flash
    park_core1();                             // and stop the other core before dropping XIP

    uint32_t count = map->count;
    if (count > PAYLOAD_MAP_MAX_SLOTS) {
        count = PAYLOAD_MAP_MAX_SLOTS;
    }

    // Fail safe: if the map is malformed, reboot WITHOUT erasing anything, so a
    // bad request leaves flash untouched rather than half-written.
    if (!map_is_valid(map, count)) {
        reboot_now();
        for (;;) { }
    }

    for (uint32_t s = 0; s < count; s++) {
        uint32_t src = map->slots[s].src;
        uint32_t dst = map->slots[s].dst;
        uint32_t len = map->slots[s].length;
        uint32_t flags = map->slots[s].flags;

        for (uint32_t off = 0; off < len; off += FLASH_SECTOR_SIZE) {
            // Assemble one sector of source data in scratch.
            if (flags & PAYLOAD_SLOT_SRC_RAM) {
                // RAM source: a plain memory read (SRAM is uncached on both
                // chips, so none of the XIP-cache problems below apply). Copy up
                // to a sector and 0xFF-pad the final partial sector. 'volatile'
                // also stops the compiler emitting a memcpy() libcall.
                const volatile uint8_t *r = (const volatile uint8_t *)(uintptr_t)(src + off);
                uint32_t remain = len - off;
                for (uint32_t i = 0; i < FLASH_SECTOR_SIZE; i++) {
                    scratch[i] = (i < remain) ? r[i] : 0xFFu;
                }
            } else {
                // Flash source: read a full sector through the *non-cached* XIP
                // alias. stage1 jumps to us from a live MicroPython with a hot
                // XIP cache; reading the normal cached window let a stale line
                // aliased to the source shadow the first word (observed on
                // RP2040). The non-cached alias bypasses the cache entirely.
                rom_flash_enter_cmd_xip();
                __asm volatile ("dsb" ::: "memory");   // let the SSI/QMI reconfig settle
                uintptr_t nocache = (uintptr_t)(src - XIP_BASE + XIP_NOCACHE_NOALLOC_BASE + off);
                const volatile uint8_t *p = (const volatile uint8_t *)nocache;
                // The first XIP transaction after (re)entering cmd-XIP returns
                // stale data from a prior access (seen returning byte[0] of
                // 0x10000000). Discard a few priming reads before copying.
                for (uint32_t w = 0; w < 8; w++) {
                    (void)p[w];
                }
                __asm volatile ("dsb" ::: "memory");
                for (uint32_t i = 0; i < FLASH_SECTOR_SIZE; i++) {
                    scratch[i] = p[i];
                }
            }

            // Put the QSPI into serial command mode and rewrite the sector.
            rom_connect_internal_flash();
            rom_flash_exit_xip();
            rom_flash_range_erase(dst + off, FLASH_SECTOR_SIZE, FLASH_SECTOR_SIZE, FLASH_SECTOR_ERASE_CMD);
            rom_flash_flush_cache();
            rom_flash_range_program(dst + off, scratch, FLASH_SECTOR_SIZE);
            rom_flash_flush_cache();
        }
    }

    reboot_now();
    for (;;) { }
}
