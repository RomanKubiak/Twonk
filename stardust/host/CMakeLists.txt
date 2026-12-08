cmake_minimum_required(VERSION 3.22)

# StardustHost: a small 32-bit Windows host for up to four Stardust VST2
# instances. Input pair N goes through instance N and back out on output
# pair N; MIDI channel N goes to instance N.
#
# Cross-compile on Linux with ./build.sh (clang-cl + an xwin sysroot), or
# build natively with Visual Studio:  cmake -B build -A Win32 && cmake --build build --config Release

project(StardustHost VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static release CRT in every configuration: xwin ships no debug CRT.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

include(FetchContent)

# --- JUCE -------------------------------------------------------------------
FetchContent_Declare(juce
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.15
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(juce)

# --- Steinberg ASIO SDK (GPLv3 / Steinberg licence) --------------------------
# JUCE only needs common/iasiodrv.h from it.
FetchContent_Declare(asiosdk
    URL      https://download.steinberg.net/sdk_downloads/asiosdk_2.3.3_2019-06-14.zip
    URL_HASH SHA256=bc425d9b98701af74b43639798566c48bc005af7328a2251cff722c1885076b2)
FetchContent_MakeAvailable(asiosdk)

# --- VST2 interface ---------------------------------------------------------
# LSP's clean-room vst2.h (lsp-plugins/lsp-3rd-party, include/steinberg),
# pinned to a commit. JUCE wants pluginterfaces/vst2.x/aeffect{,x}.h, so
# vst2/ holds two shims that include it.
set(VST2_DIR ${CMAKE_BINARY_DIR}/vst2)
set(LSP_COMMIT 37ce46ffac9e523cc2cfc22d39658b79ef154269)
if(NOT EXISTS ${VST2_DIR}/pluginterfaces/vst2.x/vst2.h)
    file(DOWNLOAD
        https://raw.githubusercontent.com/lsp-plugins/lsp-3rd-party/${LSP_COMMIT}/include/steinberg/vst2.h
        ${VST2_DIR}/pluginterfaces/vst2.x/vst2.h
        EXPECTED_HASH SHA256=82f4628a625de06407307496ae1f30d826bc87986161f8a937e95f34d2b8b8b8)
endif()
configure_file(vst2/aeffect.h  ${VST2_DIR}/pluginterfaces/vst2.x/aeffect.h  COPYONLY)
configure_file(vst2/aeffectx.h ${VST2_DIR}/pluginterfaces/vst2.x/aeffectx.h COPYONLY)
juce_set_vst2_sdk_path(${VST2_DIR})

# --- The app ----------------------------------------------------------------
juce_add_gui_app(StardustHost
    PRODUCT_NAME "StardustHost"
    COMPANY_NAME "groovecan"
    VERSION ${PROJECT_VERSION})

target_sources(StardustHost PRIVATE
    src/Main.cpp
    src/Host.cpp)

target_include_directories(StardustHost PRIVATE
    ${asiosdk_SOURCE_DIR}/common
    ${VST2_DIR})

target_compile_definitions(StardustHost PRIVATE
    JUCE_ASIO=1
    JUCE_WASAPI=1
    JUCE_DIRECTSOUND=0
    JUCE_PLUGINHOST_VST=1
    JUCE_PLUGINHOST_VST3=0
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:StardustHost,JUCE_PRODUCT_NAME>"
    JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:StardustHost,JUCE_VERSION>")

target_link_libraries(StardustHost
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_audio_devices
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
