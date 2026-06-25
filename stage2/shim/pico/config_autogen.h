/*
 * Shim for the SDK's generated pico/config_autogen.h.
 *
 * CMake normally generates this from the selected board + enabled libraries; it
 * contains only PICO_* override #defines. The SDK headers provide safe defaults
 * via #ifndef, and the stage2 blob only touches the bootrom and a couple of
 * MMIO blocks, so an empty override set is sufficient for a bare gcc build.
 */

#ifndef _PICO_CONFIG_AUTOGEN_H
#define _PICO_CONFIG_AUTOGEN_H

/* Intentionally empty: rely on SDK header defaults. */

#endif
