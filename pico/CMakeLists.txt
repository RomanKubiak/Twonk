cmake_minimum_required(VERSION 3.13)

# RP2040 with 16 MB QSPI flash - see boards/groovecan_rp2040.h
set(PICO_PLATFORM rp2040)
set(PICO_BOARD groovecan_rp2040)
list(APPEND PICO_BOARD_HEADER_DIRS ${CMAKE_CURRENT_LIST_DIR}/boards)

include(cmake/pico_sdk_import.cmake)

project(groovecan_pico C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()

add_executable(groovecan
    src/main.c
)

target_include_directories(groovecan PRIVATE src)
target_compile_options(groovecan PRIVATE -Wall -Wextra)

target_link_libraries(groovecan PRIVATE
    pico_stdlib
)

# stdio over USB CDC; UART0 (GP0/GP1) also enabled for a debug probe
pico_enable_stdio_usb(groovecan 1)
pico_enable_stdio_uart(groovecan 1)

pico_set_program_name(groovecan "groovecan")
pico_set_program_version(groovecan "0.1.0")

# .uf2, .bin, .hex, .dis, .map
pico_add_extra_outputs(groovecan)
