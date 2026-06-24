#include "hardware/flash.h"
#include "hardware/watchdog.h"
#include "pico/bootrom.h"

#define PROVISIONING_DATA_SRC 0x10253000  // 0x101FF000
#define PROVISIONING_DATA_DST 0x0019c000   // 0x00186012
#define PROVISIONING_DATA_LENGTH (1 * FLASH_SECTOR_SIZE)

#define BOOTLOADER_SRC        0x1018a000 // 0x10136000 // 0x101F6000
#define BOOTLOADER_DST        0x00000000
#define BOOTLOADER_LENGTH     (10 * FLASH_SECTOR_SIZE)

#define APPLICATION_SRC       0x10194000 // 0x10140000
#define APPLICATION_DST       0x0000A000
#define APPLICATION_LENGTH    (184 * FLASH_SECTOR_SIZE)

#define COPY_BUFFER_SIZE_BYTES FLASH_SECTOR_SIZE

uint8_t buffer[COPY_BUFFER_SIZE_BYTES];

void __no_inline_not_in_flash_func(copy_payload)(uint32_t flash_source, uint32_t flash_dest, size_t length) {
    const uint8_t* src = (const uint8_t*)flash_source;
    size_t bytes_left = length;
    size_t bytes_offset = 0;
    static uint8_t copy_buffer[COPY_BUFFER_SIZE_BYTES] = {0};

    while (bytes_left) {
        // Prepare the copy buffer with the next flash sector
        memcpy(copy_buffer, src + bytes_offset, MIN(bytes_left, COPY_BUFFER_SIZE_BYTES));
        flash_range_erase(flash_dest + bytes_offset, COPY_BUFFER_SIZE_BYTES);
        flash_range_program(flash_dest + bytes_offset, copy_buffer, MIN(bytes_left, COPY_BUFFER_SIZE_BYTES));
        bytes_offset += COPY_BUFFER_SIZE_BYTES;

        // If there are going to be 0 bytes left then break, we're done!
        if (bytes_left <= COPY_BUFFER_SIZE_BYTES) {
            break;
        }

        bytes_left -= COPY_BUFFER_SIZE_BYTES;
    }
}

void __no_inline_not_in_flash_func(go)(void) {
    // Otherwise the first block will be a repeating pattern with a notable ASCII "IPSQ*104"
    flash_start_xip();

    copy_payload(BOOTLOADER_SRC, BOOTLOADER_DST, BOOTLOADER_LENGTH);
    copy_payload(APPLICATION_SRC, APPLICATION_DST, APPLICATION_LENGTH);
    copy_payload(PROVISIONING_DATA_SRC, PROVISIONING_DATA_DST, PROVISIONING_DATA_LENGTH);

    watchdog_reboot(0, 0, 0);
    //rom_reset_usb_boot(0, 0);
}

int main() {
    go();
}