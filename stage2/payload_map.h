// Shared description of the copy operations stage1 hands to stage2.
//
// This header is included by BOTH stage1 (the .mpy native module) and stage2
// (the freestanding PIC blob), so it must stay dependency-free: plain integers,
// a fixed-size array, and no pointers that would need relocating.

#ifndef PAYLOAD_MAP_H
#define PAYLOAD_MAP_H

#include <stdint.h>

// Hard limit on the number of copy operations stage1 may request.
#define PAYLOAD_MAP_MAX_SLOTS 8

// Slot flag bits.
#define PAYLOAD_SLOT_SRC_RAM 0x1u   // src is a RAM address, not an XIP flash address

typedef struct {
    uint32_t src;     // flash source: XIP address (e.g. 0x10xxxxxx)
                      // RAM source (PAYLOAD_SLOT_SRC_RAM): RAM address (e.g. 0x2000xxxx)
    uint32_t dst;     // flash *offset* to write to (e.g. 0x00xxxxxx), sector-aligned
    uint32_t length;  // bytes. flash src: multiple of the sector size.
                      // RAM src: any length; the final sector is 0xFF-padded.
    uint32_t flags;   // PAYLOAD_SLOT_* bits
} payload_slot_t;

typedef struct {
    uint32_t count;                              // number of valid slots
    payload_slot_t slots[PAYLOAD_MAP_MAX_SLOTS];
} payload_map_t;

#endif // PAYLOAD_MAP_H
