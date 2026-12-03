cmake_minimum_required(VERSION 3.13)

# prophet: a Sequential Prophet VS for groovecan on a Pimoroni Pico Plus 2 (RP2350B, 16 MB flash)
# with a PCM5102. The engine is upstream's (Michi71/PicoVintageSynthCollection, PicoFaceVS, in the
# upstream/ submodule), unchanged; the firmware around it is this directory.
set(PICO_PLATFORM rp2350-arm-s)
set(PICO_BOARD pimoroni_pico_plus2_rp2350 CACHE STRING "Board")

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
    message(FATAL_ERROR "prophet: upstream/ is empty - git submodule update --init prophet/upstream")
endif()

# --- the engine's data, generated at configure time as upstream's instrument.cmake does ---------
# From the repository alone the waves come from a harmonic table and the firmware tables from
# their rules; files of your own in roms/ refine that (see roms/README.md). Rerun when a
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
    execute_process(
        COMMAND ${VS_PYTHON} ${VS_TOOLS}/gen_data.py --out ${VS_HDR} --roms ${VS_ROMS}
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
pico_set_program_description(prophet "Sequential Prophet VS (PicoFaceVS engine) for groovecan")
pico_set_program_version(prophet "0.1.0")
pico_add_extra_outputs(prophet)
