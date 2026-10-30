cmake_minimum_required(VERSION 3.16)

project(groovecan_core VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# pkg-config is pointed at the arm64 multiarch libs by cmake/toolchain-aarch64.cmake
# when cross-compiling, and at the host libs for a native desktop build.
find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)

set(IMGUI_DIR ${CMAKE_SOURCE_DIR}/third_party/imgui)
add_library(imgui STATIC
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdl2.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdlrenderer2.cpp
)
target_include_directories(imgui PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends)
target_compile_definitions(imgui PUBLIC IMGUI_DISABLE_OBSOLETE_FUNCTIONS)
target_link_libraries(imgui PUBLIC PkgConfig::SDL2)

add_executable(groovecan
    src/App.cpp
    src/Clock.cpp
    src/Main.cpp
    src/MenuBar.cpp
    src/PlaceholderView.cpp
    src/PositionBar.cpp
    src/Sequencer.cpp
    src/SequencerView.cpp
    src/Theme.cpp
    src/Track.cpp
    src/Transport.cpp
    src/TransportBar.cpp
    src/Widgets.cpp
)

target_include_directories(groovecan PRIVATE include)
target_compile_options(groovecan PRIVATE -Wall -Wextra)
target_link_libraries(groovecan PRIVATE imgui)

if(CMAKE_SYSTEM_PROCESSOR STREQUAL "aarch64")
    # Cortex-A53 (BCM2837B0 on the Pi 3B+)
    target_compile_options(groovecan PRIVATE -mcpu=cortex-a53)
    target_compile_options(imgui PRIVATE -mcpu=cortex-a53)
endif()

# The UI font ships next to the binary (fonts/), found through SDL_GetBasePath()
add_custom_command(TARGET groovecan POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:groovecan>/fonts
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${IMGUI_DIR}/misc/fonts/Roboto-Medium.ttf
            $<TARGET_FILE_DIR:groovecan>/fonts/Roboto-Medium.ttf)

install(TARGETS groovecan RUNTIME DESTINATION bin)
install(FILES ${IMGUI_DIR}/misc/fonts/Roboto-Medium.ttf DESTINATION bin/fonts)
