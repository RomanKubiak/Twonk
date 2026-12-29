# The session as a VST3: it joins from inside a host, plays what the other peers recorded in time
# with the host's transport, and sends back what the host feeds it.
include(FetchContent)

FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.9
    GIT_SHALLOW    TRUE)
FetchContent_MakeAvailable(JUCE)

# Each build drops the bundle straight into the system's VST3 folder, so a host never loads a stale
# copy. On Windows that folder is Common Files\VST3, which an ordinary account cannot write to until
# someone grants it: turn this off if the copy fails and you would rather point the host at the
# build output instead.
option(TELEPATHY_INSTALL_PLUGIN "Copy the built VST3 into the system plugin folder" ON)

# ASIO is Steinberg's, and its SDK may not be redistributed, so it cannot be fetched the way JUCE is:
# point this at the SDK's common/ folder (the one holding iasiodrv.h) and the standalone offers ASIO
# as well. Left empty, Windows still has WASAPI (shared and exclusive) and DirectSound, which need
# nothing. CoreAudio and ALSA are always there on their own platforms.
set(TELEPATHY_ASIO_SDK "" CACHE PATH "The Steinberg ASIO SDK's common/ folder; ASIO is left out when empty")

juce_add_plugin(telepathy-plugin
    VERSION                 ${PROJECT_VERSION}
    PRODUCT_NAME            "Telepathy"
    COMPANY_NAME            "twonk"
    BUNDLE_ID               "org.twonk.telepathy"
    PLUGIN_MANUFACTURER_CODE Twnk
    PLUGIN_CODE             Tjam
    FORMATS                 VST3 Standalone
    VST3_CATEGORIES         Fx
    IS_SYNTH                FALSE
    NEEDS_MIDI_INPUT        FALSE
    NEEDS_MIDI_OUTPUT       FALSE
    IS_MIDI_EFFECT          FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD ${TELEPATHY_INSTALL_PLUGIN})

target_sources(telepathy-plugin PRIVATE
    Source/Plugin.cpp
    Source/Editor.cpp
    Source/Neon.cpp
    Source/LoopPlayer.cpp
    Source/LoopCapture.cpp)

target_compile_definitions(telepathy-plugin PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1)

target_link_libraries(telepathy-plugin
    PRIVATE
        telepathy-client
        juce::juce_audio_utils
        juce::juce_cryptography
        juce::juce_audio_formats
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

if(MSVC)
    target_compile_options(telepathy-plugin PRIVATE /bigobj)
endif()

if(TELEPATHY_ASIO_SDK)
    if(NOT EXISTS "${TELEPATHY_ASIO_SDK}/iasiodrv.h")
        message(FATAL_ERROR "TELEPATHY_ASIO_SDK is set but ${TELEPATHY_ASIO_SDK}/iasiodrv.h is not there: "
                            "it wants the SDK's common/ folder.")
    endif()
    target_compile_definitions(telepathy-plugin PUBLIC JUCE_ASIO=1)
    target_include_directories(telepathy-plugin PUBLIC ${TELEPATHY_ASIO_SDK})
    message(STATUS "telepathy: the standalone will offer ASIO, from ${TELEPATHY_ASIO_SDK}")
endif()
