cmake_minimum_required(VERSION 3.16)

project(groovecan_zero2w VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# pkg-config is pointed at the arm64 multiarch libs by cmake/toolchain-aarch64.cmake
# when cross-compiling, and at the host libs for a native desktop build.
find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)

add_executable(groovecan
    src/main.c
)

target_include_directories(groovecan PRIVATE src)
target_compile_options(groovecan PRIVATE -Wall -Wextra)
target_link_libraries(groovecan PRIVATE PkgConfig::SDL2 m)

if(CMAKE_SYSTEM_PROCESSOR STREQUAL "aarch64")
    # Cortex-A53 (BCM2710A1 on the Pi Zero 2 W)
    target_compile_options(groovecan PRIVATE -mcpu=cortex-a53)
endif()

install(TARGETS groovecan RUNTIME DESTINATION bin)
