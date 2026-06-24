cmake_minimum_required(VERSION 3.12)

set(PICO_PLATFORM rp2350-arm-s)
set(PICO_BOARD pico2_w)

include(pico_sdk_import.cmake)

project(flashloader_stage2 C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

# Initialize the SDK
pico_sdk_init()


# Add your source files
add_executable(flashloader_stage2
    main.c
)

pico_set_binary_type(flashloader_stage2 copy_to_ram)

# Don't forget to link the libraries you need!
target_link_libraries(flashloader_stage2
    pico_stdlib
    hardware_flash
)

# create map/bin/hex file etc.
pico_add_extra_outputs(flashloader_stage2)

# Disable stdio
pico_enable_stdio_uart(flashloader_stage2 0)
pico_enable_stdio_usb(flashloader_stage2 0)
