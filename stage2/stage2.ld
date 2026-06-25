/* Linker script for the stage2 freestanding PIC blob.
 *
 * Linked at address 0 and emitted as a flat binary. _start is forced to offset
 * 0 so stage1 can enter the blob (after relocating it to an m_malloc'd region)
 * by jumping straight to its base address.
 *
 * The ASSERTs enforce the invariant that makes "copy anywhere and jump" safe:
 * the image contains no relocations. If a global, static, or address-taken
 * constant ever sneaks in, .got/.data/.bss become non-empty and the build
 * fails here -- far better than a hard fault on a device in the field.
 */

ENTRY(_start)

SECTIONS
{
    . = 0;

    .text : {
        KEEP(*(.start))            /* entry trampoline, must be first */
        *(.text*)
        *(.glue_7) *(.glue_7t)
        *(.rodata*)
    }

    .got  : { *(.got*) }
    .data : { *(.data*) *(.sdata*) }
    .bss  : { *(.bss*) *(.sbss*) *(COMMON) }

    ASSERT(SIZEOF(.got)  == 0, "stage2 is not relocation-free: .got is non-empty (an address-taken global/const crept in)")
    ASSERT(SIZEOF(.data) == 0, "stage2 is not relocation-free: .data is non-empty (a mutable initialised global crept in)")
    ASSERT(SIZEOF(.bss)  == 0, "stage2 is not relocation-free: .bss is non-empty (a zero-initialised global crept in)")

    /DISCARD/ : {
        *(.ARM.exidx*) *(.ARM.extab*)
        *(.comment) *(.note*) *(.debug*)
    }
}
