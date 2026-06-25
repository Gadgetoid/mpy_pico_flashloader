/*
 * Shim for the SDK's generated pico/version.h.
 *
 * The real header is produced from version.h.in by CMake's pico_sdk_init(). We
 * build stage1 (and the stage2 blob) with a bare arm-none-eabi-gcc, outside the
 * SDK CMake flow, so nothing generates it. These macros are cosmetic (no code
 * path depends on the values), so a static shim matching the pinned SDK version
 * is sufficient. Keep in sync with lib/pico-sdk/pico_sdk_version.cmake.
 */

#ifndef _PICO_VERSION_H
#define _PICO_VERSION_H

#define PICO_SDK_VERSION_MAJOR    2
#define PICO_SDK_VERSION_MINOR    1
#define PICO_SDK_VERSION_REVISION 1
#define PICO_SDK_VERSION_STRING   "2.1.1"

#endif
