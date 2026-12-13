cmake_minimum_required(VERSION 3.13)

# Target: Waveshare Core2350B (RP2350B + 8 MB PSRAM + 16 MB flash).
set(PICO_PLATFORM rp2350-arm-s)
set(PICO_BOARD_HEADER_DIRS ${CMAKE_CURRENT_LIST_DIR}/boards)
set(PICO_BOARD waveshare_core2350b CACHE STRING "Board")

include(cmake/pico_sdk_import.cmake)

project(odyssey C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()

add_executable(odyssey
    src/Main.cpp
    src/Audio.cpp
    src/Engine.cpp
    src/Dsp.cpp
    src/Psram.cpp
    src/Bbd.cpp
    src/Chorus.cpp
    src/Mixer.cpp
    src/Midi.cpp
    src/Link.cpp
    src/UsbDescriptors.cpp
    src/UsbReset.cpp
)

target_include_directories(odyssey PRIVATE
    include
    src/usb          # tusb_config.h
)

pico_generate_pio_header(odyssey ${CMAKE_CURRENT_LIST_DIR}/src/i2s.pio)

target_compile_options(odyssey PRIVATE -Wall -Wextra -Wno-unused-parameter)


target_link_libraries(odyssey
    pico_stdlib
    pico_multicore
    hardware_pio
    hardware_dma
    hardware_clocks
    hardware_irq
    hardware_watchdog
    tinyusb_device
    pico_usb_reset_interface_headers
    pico_unique_id
    tinyusb_board
)

# Run the whole program from SRAM. The firmware is ~60 KB against 520 KB of
# SRAM, so this costs nothing and keeps XIP stalls (and any QMI contention with
# the PSRAM the delay lives in) out of the audio IRQ entirely.
pico_set_binary_type(odyssey copy_to_ram)

# stdio to UART0 (GP0/GP1) for debug; USB is owned by TinyUSB (MIDI + vendor).
pico_enable_stdio_usb(odyssey 0)
pico_enable_stdio_uart(odyssey 1)

pico_set_program_name(odyssey "odyssey")
pico_set_program_version(odyssey "0.1.0")
pico_add_extra_outputs(odyssey)
