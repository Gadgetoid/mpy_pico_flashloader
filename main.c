// Stage1: a MicroPython native module exposing flash(slots), which hands control
// to the stage2 flashloader.
//
// flash() loads the embedded, position-independent stage2 blob into a RAM region
// requested from MicroPython, then jumps into it. stage2 performs the flash
// copies described by the slot map and reboots the chip, so flash() does not
// return under normal operation.

#include <stdint.h>
#include <stddef.h>

#include "py/dynruntime.h"

#include "stage2/payload_map.h"

#define FLASH_SECTOR_SIZE 4096u

// The stage2 flashloader blob, embedded by the build (see Makefile). It is a
// freestanding, position-independent image: copy it anywhere and enter offset 0.
extern uint8_t _binary_payload_bin_start[];
extern uint8_t _binary_payload_bin_end[];

// Load the PIC stage2 blob into a freshly allocated RAM region and jump into it
// with the given map. Does not return: stage2 reboots the chip when done.
static void run_stage2(const payload_map_t *map) {
    size_t blob_size = (size_t)(_binary_payload_bin_end - _binary_payload_bin_start);

    // The region holds the relocatable stage2 code, followed by a one-sector
    // scratch buffer stage2 uses to read-modify-write flash.
    size_t code_size = (blob_size + 3u) & ~(size_t)3u;   // word-align the scratch
    size_t region_size = code_size + FLASH_SECTOR_SIZE;

    // Ask MicroPython for the RAM. Use the non-raising allocator and bail early
    // (no copy, no jump) if it fails, rather than faulting partway through.
    uint8_t *region = m_realloc_maybe(NULL, region_size, false);
    if (region == NULL) {
        mp_raise_msg(&mp_type_RuntimeError, "stage2: could not allocate RAM");
    }

    // Copy the stage2 blob into the region.
    for (size_t i = 0; i < blob_size; i++) {
        region[i] = _binary_payload_bin_start[i];
    }
    uint8_t *scratch = region + code_size;

    // Ensure the instructions just written to RAM are visible to the core, then
    // mask interrupts before handing over (stage2 masks again itself).
    __asm volatile ("dsb \n isb" ::: "memory");
    __asm volatile ("cpsid i" ::: "memory");

    // Enter stage2 at offset 0 (_start). The THUMB bit must be set on the
    // function pointer. Under normal operation this does not return.
    void (*entry)(const payload_map_t *, uint8_t *) =
        (void (*)(const payload_map_t *, uint8_t *))((uintptr_t)region | 1u);
    entry(map, scratch);
}

// flash(slots): slots is a list/tuple of (src, dst, length) 3-tuples.
//   src    - XIP flash address to read from (e.g. 0x101e0000)
//   dst    - flash offset to write to        (e.g. 0x001f0000)
//   length - bytes, a multiple of the 4096-byte sector size
// Builds the copy map and hands over to stage2, which reboots the chip; this
// does not return. An empty list is a valid non-destructive smoke test (the
// blob is loaded and entered, core 1 is parked, then it reboots without copying).
static mp_obj_t flash(mp_obj_t slots_obj) {
    size_t n_slots;
    mp_obj_t *slots;
    mp_obj_get_array(slots_obj, &n_slots, &slots);

    if (n_slots > PAYLOAD_MAP_MAX_SLOTS) {
        mp_raise_ValueError("too many slots");
    }

    payload_map_t map;
    map.count = (uint32_t)n_slots;
    for (size_t i = 0; i < n_slots; i++) {
        size_t triplet_n;
        mp_obj_t *triplet;
        mp_obj_get_array(slots[i], &triplet_n, &triplet);
        if (triplet_n != 3) {
            mp_raise_ValueError("each slot must be (src, dst, length)");
        }
        uint32_t src = (uint32_t)mp_obj_get_int(triplet[0]);
        uint32_t dst = (uint32_t)mp_obj_get_int(triplet[1]);
        uint32_t len = (uint32_t)mp_obj_get_int(triplet[2]);
        // Validate here for a friendly error; stage2 also fail-safes on a bad map.
        if (len == 0 || ((src | dst | len) & (FLASH_SECTOR_SIZE - 1u))) {
            mp_raise_ValueError("src, dst and non-zero length must be 4096-aligned");
        }
        map.slots[i].src = src;
        map.slots[i].dst = dst;
        map.slots[i].length = len;
        map.slots[i].flags = 0;   // flash (XIP) source
    }

    run_stage2(&map);

    return mp_const_none;   // not reached; stage2 reboots
}
static MP_DEFINE_CONST_FUN_OBJ_1(flash_obj, flash);

// flash_ram(dst, data): program the raw bytes of `data` (any buffer: bytes,
// bytearray, memoryview) straight from RAM to flash offset `dst`, then reboot.
//   dst  - flash offset, sector-aligned (e.g. 0x001f0000)
//   data - source bytes, any length (the final flash sector is 0xFF-padded)
// Reading from RAM avoids the XIP entirely, so this is simpler/faster than the
// flash-sourced flash(); payload size is bounded by free GC heap, so it's for
// small images. Hands over to stage2 and does not return.
static mp_obj_t flash_ram(mp_obj_t dst_obj, mp_obj_t data_obj) {
    uint32_t dst = (uint32_t)mp_obj_get_int(dst_obj);

    mp_buffer_info_t bufinfo;
    mp_get_buffer_raise(data_obj, &bufinfo, MP_BUFFER_READ);

    if (bufinfo.len == 0 || (dst & (FLASH_SECTOR_SIZE - 1u))) {
        mp_raise_ValueError("dst must be 4096-aligned and data non-empty");
    }

    payload_map_t map;
    map.count = 1;
    map.slots[0].src = (uint32_t)(uintptr_t)bufinfo.buf;   // RAM address of the bytes
    map.slots[0].dst = dst;
    map.slots[0].length = (uint32_t)bufinfo.len;
    map.slots[0].flags = PAYLOAD_SLOT_SRC_RAM;

    run_stage2(&map);

    return mp_const_none;   // not reached; stage2 reboots
}
static MP_DEFINE_CONST_FUN_OBJ_2(flash_ram_obj, flash_ram);

// This is the entry point and is called when the module is imported.
mp_obj_t mpy_init(mp_obj_fun_bc_t *self, size_t n_args, size_t n_kw, mp_obj_t *args) {
    MP_DYNRUNTIME_INIT_ENTRY

    mp_store_global(MP_QSTR_flash, MP_OBJ_FROM_PTR(&flash_obj));
    mp_store_global(MP_QSTR_flash_ram, MP_OBJ_FROM_PTR(&flash_ram_obj));

    MP_DYNRUNTIME_INIT_EXIT
}
