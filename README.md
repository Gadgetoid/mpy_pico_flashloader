# .mpy FlashLoader for MicroPython on the Pico

A MicroPython native module (Dynamic Native Module / `.mpy`) that lets a running
MicroPython instance on an RP2040 or RP2350 reflash arbitrary regions of its own
flash — including the boot region at offset `0` — and then reboot into whatever
it just wrote.

It exists to act as a first stage that hands off to a larger payload/bootloader,
e.g. to upgrade an in-field MicroPython install to a C/C++ firmware, drive OTA
updates, or shuffle staged update files into their final flash locations.

> [!WARNING]
> This is a power tool that overwrites flash and reboots. Used against offset `0`
> it **destroys the running MicroPython firmware**. Always have a recovery path
> ready (BOOTSEL + drag a MicroPython `.uf2`, or SWD). Test on a sacrificial board
> first. See [Caveats](#caveats).

## How it works

Two stages:

* **stage1** (`main.c`) is the `.mpy` native module. It's compiled position
  independent and executes from MicroPython's RAM heap. It exposes `flash()` and
  `flash_ram()`. On a call it `m_malloc`s a small region, copies the stage2 blob
  into it, masks interrupts, and jumps in.
* **stage2** (`stage2/main.c`) is a tiny **freestanding, position-independent**
  blob (no SDK runtime, no vector table, no globals). It is built as a flat image
  linked at `0` and entered at offset `0`, so it runs correctly wherever stage1
  loaded it. It parks core 1, validates the requested copies, performs them one
  flash sector at a time using bootrom routines, then triggers a watchdog reboot.

Because stage2 runs entirely from RAM it can safely erase/program any flash,
including the region it (and MicroPython) were started from.

## Building

Requirements:

* A MicroPython checkout at `../micropython` (overridable with `MPY_DIR`), with
  its `lib/pico-sdk` submodule present and `mpy-cross` built. The pico-sdk bundled
  in that checkout supplies all headers — no separate `PICO_SDK_PATH` is needed.
* `arm-none-eabi-gcc` / `binutils` on `PATH`.
* Python with **pyelftools** available to MicroPython's `tools/mpy_ld.py`.

Build per chip:

```sh
make CHIP=rp2040     # -> bootstrap-rp2040.mpy
make CHIP=rp2350     # -> bootstrap-rp2350.mpy   (default if CHIP is omitted)

make CHIP=rp2040 clean   # remove this chip's build dir + .mpy
make clean-all           # remove both chips' build dirs + .mpy
```

The build compiles stage2 to a relocation-free flat binary (a linker `ASSERT`
fails the build if a stray global/relocation creeps in), embeds it into stage1
via `ld -b binary`, then links the `.mpy`.

## Usage

Get the `.mpy` onto your board however you like (`mpremote cp`, frozen, OTA,
etc.). The output is named `bootstrap-<chip>.mpy`; that stem contains a hyphen and
isn't a legal module name, so copy it to a clean name:

```sh
mpremote cp bootstrap-rp2040.mpy :bootstrap.mpy
```

```python
import bootstrap

# flash(slots): copy flash -> flash. Each slot is (src, dst, length).
#   src    = XIP flash address to read from   (e.g. 0x10100000)
#   dst    = flash offset to write to         (e.g. 0x00000000)
#   length = bytes, a multiple of 4096; src and dst must be 4096-aligned
# Reboots into whatever now lives at the lowest dst. Does not return.
bootstrap.flash([(0x10100000, 0x00000000, 0x40000)])

# flash([]) is a valid non-destructive smoke test: it loads + enters stage2,
# parks core 1, then reboots without copying anything.
bootstrap.flash([])

# flash_ram(dst, data): program a RAM buffer straight to flash, then reboot.
#   dst  = flash offset, 4096-aligned
#   data = bytes / bytearray / memoryview, ANY length (final sector 0xFF-padded)
bootstrap.flash_ram(0x001f0000, my_bytearray)
```

### Address conventions (important)

`src` and `dst` are **not** the same kind of address:

* `src` in `flash()` is an **XIP address** (`0x10xxxxxx`) — it's read through the
  flash memory map.
* `dst` (both calls) is a **flash offset** (`0x00xxxxxx`) — it's passed to the
  bootrom erase/program routines.

So copying the image at XIP `0x10100000` down to the start of flash is
`flash([(0x10100000, 0x00000000, length)])`.

### Staging large payloads

`flash_ram` is for **small** images — the payload has to fit in MicroPython's free
heap (≈200 KB on a Pico W). For large firmwares (hundreds of KB) the intended flow
is to shrink the MicroPython littlefs filesystem, treat the freed upper flash as a
scratch staging area, write the image there, then `flash()` it into place.

Note the bootstrapping limit: a pure-Python `flash()` can't stage a payload bigger
than the spare/non-essential flash, because staging would clobber the firmware or
filesystem MicroPython needs in order to reach the `flash()` call.

## Caveats

* **It reboots, every time.** Both calls are one-shot: they jump into stage2 and
  end in a watchdog reset. There is no "write and keep running" — you can't stream
  multiple chunks across calls. Writing flash while *continuing* MicroPython would
  be a different mechanism (and can't touch the XIP region MicroPython executes from).
* **No power-fail resume.** Because stage1 jumps into a RAM copy rather than
  flashing stage2 to `0` and letting the bootrom load it, a power loss mid-copy is
  not self-healing — recover via BOOTSEL. (A flash-resident stage2 would be
  resumable but slower; this design favours speed/simplicity.)
* **A fault during the copy = lockup.** stage2 has no vector table; `VTOR` still
  points at MicroPython's table in now-possibly-erased flash, so any exception
  while it runs hangs the chip. stage2 is deliberately tiny and fault-free; don't
  add anything that can fault. Recover via BOOTSEL.
* **Core 1 is killed.** stage2 holds core 1 in reset (so a running `_thread` /
  anything on core 1 stops). Harmless here since we reboot.
* **Alignment / size.** `dst` must be 4096-aligned. For `flash()`, `src` must be
  4096-aligned and `length` a multiple of 4096. For `flash_ram()`, `length` is
  arbitrary and the final flash sector is 0xFF-padded. Up to 8 slots per `flash()`
  call. A malformed map is rejected by stage2 (it reboots without erasing); the
  Python wrappers also validate up front and raise `ValueError`.
* **Core 1 reboot handling differs per chip.** stage2 parks core 1 during the
  copy. On RP2350 the watchdog reset does *not* clear the PSM force-off, so stage2
  un-parks core 1 immediately before resetting or the chip won't come back up. On
  RP2040 the watchdog reset clears it (and adding the un-park there hangs the boot
  ROM), so the un-park is RP2350-only. (All found during bring-up on real chips.)

## Validation status

Verified on real silicon, **RP2040 (Pico W)** and **RP2350 (Pico 2 W)**: PIC
relocation (runs at an `m_malloc`'d address), core 1 parking + clean reboot, map
alignment rejection, flash→flash copy (byte exact, incl. the non-cached XIP read
path), and `flash_ram()` end-to-end (RAM buffer → flash, byte exact with correct
0xFF tail padding). On RP2040 also: multi-sector copy and a full `0` firmware
replacement (MicroPython → a 256 KB blink, byte exact, booted). The per-chip
reboot path was re-confirmed on both chips after the core-1 fix.

## Repo layout

* `main.c` — stage1 native module (`flash`, `flash_ram`).
* `stage2/main.c` — stage2 freestanding PIC blob.
* `stage2/payload_map.h` — the `{src, dst, length, flags}` slot map shared by both.
* `stage2/stage2.ld` — links stage2 at `0`, asserts it's relocation-free.
* `stage2/shim/pico/` — minimal stand-ins for the CMake-generated `version.h` /
  `config_autogen.h`, so stage2 builds with a bare `gcc`.
* `Makefile` — per-chip build, stage2 build + embed, `clean` / `clean-all`.

Vestigial (not used by the current build): `payload.h`, `stage2/CMakeLists.txt`,
`stage2/pico_sdk_import.cmake` — leftovers from the earlier CMake-based stage2.

This codebase assumes a working knowledge of compiling Dynamic Native Modules:
https://github.com/micropython/micropython/tree/master/examples/natmod
