cmake_minimum_required(VERSION 3.13)

# prophet: a Sequential Prophet VS for twonk. The engine is upstream's
# (Michi71/PicoVintageSynthCollection, PicoFaceVS, in the upstream/ submodule), unchanged; the
# firmware around it is this directory.
#
# PROPHET_BOARD picks the board:
#   waveshare_lcd28  Waveshare RP2350-Touch-LCD-2.8 (RP2350A, 16 MB): its own PCM5101A, and the
#                    touch screen as the panel (default)
#   pico_plus2       Pimoroni Pico Plus 2 (RP2350B, 16 MB) with a PCM5102 module, no screen
set(PROPHET_BOARD waveshare_lcd28 CACHE STRING "Board: waveshare_lcd28 or pico_plus2")
set(PICO_PLATFORM rp2350-arm-s)
if(PROPHET_BOARD STREQUAL "waveshare_lcd28")
    list(APPEND PICO_BOARD_HEADER_DIRS ${CMAKE_CURRENT_LIST_DIR}/boards)
    set(PICO_BOARD waveshare_rp2350_touch_lcd_2_8)
    set(PICO_FLASH_SIZE_BYTES 16777216)   # what the board header's cmake lines said
elseif(PROPHET_BOARD STREQUAL "pico_plus2")
    set(PICO_BOARD pimoroni_pico_plus2_rp2350)
else()
    message(FATAL_ERROR "prophet: PROPHET_BOARD must be waveshare_lcd28 or pico_plus2")
endif()

include(cmake/pico_sdk_import.cmake)

project(prophet C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()

set(VS_UP ${CMAKE_CURRENT_LIST_DIR}/upstream)
set(VS_DIR ${VS_UP}/instruments/PicoFaceVS)
set(VS_TOOLS ${VS_UP}/tools/vs_data)
set(VS_ROMS ${CMAKE_CURRENT_LIST_DIR}/roms)
set(VS_GEN ${CMAKE_CURRENT_BINARY_DIR}/vs_gen)
set(VS_HDR ${VS_GEN}/provs/gen)
set(VS_STAMP ${VS_GEN}/vs_banks.h)

if(NOT EXISTS ${VS_DIR}/src/provs_engine.cpp)
    message(FATAL_ERROR "prophet: upstream/ is empty - git submodule update --init limbs/prophet/upstream")
endif()

# --- the engine's data, generated at configure time as upstream's instrument.cmake does ---------
# From the repository alone the waves come from a harmonic table and the firmware tables from
# their rules; files of your own in roms/ refine that (see ../../scripture/limbs/prophet/roms.md). Rerun when a
# generator or anything in roms/ changes.
find_program(VS_PYTHON NAMES python3 python REQUIRED)
file(GLOB VS_SCRIPTS ${VS_TOOLS}/*.py ${VS_TOOLS}/*.txt)
file(GLOB VS_INPUTS ${VS_ROMS}/*)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${VS_SCRIPTS} ${VS_INPUTS})
if(EXISTS ${VS_STAMP})
    foreach(f ${VS_SCRIPTS} ${VS_INPUTS})
        if(${f} IS_NEWER_THAN ${VS_STAMP})
            file(REMOVE ${VS_STAMP})
        endif()
    endforeach()
endif()
if(NOT EXISTS ${VS_STAMP})
    file(REMOVE_RECURSE ${VS_HDR})
    # a VS ROM in roms/ gives the waves and the tables; without one, the waves dumped from the
    # Evolver (its shapes 1-96 are the VS's ROM waves; build.sh writes roms/VS-WAVES.DAT from
    # ../evolver/src/RomWaveshapes.cpp) beat upstream's harmonic reconstruction
    set(VS_WAVE_ARGS)
    if(EXISTS ${VS_ROMS}/VS-WAVES.DAT)
        execute_process(
            COMMAND ${VS_PYTHON} -c "import sys; sys.path.insert(0, '${VS_TOOLS}'); import gen_data; gen_data.ROMS = '${VS_ROMS}'; sys.exit(0 if gen_data.find_rom() else 1)"
            RESULT_VARIABLE has_rom OUTPUT_QUIET ERROR_QUIET)
        if(NOT has_rom EQUAL 0)
            set(VS_WAVE_ARGS --vswaves ${VS_ROMS}/VS-WAVES.DAT)
        endif()
    endif()
    execute_process(
        COMMAND ${VS_PYTHON} ${VS_TOOLS}/gen_data.py --out ${VS_HDR} --roms ${VS_ROMS} ${VS_WAVE_ARGS}
        RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "prophet: gen_data.py failed (needs Python 3 with numpy)\n${out}${err}")
    endif()
    message(STATUS "prophet: ${out}")
    # the Behringer parts: only from roms/
    execute_process(
        COMMAND ${VS_PYTHON} ${VS_TOOLS}/gen_pvm.py --out ${VS_HDR} --roms ${VS_ROMS} --no-auto --search ${VS_ROMS}
        RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "prophet: gen_pvm.py failed\n${out}${err}")
    endif()
    message(STATUS "prophet: ${out}${err}")
    execute_process(
        COMMAND ${VS_PYTHON} ${VS_TOOLS}/embed_banks.py ${VS_ROMS} ${VS_STAMP}
        RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "prophet: embed_banks.py failed\n${out}${err}")
    endif()
    message(STATUS "prophet: ${out}")
endif()

add_executable(prophet
    src/Main.cpp
    src/Audio.cpp
    src/Clock.cpp
    src/Controller.cpp
    src/Flash.cpp
    src/MidiParser.cpp
    src/UsbMidi.cpp
    src/UsbDescriptors.cpp
    src/UsbReset.cpp
    # upstream, as it is
    ${VS_DIR}/src/provs_engine.cpp
    ${VS_DIR}/src/vs_params.cpp
    ${VS_DIR}/src/vs_dump.cpp
    ${VS_DIR}/src/vs_store.cpp
)

target_include_directories(prophet PRIVATE
    include
    src/usb             # tusb_config.h
    shim                # pico_hw.h, project_config.h, veeprom.h for upstream's vs_store.cpp
    ${VS_DIR}/include
    ${VS_GEN}           # provs/gen/*.h and vs_banks.h, generated
)

if(PROPHET_BOARD STREQUAL "waveshare_lcd28")
    # the touch panel on core 1; the screen and touch drivers come from the mangler's rp2350lcd
    target_sources(prophet PRIVATE src/Panel.cpp src/lcd/lcd.c src/lcd/gfx.c src/lcd/touch.c src/lcd/font5x7.c)
    target_include_directories(prophet PRIVATE src/lcd)
    target_compile_definitions(prophet PRIVATE PROPHET_BOARD_WAVESHARE_LCD28=1)
    target_link_libraries(prophet pico_multicore hardware_spi hardware_i2c hardware_pwm)
endif()

pico_generate_pio_header(prophet ${CMAKE_CURRENT_LIST_DIR}/src/i2s.pio)

# -ffast-math as upstream builds it (its load figures are for that); its own sources get its own
# warning set
target_compile_options(prophet PRIVATE -Wall -ffast-math -Wno-maybe-uninitialized)
set_source_files_properties(src/Main.cpp src/Audio.cpp src/Clock.cpp src/Controller.cpp src/Flash.cpp
    src/MidiParser.cpp src/UsbMidi.cpp PROPERTIES COMPILE_OPTIONS "-Wextra;-Wno-unused-parameter")
target_link_options(prophet PRIVATE -Xlinker --print-memory-usage)

target_link_libraries(prophet
    pico_stdlib
    hardware_pio
    hardware_dma
    hardware_clocks
    hardware_irq
    hardware_flash
    hardware_vreg
    hardware_watchdog
    tinyusb_device
    tinyusb_board
    pico_usb_reset_interface_headers
    pico_unique_id
)

# Runs from flash, as upstream does: the wavetables are large and stay there, and the engine's
# per-sample code is put in RAM by its own PROVS_HOT marker (.time_critical).

# stdio to UART0 (GP0/GP1) for the load report; USB belongs to TinyUSB (MIDI).
pico_enable_stdio_usb(prophet 0)
pico_enable_stdio_uart(prophet 1)

pico_set_program_name(prophet "prophet")
pico_set_program_description(prophet "Sequential Prophet VS (PicoFaceVS engine) for twonk")
pico_set_program_version(prophet "0.1.0")
pico_add_extra_outputs(prophet)
