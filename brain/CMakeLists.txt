cmake_minimum_required(VERSION 3.16)

project(twonk_core VERSION 0.1.0 LANGUAGES C CXX ASM)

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
pkg_check_modules(ALSA REQUIRED IMPORTED_TARGET alsa)
pkg_check_modules(SNDFILE REQUIRED IMPORTED_TARGET sndfile)
pkg_check_modules(DBUS REQUIRED IMPORTED_TARGET dbus-1)   # BlueZ, for the Bluetooth controllers
pkg_check_modules(JPEG REQUIRED IMPORTED_TARGET libjpeg)   # the HDMI grabber's MJPEG (libjpeg62-turbo)
find_package(Threads REQUIRED)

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
# IMGUI_ENABLE_TEST_ENGINE only compiles ImGui's item hooks in; src/UI/IdCheck.cpp implements them
# and they run only with TWONK_IDCHECK set (a flag ImGui checks before each call)
target_compile_definitions(imgui PUBLIC IMGUI_DISABLE_OBSOLETE_FUNCTIONS IMGUI_ENABLE_TEST_ENGINE)
target_link_libraries(imgui PUBLIC PkgConfig::SDL2)

# Audio (miniaudio) and MIDI (RtMidi) backends, built like imgui: third-party, so without the
# project's strict warnings. The MA_* defines are PUBLIC so every unit that includes miniaudio.h
# agrees on the ma_device layout; __LINUX_ALSA__ selects RtMidi's ALSA backend.
add_library(audio_backends STATIC
    third_party/miniaudio/miniaudio.cpp
    third_party/rtmidi/RtMidi.cpp
)
target_include_directories(audio_backends PUBLIC
    ${CMAKE_SOURCE_DIR}/third_party/miniaudio
    ${CMAKE_SOURCE_DIR}/third_party/rtmidi
)
target_compile_definitions(audio_backends PUBLIC
    MA_ENABLE_ONLY_SPECIFIC_BACKENDS MA_ENABLE_ALSA
    MA_NO_DECODING MA_NO_ENCODING MA_NO_GENERATION
    __LINUX_ALSA__
)
# miniaudio dlopens ALSA at runtime and needs dl + m + threads; RtMidi links ALSA directly.
target_link_libraries(audio_backends PUBLIC
    PkgConfig::ALSA Threads::Threads ${CMAKE_DL_LIBS} m
)

# liquidsfz: SFZ sample playback (MPL-2.0). Vendored lib/, built without the project's strict
# warnings; libsndfile loads the WAVs. The sampler synth engine stays; this is the sample engine.
file(GLOB LIQUIDSFZ_SOURCES ${CMAKE_SOURCE_DIR}/third_party/liquidsfz/*.cc)
add_library(liquidsfz STATIC ${LIQUIDSFZ_SOURCES})

# The CHIP page's emulations, third-party and built without the project's warnings:
# ymfm (BSD-3, the Yamaha FM chips), reSIDfp (GPL, the SID), blargg's Game_Music_Emu APUs
# (LGPL: SN76489, NES, Game Boy, POKEY, SCC) and ayumi (MIT, the AY-3-8910).
file(GLOB CHIP_YMFM ${CMAKE_SOURCE_DIR}/third_party/ymfm/*.cpp)
file(GLOB CHIP_RESIDFP ${CMAKE_SOURCE_DIR}/third_party/residfp/*.cpp)
set(CHIP_GME Blip_Buffer Sms_Apu Nes_Apu Nes_Oscs Gb_Apu Gb_Oscs Sap_Apu Kss_Scc_Apu)
list(TRANSFORM CHIP_GME PREPEND ${CMAKE_SOURCE_DIR}/third_party/gme/)
list(TRANSFORM CHIP_GME APPEND .cpp)
add_library(chipemu STATIC ${CHIP_YMFM} ${CHIP_RESIDFP} ${CMAKE_SOURCE_DIR}/third_party/residfp/version.cc
    ${CMAKE_SOURCE_DIR}/third_party/residfp/resample/SincResampler.cpp ${CHIP_GME} ${CMAKE_SOURCE_DIR}/third_party/ayumi/ayumi.c
    ${CMAKE_SOURCE_DIR}/third_party/e6809/e6809.c
    ${CMAKE_SOURCE_DIR}/third_party/mame/sp0256.cpp ${CMAKE_SOURCE_DIR}/third_party/mame/votrax.cpp ${CMAKE_SOURCE_DIR}/third_party/mame/tms5220.cpp)
target_include_directories(chipemu SYSTEM PUBLIC ${CMAKE_SOURCE_DIR}/third_party/ymfm ${CMAKE_SOURCE_DIR}/third_party/residfp
    ${CMAKE_SOURCE_DIR}/third_party/gme ${CMAKE_SOURCE_DIR}/third_party/ayumi ${CMAKE_SOURCE_DIR}/third_party/e6809 ${CMAKE_SOURCE_DIR}/third_party/mame)
target_compile_options(chipemu PRIVATE -w)

# The CTRLR page's device files are read by libctrlr (libctrlr/, a library of its own that
# other projects can use too): nlohmann/json (MIT, header only) reads them, Lua 5.4 (MIT)
# runs the SysEx builders and hooks some of them carry. The core links it statically.
set(CTRLR_BUILD_SHARED OFF CACHE BOOL "" FORCE)
add_subdirectory(libctrlr)

# third_party/libebur128 is kept only as the reference the loudness meter is tested against.

target_include_directories(liquidsfz PUBLIC ${CMAKE_SOURCE_DIR}/third_party/liquidsfz)
target_link_libraries(liquidsfz PUBLIC PkgConfig::SNDFILE Threads::Threads)

add_executable(twonk
    # 99E
    src/99E/Rack99View.cpp
    # ACID
    src/ACID/AcidView.cpp
    src/ACID/Laika.cpp
    src/ACID/Lama.cpp
    src/ACID/LamaPanel.cpp
    src/ACID/Mc202.cpp
    src/ACID/Mc202Panel.cpp
    src/ACID/Pif.cpp
    src/ACID/PifPanel.cpp
    src/ACID/ProOne.cpp
    src/ACID/ProOneBoard.cpp
    src/ACID/ProOnePanel.cpp
    src/ACID/Tb303.cpp
    src/ACID/Tb303Bank.cpp
    src/ACID/Tb303View.cpp
    src/ACID/Wasp.cpp
    src/ACID/WaspPanel.cpp
    # AUDIO
    src/AUDIO/BtHeadphones.cpp
    src/AUDIO/Compressor.cpp
    src/AUDIO/Effects.cpp
    src/AUDIO/Engine.cpp
    src/AUDIO/Equalizer.cpp
    src/AUDIO/LevelMeter.cpp
    src/AUDIO/ToneBender.cpp
    # CELLS
    src/CELLS/CellCatalog.cpp
    src/CELLS/CellHost.cpp
    src/CELLS/CellMidi.cpp
    src/CELLS/CellPanelView.cpp
    src/CELLS/CellRack.cpp
    src/CELLS/CellUi.cpp
    src/CELLS/InsertPresets.cpp
    src/CELLS/SynthCell.cpp
    src/CELLS/Synths.cpp
    # CHIP
    src/CHIP/Chip.cpp
    src/CHIP/ChipCasio.cpp
    src/CHIP/ChipEditors.cpp
    src/CHIP/ChipEsq1.cpp
    src/CHIP/ChipEsqEditor.cpp
    src/CHIP/ChipGameSfx.cpp
    src/CHIP/ChipPsg.cpp
    src/CHIP/ChipRack.cpp
    src/CHIP/ChipSid.cpp
    src/CHIP/ChipSpeech.cpp
    src/CHIP/ChipView.cpp
    src/CHIP/ChipYamaha.cpp
    # CONFIG
    src/CONFIG/DeviceStatus.cpp
    src/CONFIG/SettingsView.cpp
    src/CONFIG/SystemStats.cpp
    # CONTROL
    src/CONTROL/AdcCalibration.cpp
    src/CONTROL/Bluetooth.cpp
    src/CONTROL/BtPads.cpp
    src/CONTROL/ControlProbe.cpp
    src/CONTROL/ControllersPanel.cpp
    src/CONTROL/GpioMonitor.cpp
    src/CONTROL/MidiControl.cpp
    src/CONTROL/PadNode.cpp
    src/CONTROL/QwiicDevices.cpp
    # CORE
    src/CORE/App.cpp
    src/CORE/AppControl.cpp
    src/CORE/AppDrums.cpp
    src/CORE/AppMidi.cpp
    src/CORE/AppNotes.cpp
    src/CORE/AppParameters.cpp
    src/CORE/AppPaths.cpp
    src/CORE/AppScreens.cpp
    src/CORE/AppSessions.cpp
    src/CORE/AppSettings.cpp
    src/CORE/InUse.cpp
    src/CORE/Main.cpp
    src/CORE/MediaWatch.cpp
    src/CORE/ParamPath.cpp
    src/CORE/Parameters.cpp
    src/CORE/Png.cpp
    src/CORE/Sha256.cpp
    src/CORE/StallWatch.cpp
    # CTRLR
    src/CTRLR/CtrlrView.cpp
    src/CTRLR/EvolverLink.cpp
    src/CTRLR/EvolverView.cpp
    src/CTRLR/OdysseyLink.cpp
    src/CTRLR/SynthPatches.cpp
    src/CTRLR/SynthPresets.cpp
    # DRONE
    src/DRONE/Additive.cpp
    src/DRONE/Drone.cpp
    src/DRONE/DroneView.cpp
    src/DRONE/PartialsPanel.cpp
    src/DRONE/Swarmatron.cpp
    src/DRONE/SwarmatronPanel.cpp
    src/DRONE/ThermalPicture.cpp
    # DRUMS
    src/DRUMS/BellPanel.cpp
    src/DRUMS/DrumModelPanels.cpp
    src/DRUMS/DrumParams.cpp
    src/DRUMS/DrumPresets.cpp
    src/DRUMS/DrumSynth.cpp
    src/DRUMS/DrumSynthView.cpp
    src/DRUMS/Groove.cpp
    src/DRUMS/MachineTrackView.cpp
    src/DRUMS/MidiTrackView.cpp
    src/DRUMS/ParamLocks.cpp
    src/DRUMS/RackDrum.cpp
    src/DRUMS/Sequencer.cpp
    src/DRUMS/SequencerView.cpp
    src/DRUMS/Track.cpp
    src/DRUMS/X0xView.cpp
    # GAME
    src/GAME/ArcadeGame.cpp
    src/GAME/ArcadeSynth.cpp
    src/GAME/ArcadeView.cpp
    # LOOP
    src/LOOP/LoopCell.cpp
    src/LOOP/LoopFiles.cpp
    src/LOOP/LoopRecorder.cpp
    src/LOOP/Looper.cpp
    src/LOOP/LooperView.cpp
    src/LOOP/Slicer.cpp
    src/LOOP/SlicerView.cpp
    # MIDI
    src/MIDI/LiveKeys.cpp
    src/MIDI/LivePlay.cpp
    src/MIDI/MidiClockIn.cpp
    src/MIDI/MidiDecoder.cpp
    src/MIDI/MidiHub.cpp
    src/MIDI/MidiMonitor.cpp
    src/MIDI/MidiPortWatch.cpp
    src/MIDI/MidiThru.cpp
    src/MIDI/SeqInputs.cpp
    src/MIDI/VoiceMidiOut.cpp
    # MIX
    src/MIX/ChannelMixer.cpp
    src/MIX/ExternalDevices.cpp
    src/MIX/ExternalInserts.cpp
    src/MIX/ExternalLoop.cpp
    src/MIX/MixerLink.cpp
    src/MIX/MixerView.cpp
    src/MIX/MxrControl.cpp
    src/MIX/MxrView.cpp
    src/MIX/RoutingView.cpp
    src/MIX/StripPresets.cpp
    src/MIX/Tascam.cpp
    # MOD
    src/MOD/CoreModView.cpp
    src/MOD/ModEngine.cpp
    src/MOD/ModMatrix.cpp
    src/MOD/ModSources.cpp
    src/MOD/ModView.cpp
    src/MOD/XyPad.cpp
    src/MOD/XyPadView.cpp
    # NETWORK
    src/NETWORK/NetClient.cpp
    src/NETWORK/Network.cpp
    # NOTES
    src/NOTES/Arp1601View.cpp
    src/NOTES/ArpStrip.cpp
    src/NOTES/DarkTime.cpp
    src/NOTES/DarkTimeView.cpp
    src/NOTES/Hive.cpp
    src/NOTES/HivePlayer.cpp
    src/NOTES/HiveView.cpp
    src/NOTES/KeyArp.cpp
    src/NOTES/KeyStrip.cpp
    src/NOTES/KeyTrigger.cpp
    src/NOTES/NoteRecorder.cpp
    src/NOTES/NoteRoutes.cpp
    src/NOTES/NoteSources.cpp
    src/NOTES/NotesView.cpp
    src/NOTES/RecordStrip.cpp
    src/NOTES/Schaltwerk.cpp
    src/NOTES/SchaltwerkView.cpp
    src/NOTES/Seq1601.cpp
    src/NOTES/SeqRecord.cpp
    src/NOTES/StepSeq.cpp
    # POLY
    src/POLY/PolySeq.cpp
    src/POLY/PolySeqView.cpp
    src/POLY/PolyView.cpp
    # ROLL
    src/ROLL/NoteLinks.cpp
    src/ROLL/NoteSampler.cpp
    src/ROLL/RollNotes.cpp
    src/ROLL/RollTools.cpp
    src/ROLL/RollView.cpp
    src/ROLL/SynthPattern.cpp
    src/ROLL/SynthPlayer.cpp
    # SAMPLER
    src/SAMPLER/SamplePacks.cpp
    src/SAMPLER/SamplerView.cpp
    src/SAMPLER/SfzEngine.cpp
    # SESSION
    src/SESSION/Prefs.cpp
    src/SESSION/Session.cpp
    src/SESSION/SessionDialog.cpp
    src/SESSION/SessionStore.cpp
    # TRANSPORT
    src/TRANSPORT/Clock.cpp
    src/TRANSPORT/ClockFollower.cpp
    src/TRANSPORT/PositionBar.cpp
    src/TRANSPORT/Transport.cpp
    src/TRANSPORT/TransportBar.cpp
    # UI
    src/UI/DeviceIcons.cpp
    src/UI/GlDraw.cpp
    src/UI/IdCheck.cpp
    src/UI/MenuBar.cpp
    src/UI/PlaceholderView.cpp
    src/UI/TabGroupView.cpp
    src/UI/Theme.cpp
    src/UI/Widgets/BipolarSlider.cpp
    src/UI/Widgets/Button.cpp
    src/UI/Widgets/Choice.cpp
    src/UI/Widgets/Common.cpp
    src/UI/Widgets/DeviceTabs.cpp
    src/UI/Widgets/Fader.cpp
    src/UI/Widgets/Glitch.cpp
    src/UI/Widgets/Group.cpp
    src/UI/Widgets/Hardware.cpp
    src/UI/Widgets/HexIconButton.cpp
    src/UI/Widgets/HexOptions.cpp
    src/UI/Widgets/HexPetal.cpp
    src/UI/Widgets/HexSlider.cpp
    src/UI/Widgets/HexStep.cpp
    src/UI/Widgets/IconButton.cpp
    src/UI/Widgets/Keyboard.cpp
    src/UI/Widgets/Knob.cpp
    src/UI/Widgets/Neon.cpp
    src/UI/Widgets/Overlay.cpp
    src/UI/Widgets/PanelSlider.cpp
    src/UI/Widgets/PanelSwitch.cpp
    src/UI/Widgets/PathPicker.cpp
    src/UI/Widgets/Slider.cpp
    src/UI/Widgets/Stepper.cpp
    src/UI/Widgets/Text.cpp
    src/UI/Widgets/Touch.cpp
    # VJ
    src/VJ/HwH264.cpp
    src/VJ/OscSender.cpp
    src/VJ/Streamer.cpp
    src/VJ/VideoCapture.cpp
    src/VJ/VideoControl.cpp
    src/VJ/VideoView.cpp
)

# The synth protocol and parameter table are shared with the odyssey firmware
# rather than copied, so ids and wire formats cannot drift. Those headers are
# plain constants and inline code, with no SDK dependency. The container build
# mounts the firmware at /odyssey; a plain host build sees it as a sibling.
if(EXISTS /odyssey/include/Proto.hpp)
    set(ODYSSEY_INCLUDE /odyssey/include)
else()
    set(ODYSSEY_INCLUDE ${CMAKE_SOURCE_DIR}/../limbs/odyssey/include)
endif()
# The Evolver's parameter table and SysEx code likewise come from its firmware's tree.
if(EXISTS /evolver/include/ProgramSpec.hpp)
    set(EVOLVER_INCLUDE /evolver/include)
else()
    set(EVOLVER_INCLUDE ${CMAKE_SOURCE_DIR}/../limbs/evolver/include)
endif()
# ... and the mixer's parameters and SysEx
if(EXISTS /mixer/include/MixerSpec.hpp)
    set(MIXER_INCLUDE /mixer/include)
else()
    set(MIXER_INCLUDE ${CMAKE_SOURCE_DIR}/mixer/include)
endif()
# A header is named with its unit, "MIX/MixerView.hpp", or bare from inside the unit. src/CELLS holds cell/, what
# the cells are built against ("cell/Abi.hpp").
target_include_directories(twonk PRIVATE src src/CELLS ${ODYSSEY_INCLUDE} ${EVOLVER_INCLUDE} ${MIXER_INCLUDE})
target_sources(twonk PRIVATE ${EVOLVER_INCLUDE}/../src/SysEx.cpp ${EVOLVER_INCLUDE}/../src/Params.cpp)

# Open303 (Robin Schmidt, MIT): the TB-303 voice and its acid sequencer, as a submodule. The
# 2009 code takes <climits> and <cstring> for granted, which today's headers no longer drag
# in, so they are forced in for its files rather than the submodule being edited.
file(GLOB OPEN303_SOURCES ${CMAKE_SOURCE_DIR}/third_party/open303/Source/DSPCode/*.cpp)
target_sources(twonk PRIVATE ${OPEN303_SOURCES})
set_source_files_properties(${OPEN303_SOURCES} PROPERTIES COMPILE_OPTIONS "-include;climits;-include;cstring;-w")
target_include_directories(twonk PRIVATE ${CMAKE_SOURCE_DIR}/third_party/open303/Source/DSPCode)
# nlohmann/json (header only): sessions, presets, the net client, the streamer
target_include_directories(twonk SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/third_party/json)
# the cells' panel scripts (CellUi) run on libctrlr's Lua, which ctrlr::static carries
target_include_directories(twonk SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/third_party/lua)
target_compile_options(twonk PRIVATE -Wall -Wextra)
target_link_libraries(twonk PRIVATE imgui audio_backends liquidsfz chipemu ctrlr::static PkgConfig::JPEG PkgConfig::DBUS)
# the crash and stall backtraces (StallWatch) name the functions they pass through
target_link_options(twonk PRIVATE -rdynamic)

# The cells: plugins as processes of their own, which the core starts, feeds through shared memory
# and restarts (src/CELLS/cell/Abi.hpp, CellHost). Each is built into cells/ next to the binary,
# where CellHost::defaultPath looks for it.
add_library(cell_runtime STATIC cells/runtime/Cell.cpp)
target_include_directories(cell_runtime PUBLIC ${CMAKE_SOURCE_DIR}/cells/runtime ${CMAKE_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR}/src/CELLS)
target_compile_options(cell_runtime PRIVATE -Wall -Wextra)
target_link_libraries(cell_runtime PUBLIC Threads::Threads)

# twonk_cell(<name> SOURCES ... [UI <panel.json>] [LUA <panel.lua> [LUA_LIB <kit.lua>] [LUA_DATA <tables.lua>]] [PRESETS <presets.txt>]): a cell program in cells/,
# its panel files carried in sections of its own (.twonk.ui, .twonk.lua; cells/runtime/Sections.S)
# that the core reads from the file. Either may be left out, or both (scripture/brain/cells.md).
# LUA_LIB (cells/runtime/neon.lua, the neon panels' kit) and LUA_DATA go in front of the Lua, in one chunk with it.
function(twonk_cell name)
    cmake_parse_arguments(CELL "RACK" "UI;LUA;LUA_LIB;LUA_DATA;PRESETS" "SOURCES" ${ARGN})
    set(sections ${CMAKE_SOURCE_DIR}/cells/runtime/Sections.S)
    add_executable(${name} ${CELL_SOURCES} ${sections})
    target_link_libraries(${name} PRIVATE cell_runtime)
    target_compile_options(${name} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra -O2>)
    set_target_properties(${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/cells)
    set(embedded)
    if(CELL_RACK)   # its panel has a rack strip: the two kits it is drawn with
        set(CELL_LUA_LIB cells/runtime/neon.lua)
        target_compile_definitions(${name} PRIVATE CELL_UI_LUA_RACK="${CMAKE_SOURCE_DIR}/cells/runtime/rack.lua")
        list(APPEND embedded ${CMAKE_SOURCE_DIR}/cells/runtime/rack.lua)
    endif()
    if(CELL_UI)
        get_filename_component(CELL_UI ${CELL_UI} ABSOLUTE)
        target_compile_definitions(${name} PRIVATE CELL_UI_JSON="${CELL_UI}")
        list(APPEND embedded ${CELL_UI})
    endif()
    if(CELL_LUA)
        get_filename_component(CELL_LUA ${CELL_LUA} ABSOLUTE)
        target_compile_definitions(${name} PRIVATE CELL_UI_LUA="${CELL_LUA}")
        list(APPEND embedded ${CELL_LUA})
    endif()
    if(CELL_PRESETS)
        get_filename_component(CELL_PRESETS ${CELL_PRESETS} ABSOLUTE)
        target_compile_definitions(${name} PRIVATE CELL_PRESETS="${CELL_PRESETS}")
        list(APPEND embedded ${CELL_PRESETS})
    endif()
    if(CELL_LUA_DATA)
        get_filename_component(CELL_LUA_DATA ${CELL_LUA_DATA} ABSOLUTE)
        target_compile_definitions(${name} PRIVATE CELL_UI_LUA_DATA="${CELL_LUA_DATA}")
        list(APPEND embedded ${CELL_LUA_DATA})
    endif()
    if(CELL_LUA_LIB)
        get_filename_component(CELL_LUA_LIB ${CELL_LUA_LIB} ABSOLUTE)
        target_compile_definitions(${name} PRIVATE CELL_UI_LUA_LIB="${CELL_LUA_LIB}")
        list(APPEND embedded ${CELL_LUA_LIB})
    endif()
    # .incbin is not followed by the dependency scan: name the files, so an edit rebuilds
    if(embedded)
        set_property(SOURCE ${sections} APPEND PROPERTY OBJECT_DEPENDS ${embedded})
    endif()
    add_dependencies(twonk ${name})
endfunction()

# the core's own inserts, as cells: the EQ and the compressor are the channel strip's sources,
# the DRIVE's models the odyssey firmware's own (so the insert and the board's per-voice drive
# are one implementation) and the Pro-One's Tone Bender
# FILTER: the LADDER (JUCE's) with the POLIVOKS (from its circuit) and va-filter's SALLEN-KEY and SVF
# (GPL-3.0, so this program is too) and the 303s' filter (Open303's, above); its Lua only shows the chosen model's values
twonk_cell(filter SOURCES cells/filter/main.cpp cells/filter/LadderFilter.cpp cells/filter/VaFilter.cpp
           third_party/open303/Source/DSPCode/rosic_TeeBeeFilter.cpp third_party/open303/Source/DSPCode/rosic_OnePoleFilter.cpp
           RACK LUA cells/filter/panel.lua PRESETS cells/filter/presets.txt)
target_include_directories(filter PRIVATE ${CMAKE_SOURCE_DIR}/cells/filter)
target_include_directories(filter SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/third_party/open303/Source/DSPCode)
twonk_cell(eq SOURCES cells/eq/main.cpp src/AUDIO/Equalizer.cpp RACK LUA cells/eq/panel.lua PRESETS cells/eq/presets.txt)
twonk_cell(comp SOURCES cells/comp/main.cpp src/AUDIO/Compressor.cpp RACK LUA cells/comp/panel.lua PRESETS cells/comp/presets.txt)
twonk_cell(drive SOURCES cells/drive/main.cpp src/AUDIO/ToneBender.cpp ${ODYSSEY_INCLUDE}/../src/Drive.cpp
           RACK LUA cells/drive/panel.lua PRESETS cells/drive/presets.txt)
target_include_directories(drive PRIVATE ${ODYSSEY_INCLUDE})
twonk_cell(plate SOURCES cells/plate/main.cpp cells/plate/Plate.cpp RACK LUA cells/plate/panel.lua PRESETS cells/plate/presets.txt)
target_include_directories(plate PRIVATE ${CMAKE_SOURCE_DIR}/cells/plate)

# stardust_lpd: the STARDUST inserts (koswir's emulation of Arguru's Stardust 1.5.1, MIT)
twonk_cell(stardust_lpd SOURCES cells/stardust_lpd/main.cpp
           RACK LUA cells/stardust_lpd/panel.lua PRESETS cells/stardust_lpd/presets.txt)
target_include_directories(stardust_lpd PRIVATE ${CMAKE_SOURCE_DIR}/cells/stardust_lpd)
twonk_cell(alienator SOURCES cells/alienator/main.cpp cells/alienator/Alienator.cpp RACK LUA cells/alienator/panel.lua PRESETS cells/alienator/presets.txt)
target_include_directories(alienator PRIVATE ${CMAKE_SOURCE_DIR}/cells/alienator)
twonk_cell(vacmod SOURCES cells/vacmod/main.cpp cells/vacmod/VacMod.cpp RACK LUA cells/vacmod/panel.lua PRESETS cells/vacmod/presets.txt)
target_include_directories(vacmod PRIVATE ${CMAKE_SOURCE_DIR}/cells/vacmod)
twonk_cell(tube2k2m SOURCES cells/tube2k2m/main.cpp cells/tube2k2m/Tube2k2m.cpp RACK LUA cells/tube2k2m/panel.lua PRESETS cells/tube2k2m/presets.txt)
target_include_directories(tube2k2m PRIVATE ${CMAKE_SOURCE_DIR}/cells/tube2k2m)
twonk_cell(spring SOURCES cells/spring/main.cpp cells/spring/Spring.cpp RACK LUA cells/spring/panel.lua PRESETS cells/spring/presets.txt)
target_include_directories(spring PRIVATE ${CMAKE_SOURCE_DIR}/cells/spring)
# the ACID page's synths, as cells (cells/runtime/Instrument.hpp). The core links their sources as
# well, for the tables of their controls; it runs them only here
twonk_cell(proone SOURCES cells/proone/main.cpp src/ACID/ProOne.cpp src/ACID/ProOneBoard.cpp src/NOTES/StepSeq.cpp src/AUDIO/ToneBender.cpp)
set_source_files_properties(src/ACID/ProOneBoard.cpp PROPERTIES COMPILE_OPTIONS "-O3")   # 192 kHz: a tenth of a core on the Pi
twonk_cell(wasp SOURCES cells/wasp/main.cpp src/ACID/Wasp.cpp src/NOTES/StepSeq.cpp)
twonk_cell(pif SOURCES cells/pif/main.cpp src/ACID/Pif.cpp src/NOTES/StepSeq.cpp)
twonk_cell(laika SOURCES cells/laika/main.cpp src/ACID/Laika.cpp src/NOTES/StepSeq.cpp)
twonk_cell(lama SOURCES cells/lama/main.cpp src/ACID/Lama.cpp src/NOTES/StepSeq.cpp)
# the LOOP page's SLICER (after INTERSECT, GPL-3.0): its kit in the shared memory, cell/Slicer.hpp
twonk_cell(slicer SOURCES cells/slicer/main.cpp)
# the NOTES page's sequencers, as cells (cells/runtime/SeqProcessor.hpp): one process for each on the page.
# The core has them too: they are its model of what the panel shows, and it plays a stretch itself
# when a cell is late with it
twonk_cell(seq1601 SOURCES cells/seq1601/main.cpp src/NOTES/Seq1601.cpp src/NOTES/KeyTrigger.cpp)
twonk_cell(schaltwerk SOURCES cells/schaltwerk/main.cpp src/NOTES/Schaltwerk.cpp src/NOTES/Seq1601.cpp src/NOTES/KeyTrigger.cpp)
target_include_directories(schaltwerk SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/third_party/json)
twonk_cell(hive SOURCES cells/hive/main.cpp src/NOTES/HivePlayer.cpp src/NOTES/Hive.cpp src/NOTES/Seq1601.cpp src/NOTES/KeyTrigger.cpp)
twonk_cell(darktime SOURCES cells/darktime/main.cpp src/NOTES/DarkTime.cpp src/NOTES/StepSeq.cpp src/CORE/Parameters.cpp src/NOTES/Seq1601.cpp src/NOTES/KeyTrigger.cpp)
twonk_cell(bbd SOURCES cells/bbd/main.cpp cells/bbd/BucketBrigade.cpp RACK LUA cells/bbd/panel.lua PRESETS cells/bbd/presets.txt)
target_include_directories(bbd PRIVATE ${CMAKE_SOURCE_DIR}/cells/bbd)
twonk_cell(drop SOURCES cells/drop/main.cpp cells/drop/DropShifter.cpp RACK LUA cells/drop/panel.lua PRESETS cells/drop/presets.txt)
target_include_directories(drop PRIVATE ${CMAKE_SOURCE_DIR}/cells/drop)

# The DRUMSYNTH models, a cell each (cell/Drum.hpp, cells/runtime/Drum.hpp): ATTACK and BLAST are
# the core's own RackDrum and BlastDrum, their settings made from the parameters as DrumModels.hpp
# says, the same mapping the core used to play them with.
twonk_cell(rackattack SOURCES cells/rackattack/main.cpp src/DRUMS/RackDrum.cpp src/DRUMS/DrumParams.cpp)
twonk_cell(blast SOURCES cells/blast/main.cpp src/DRUMS/BlastDrum.cpp src/DRUMS/RackDrum.cpp src/DRUMS/DrumParams.cpp)
target_link_libraries(blast PRIVATE chipemu)   # ymfm's OPL3 (only that is pulled out of the archive)

# GEONKICK: geonkick's percussion synthesis, vendored under cells/geonkick/upstream. It is GPL-3.0,
# so it is built into this cell's own process and NOTHING of it goes near the twonk target: read
# cells/geonkick/README.md before moving any of it. (Not the only GPL code in the tree: chipemu
# above carries reSIDfp, GPL-2.0-or-later, and the core links that one statically.)
file(GLOB GEONKICK_DSP ${CMAKE_SOURCE_DIR}/cells/geonkick/upstream/*.c)
twonk_cell(geonkick SOURCES cells/geonkick/main.cpp cells/geonkick/Geonkick.cpp ${GEONKICK_DSP})
target_include_directories(geonkick PRIVATE
    ${CMAKE_SOURCE_DIR}/cells/geonkick ${CMAKE_SOURCE_DIR}/cells/geonkick/upstream
    ${CMAKE_SOURCE_DIR}/cells/geonkick/upstream/quamplex_dsp_tools)
# one instrument, as upstream's own "Geonkick Single" plugin builds it: a cell plays one
target_compile_definitions(geonkick PRIVATE GEONKICK_SINGLE)
# upstream's own C, compiled as upstream wrote it: its warnings are not ours to answer
set_source_files_properties(${GEONKICK_DSP} PROPERTIES COMPILE_OPTIONS "-w;-O2")

# WEIRDDRUMS: a drum voice ported from dfilaretti/WeirdDrums (MIT). Upstream is a JUCE plugin, so
# none of it is vendored: cells/weirddrums is ours, written against the same signal path.
twonk_cell(weirddrums SOURCES cells/weirddrums/main.cpp cells/weirddrums/WeirdDrums.cpp)
target_include_directories(weirddrums PRIVATE ${CMAKE_SOURCE_DIR}/cells/weirddrums)
# BELL: hergezod/Nijimon-Bell's 808 cowbell (MIT), its engine vendored unchanged in cells/nijimonbell/upstream
twonk_cell(nijimonbell SOURCES cells/nijimonbell/main.cpp cells/nijimonbell/NijimonBell.cpp
           cells/nijimonbell/upstream/dsp/CowbellEngine.cpp cells/nijimonbell/upstream/dsp/CowbellVoice.cpp)
target_include_directories(nijimonbell PRIVATE ${CMAKE_SOURCE_DIR}/cells/nijimonbell ${CMAKE_SOURCE_DIR}/cells/nijimonbell/upstream)
# MESH: ours, a physically modelled percussion voice (modes and a waveguide mesh)
twonk_cell(meshdrum SOURCES cells/meshdrum/main.cpp cells/meshdrum/MeshDrum.cpp)
target_include_directories(meshdrum PRIVATE ${CMAKE_SOURCE_DIR}/cells/meshdrum)
set_source_files_properties(cells/meshdrum/MeshDrum.cpp PROPERTIES COMPILE_OPTIONS "-O3")
# ACOUSTIC: ours, a real kit's drums resynthesised from the modes and noise measured on it (tools/acousticdrum)
twonk_cell(acousticdrum SOURCES cells/acousticdrum/main.cpp cells/acousticdrum/AcousticDrum.cpp)
target_include_directories(acousticdrum PRIVATE ${CMAKE_SOURCE_DIR}/cells/acousticdrum)
set_source_files_properties(cells/acousticdrum/AcousticDrum.cpp PROPERTIES COMPILE_OPTIONS "-O3")
twonk_cell(grains SOURCES cells/grains/main.cpp cells/grains/Granulator.cpp RACK LUA cells/grains/panel.lua PRESETS cells/grains/presets.txt)
target_include_directories(grains PRIVATE ${CMAKE_SOURCE_DIR}/cells/grains)
twonk_cell(tresonator SOURCES cells/tresonator/main.cpp cells/tresonator/Resonator.cpp RACK LUA cells/tresonator/panel.lua PRESETS cells/tresonator/presets.txt)
target_include_directories(tresonator PRIVATE ${CMAKE_SOURCE_DIR}/cells/tresonator)
twonk_cell(glitch SOURCES cells/glitch/main.cpp cells/glitch/Glitcher.cpp cells/alienator/Alienator.cpp cells/bbd/BucketBrigade.cpp
           cells/spring/Spring.cpp cells/drop/DropShifter.cpp src/AUDIO/ToneBender.cpp ${ODYSSEY_INCLUDE}/../src/Drive.cpp RACK LUA cells/glitch/panel.lua PRESETS cells/glitch/presets.txt)
target_include_directories(glitch PRIVATE ${CMAKE_SOURCE_DIR}/cells/glitch ${CMAKE_SOURCE_DIR}/cells/alienator ${CMAKE_SOURCE_DIR}/cells/bbd
                           ${CMAKE_SOURCE_DIR}/cells/spring ${CMAKE_SOURCE_DIR}/cells/drop ${ODYSSEY_INCLUDE})

# TUNER: a guitar and bass tuner, its panel in GLITCH's pixels
twonk_cell(tuner SOURCES cells/tuner/main.cpp cells/tuner/Detector.cpp RACK LUA cells/tuner/panel.lua PRESETS cells/tuner/presets.txt)
target_include_directories(tuner PRIVATE ${CMAKE_SOURCE_DIR}/cells/tuner)

# RESONATOR: Mutable Instruments Rings (MIT) as stevelittlefish/unracked-vst's Resonator plays it,
# GPL-3.0-or-later like OPENRIG, so nothing of it goes near the twonk target (cells/resonator/README.md).
# Rings' own code is built as upstream builds it: TEST (stmlib's portable code), its printfs shimmed out.
set(RINGS ${CMAKE_SOURCE_DIR}/cells/resonator/upstream)
set(RINGS_SOURCES ${RINGS}/rings/dsp/fm_voice.cc ${RINGS}/rings/dsp/part.cc ${RINGS}/rings/dsp/resonator.cc ${RINGS}/rings/dsp/string.cc
    ${RINGS}/rings/dsp/string_synth_part.cc ${RINGS}/rings/resources.cc ${RINGS}/stmlib/dsp/units.cc ${RINGS}/stmlib/dsp/atan.cc
    ${RINGS}/stmlib/utils/random.cc)
twonk_cell(resonator SOURCES cells/resonator/main.cpp ${RINGS_SOURCES} ${RINGS}/mb/mb_resample.cpp RACK LUA cells/resonator/panel.lua PRESETS cells/resonator/presets.txt)
target_include_directories(resonator SYSTEM PRIVATE ${RINGS} ${RINGS}/mb)
target_compile_definitions(resonator PRIVATE TEST)
target_compile_options(resonator PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-include ${RINGS}/mb/mb_shim.h>)
set_source_files_properties(${RINGS_SOURCES} ${RINGS}/mb/mb_resample.cpp PROPERTIES COMPILE_OPTIONS "-w")

# COMB: NULL JSFX's comb filter (MIT), its engine unchanged under cells/comb/upstream
twonk_cell(comb SOURCES cells/comb/main.cpp RACK LUA cells/comb/panel.lua PRESETS cells/comb/presets.txt)
# DELAY: a digital delay of up to 40 s with four filtered taps, in time with the clock
twonk_cell(delay SOURCES cells/delay/main.cpp RACK LUA cells/delay/panel.lua PRESETS cells/delay/presets.txt)
# RIOT: a compressor for drums, with its own dirt; ENDLESS: a sustainer that holds a note's partials
twonk_cell(riot SOURCES cells/riot/main.cpp RACK LUA cells/riot/panel.lua PRESETS cells/riot/presets.txt)
twonk_cell(endless SOURCES cells/endless/main.cpp RACK LUA cells/endless/panel.lua PRESETS cells/endless/presets.txt)
# PS-101: the Eventide Instant Phaser, from its manual and schematic; its rack face in Lua
twonk_cell(ps101 SOURCES cells/ps101/main.cpp RACK LUA cells/ps101/panel.lua PRESETS cells/ps101/presets.txt)
# METASONIX: the TX-1, TX-2, TM-1 and TM-7 tube units as netlists solved sample by sample; -O3, which
# halves the solver's cost (tools/metasonix checks them against ngspice)
twonk_cell(metasonix SOURCES cells/metasonix/main.cpp cells/metasonix/Net.cpp cells/metasonix/Boards.cpp RACK LUA cells/metasonix/panel.lua PRESETS cells/metasonix/presets.txt)
set_source_files_properties(cells/metasonix/main.cpp cells/metasonix/Net.cpp cells/metasonix/Boards.cpp PROPERTIES COMPILE_OPTIONS "-O3")
target_include_directories(comb PRIVATE ${CMAKE_SOURCE_DIR}/cells/comb/upstream)

# COMP3630 and BBE362: lemus's circuits of the Alesis 3630 and the BBE 362 (AGPL-3.0), so as with
# OPENRIG nothing of them goes near the twonk target (cells/comp3630/README.md); -O3 as upstream builds them
foreach(unit "comp3630;a3630;unit.cpp;oversampler.cpp" "bbe362;bbe362;unit.cpp;oversampler.cpp;xr1071.cpp")
    list(POP_FRONT unit name core)
    set(upstream ${CMAKE_SOURCE_DIR}/cells/${name}/upstream)
    list(TRANSFORM unit PREPEND ${upstream}/${core}/core/)
    twonk_cell(${name} SOURCES cells/${name}/main.cpp ${unit} RACK LUA cells/${name}/panel.lua PRESETS cells/${name}/presets.txt)
    target_include_directories(${name} PRIVATE ${upstream})
    set_source_files_properties(cells/${name}/main.cpp ${unit} PROPERTIES COMPILE_OPTIONS "-O3")
endforeach()

# QUADRAVERB: lemus's Alesis QuadraVerb Plus (AGPL-3.0) running the unit's own firmware, which is not in the
# repository: the cell is built when the ROM is in its folder, and left out, with a word about it, when not
# (cells/ROMS.md). Its slot is in the list either way, and plays dry without the program.
function(twonk_rom ok cell file sha1)
    set(${ok} OFF PARENT_SCOPE)
    if(NOT EXISTS ${CMAKE_SOURCE_DIR}/${file})
        message(WARNING "the ${cell} cell is left out: it needs ${file} (brain/cells/ROMS.md)")
        return()
    endif()
    file(SHA1 ${CMAKE_SOURCE_DIR}/${file} found)
    if(NOT found STREQUAL sha1)
        message(WARNING "the ${cell} cell is left out: ${file} is not the ROM it needs (SHA-1 ${found}, not ${sha1}; brain/cells/ROMS.md)")
        return()
    endif()
    set(${ok} ON PARENT_SCOPE)
endfunction()
# looked for again at every build, so that a ROM put there later is found without configuring by hand
file(GLOB CELL_ROMS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/cells/*/rom/*)
twonk_rom(QUADRAVERB_ROM_OK quadraverb cells/quadraverb/rom/qvv203.bin 5f97c5cb6b209643bed6ec4046662c87c317a9ee)
if(QUADRAVERB_ROM_OK)
    set(QV ${CMAKE_SOURCE_DIR}/cells/quadraverb/upstream/qv/core)
    set(QV_SOURCES cells/quadraverb/main.cpp ${QV}/unit.cpp ${QV}/board.cpp ${QV}/dasp24.cpp ${QV}/i8031.cpp)
    twonk_cell(quadraverb SOURCES ${QV_SOURCES} cells/quadraverb/Rom.S
               RACK LUA cells/quadraverb/panel.lua LUA_DATA cells/quadraverb/programs.lua PRESETS cells/quadraverb/presets.txt)
    target_include_directories(quadraverb PRIVATE ${CMAKE_SOURCE_DIR}/cells/quadraverb/upstream)
    target_compile_definitions(quadraverb PRIVATE QUADRAVERB_ROM="${CMAKE_SOURCE_DIR}/cells/quadraverb/rom/qvv203.bin")
    set_source_files_properties(${QV_SOURCES} PROPERTIES COMPILE_OPTIONS "-O3")
endif()

# TR707: lemus's Roland TR-707 (AGPL-3.0), its sound board alone; the samples are Roland's, in four ROMs
set(T7 ${CMAKE_SOURCE_DIR}/cells/tr707)
set(TR707_OK ON)
foreach(rom "ic34;fd2bfe67d4d03d2b2134aa7feebe9167c44b1f8d" "ic35;5cc866f345906d817147ae2a61bc36d7be926511"
            "ic19;965e23ad71e1f95d56307fa67272725dff46ba67" "ic22;6c7c0f002ed66e4ccf182a4538d9bb239623ac43")
    list(POP_FRONT rom chip sum)
    twonk_rom(one tr707 cells/tr707/rom/tr707_${chip}.bin ${sum})
    if(NOT one)
        set(TR707_OK OFF)
    endif()
endforeach()
if(TR707_OK)
    file(GLOB T7_SOURCES CONFIGURE_DEPENDS ${T7}/upstream/tr707/core/*.cpp)
    twonk_cell(tr707 SOURCES cells/tr707/main.cpp ${T7_SOURCES} cells/tr707/Rom.S LUA cells/tr707/panel.lua LUA_LIB cells/runtime/neon.lua)
    set_target_properties(tr707 PROPERTIES CXX_STANDARD 20)
    target_include_directories(tr707 PRIVATE ${T7}/upstream)
    set_source_files_properties(cells/tr707/Rom.S PROPERTIES COMPILE_OPTIONS "-Wa,-I${T7}/rom"
                                OBJECT_DEPENDS "${T7}/rom/tr707_ic34.bin;${T7}/rom/tr707_ic35.bin;${T7}/rom/tr707_ic19.bin;${T7}/rom/tr707_ic22.bin")
    set_source_files_properties(cells/tr707/main.cpp ${T7_SOURCES} PROPERTIES COMPILE_OPTIONS "-O3")
endif()

# HR16B and R100: lemus's Alesis HR-16:B and Kawai R-100 (AGPL-3.0), their sound boards alone, likewise
set(HR16B_ROMS "u16;2f57fdd02f9b2146a551370a74cab1fa800145ab" "u15;46b32a3ab2fbad67fb4566f607f578a2e9defd63")
set(R100_ROMS "u24;5894b4cb03e17a5aa8c2b0c9b1b3d9285009a1c3")
set(HR16B_CORE hr16/core)
set(R100_CORE r100/core)
foreach(id hr16b r100)
    string(TOUPPER ${id} ID)
    set(ok ON)
    set(roms)
    foreach(rom ${${ID}_ROMS})
        if(rom MATCHES "^u[0-9]+$")
            set(chip ${rom})
        else()
            twonk_rom(one ${id} cells/${id}/rom/${id}_${chip}.bin ${rom})
            list(APPEND roms ${CMAKE_SOURCE_DIR}/cells/${id}/rom/${id}_${chip}.bin)
            if(NOT one)
                set(ok OFF)
            endif()
        endif()
    endforeach()
    if(ok)
        set(at ${CMAKE_SOURCE_DIR}/cells/${id})
        file(GLOB core CONFIGURE_DEPENDS ${at}/upstream/${${ID}_CORE}/*.cpp)
        twonk_cell(${id} SOURCES cells/${id}/main.cpp ${core} cells/${id}/Rom.S LUA cells/${id}/panel.lua LUA_LIB cells/runtime/neon.lua)
        set_target_properties(${id} PROPERTIES CXX_STANDARD 20)
        target_include_directories(${id} PRIVATE ${at}/upstream)
        set_source_files_properties(cells/${id}/Rom.S PROPERTIES COMPILE_OPTIONS "-Wa,-I${at}/rom" OBJECT_DEPENDS "${roms}")
        set_source_files_properties(cells/${id}/main.cpp ${core} PROPERTIES COMPILE_OPTIONS "-O3")
    endif()
endforeach()

# MACHINA: our own drum models, tuned against the Machinedrum (tools/mdref); the resampler is lemus's (AGPL-3.0)
twonk_cell(machina SOURCES cells/machina/main.cpp LUA cells/machina/panel.lua LUA_LIB cells/runtime/neon.lua)
set_target_properties(machina PROPERTIES CXX_STANDARD 20)
target_include_directories(machina PRIVATE cells/r100/upstream)
set_source_files_properties(cells/machina/main.cpp PROPERTIES COMPILE_OPTIONS "-O3")

# RY30: lemus's Yamaha RY30 (AGPL-3.0), its tone generator alone; what the unit's firmware tells it for each voice is
# written down here, by a program that runs the firmware on the machine that builds (cells/ry30/capture)
set(RY ${CMAKE_SOURCE_DIR}/cells/ry30)
set(RY30_OK ON)
foreach(rom "prog;b7e00547c73b626ba2b775168cacc80ec2b5933b" "xj293a0;896fe53da12590f3f0bbd002f85721bc2c820f8f" "xj294b0;54610aabb4b8ad1ccc826665034e7d98671ea1ee")
    list(POP_FRONT rom chip sum)
    twonk_rom(one ry30 cells/ry30/rom/ry30_${chip}.bin ${sum})
    if(NOT one)
        set(RY30_OK OFF)
    endif()
endforeach()
find_program(BUILD_CXX NAMES g++ c++ clang++ PATHS /usr/bin NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH DOC "A C++ compiler for the machine that builds")
if(RY30_OK AND NOT BUILD_CXX)
    message(WARNING "ry30 is left out: its voices are written down by a program for the machine that builds, and there is no compiler for that")
    set(RY30_OK OFF)
endif()
if(RY30_OK)
    set(RY_CORE ${RY}/upstream/ry30/core)
    set(RY_ROMS ${RY}/rom/ry30_prog.bin ${RY}/rom/ry30_xj293a0.bin ${RY}/rom/ry30_xj294b0.bin)
    set(RY_OUT ${CMAKE_BINARY_DIR}/ry30)
    file(MAKE_DIRECTORY ${RY_OUT})
    file(GLOB RY_HEADERS CONFIGURE_DEPENDS ${RY_CORE}/*.h)
    set(RY_CAPTURE ${RY}/capture/capture.cpp ${RY_CORE}/machine.cpp ${RY_CORE}/board.cpp ${RY_CORE}/tg.cpp ${RY_CORE}/analog.cpp ${RY_CORE}/hd6303y.cpp)
    add_custom_command(OUTPUT ${RY_OUT}/capture DEPENDS ${RY_CAPTURE} ${RY_HEADERS} ${RY}/Voices.hpp
                       COMMAND ${BUILD_CXX} -std=c++20 -O2 -w -I${RY}/upstream -o ${RY_OUT}/capture ${RY_CAPTURE} VERBATIM)
    add_custom_command(OUTPUT ${RY_OUT}/ry30_voices.bin DEPENDS ${RY_OUT}/capture ${RY_ROMS}
                       COMMAND ${RY_OUT}/capture ${RY_ROMS} ${RY_OUT}/ry30_voices.bin VERBATIM)
    add_custom_target(ry30_voices DEPENDS ${RY_OUT}/ry30_voices.bin)
    set(RY_SOURCES cells/ry30/main.cpp ${RY_CORE}/tg.cpp ${RY_CORE}/analog.cpp)
    twonk_cell(ry30 SOURCES ${RY_SOURCES} cells/ry30/Rom.S LUA cells/ry30/panel.lua LUA_LIB cells/runtime/neon.lua)
    add_dependencies(ry30 ry30_voices)
    set_target_properties(ry30 PROPERTIES CXX_STANDARD 20)
    target_include_directories(ry30 PRIVATE ${RY}/upstream)
    set_source_files_properties(cells/ry30/Rom.S PROPERTIES COMPILE_OPTIONS "-Wa,-I${RY}/rom;-Wa,-I${RY_OUT}" OBJECT_DEPENDS "${RY_ROMS};${RY_OUT}/ry30_voices.bin")
    set_source_files_properties(${RY_SOURCES} PROPERTIES COMPILE_OPTIONS "-O3")
endif()

# LEX224: Lexicon's 224 and 224XL on Cineol-X's engine. That has no licence, so none of it is here: it is a git
# submodule (cells/lex224/README.md). What it plays is made of the
# units' ROMs by bank.sh, once, on the machine that builds, and kept beside them
set(LEX ${CMAKE_SOURCE_DIR}/cells/lex224)
set(LEX224_OK ON)
set(LEX_ROMS_224)
set(LEX_ROMS_XL)
foreach(rom "v44_rom1;6b23629297af5863ca8b7ef456e5a087c7bc4775" "v44_rom2;15421bb724dd625aebbb9b02cab3835c1a5f819a" "v44_rom3;3bf78fb40a388ae460880bedaa57981fde6d1a81"
            "v44_rom4;39edc38eefac7151033daec040fd50f8734d336f" "v44_rom5;bb3f20cfd5f14be7d5b7da5b472f63daa0b3d501"
            "xl_v821_nvs1;94e0412945af672f81d92524c374a05805283a71" "xl_v821_nvs2;2ffc01e0db79bf9cfeba8ab7072ae044e19851ab" "xl_v821_nvs3;91be5ab71a8b147c69751e1bf4a4008a7a5e8943"
            "xl_v821_nvs4;456ed0a2975d3086f8c90be83784fd25ccfa72fa" "xl_v821_nvs5;edd589c88d70795831e4ab7e81f72f4ebe3b7e02" "xl_v821_nvs6;711d9944162618688105a5f44fb8a1f1031d235d"
            "xl_v821_nvs7;7e8db6ab5d493db82d0e315d2be44279de16ad1b" "xl_v821_nvs8;248bc9c09d10612eb0eb08aa6c24e7ceaffc9cb0" "xl_v821_sbc1;78b67ffb57abb9056f8258cd5cb5dbc0f5dfd5f2"
            "xl_v821_sbc2;8b31b125448a261960c48f3ab9e03ae1ee76b514" "xl_v821_sbc3;4cb6f166eaff7d624aa1265e2aecc53324f0e207")
    list(POP_FRONT rom chip sum)
    if(chip MATCHES "^xl_")
        set(file rom/l224${chip}.bin)
        list(APPEND LEX_ROMS_XL ${LEX}/${file})
    else()
        set(file rom/l224_${chip}.bin)
        list(APPEND LEX_ROMS_224 ${LEX}/${file})
    endif()
    twonk_rom(one lex224 cells/lex224/${file} ${sum})
    if(NOT one)
        set(LEX224_OK OFF)
    endif()
endforeach()
if(LEX224_OK AND NOT EXISTS ${LEX}/upstream/deps/reflexion/emulator)
    message(WARNING "lex224 is left out: its engine is a submodule that is not here (brain/cells/lex224/README.md)")
    set(LEX224_OK OFF)
endif()
if(LEX224_OK AND NOT BUILD_CXX)
    message(WARNING "lex224 is left out: its programs are written down by a program for the machine that builds, and there is no compiler for that")
    set(LEX224_OK OFF)
endif()
if(LEX224_OK)
    add_custom_command(OUTPUT ${LEX}/rom/lex224.bank DEPENDS ${LEX_ROMS_224} COMMAND ${LEX}/bank.sh 224 ${BUILD_CXX} VERBATIM)
    add_custom_command(OUTPUT ${LEX}/rom/lex224xl.bank DEPENDS ${LEX_ROMS_XL} COMMAND ${LEX}/bank.sh xl ${BUILD_CXX} VERBATIM)
    add_custom_target(lex224_banks DEPENDS ${LEX}/rom/lex224.bank ${LEX}/rom/lex224xl.bank)
    twonk_cell(lex224 SOURCES cells/lex224/main.cpp ${LEX}/upstream/native-hall/core/hall.cpp cells/lex224/Rom.S
               RACK LUA cells/lex224/panel.lua LUA_DATA cells/lex224/pages.lua PRESETS cells/lex224/presets.txt)
    add_dependencies(lex224 lex224_banks)
    set_target_properties(lex224 PROPERTIES CXX_STANDARD 20)
    target_include_directories(lex224 SYSTEM PRIVATE ${LEX}/upstream)
    # its arithmetic is checked against the hardware's without fused operations; upstream leaves out <cmath>
    set_source_files_properties(cells/lex224/main.cpp ${LEX}/upstream/native-hall/core/hall.cpp PROPERTIES COMPILE_OPTIONS "-O3;-w;-ffp-contract=off;-include;cmath")
    set_source_files_properties(cells/lex224/Rom.S PROPERTIES COMPILE_OPTIONS "-Wa,-I${LEX}/rom" COMPILE_DEFINITIONS "LEX224_BANK=\"lex224.bank\";LEX224_XL_BANK=\"lex224xl.bank\""
                                OBJECT_DEPENDS "${LEX}/rom/lex224.bank;${LEX}/rom/lex224xl.bank")
endif()

# KORGM1: lemus's Korg M1 (AGPL-3.0) running the instrument's own OS; what its battery RAM holds with the factory sounds
# in it is made here, by that OS, on the machine that builds (cells/korgm1/capture)
set(M1 ${CMAKE_SOURCE_DIR}/cells/korgm1)
set(KORGM1_OK ON)
set(M1_ROMS)
foreach(rom "m1_ic32.bin;2b96e054a08bf1091310d9367e35fbcf52003a80" "m1_ic23.bin;8df016ae172904eb94bc782a054bd783878c6f75" "m1_ic30.bin;4759e8918961f080f2607d8213a789c7a81228d0"
            "m1_ic36.bin;964fd245e46b4adf63b9b03b0490117b6df5e272" "m1_ic37.bin;aa339c0972662d38773cdb533ceb0feb30b62eda" "m1_ic38.bin;d2ecd6e7a8fdf6b52fc083628b92233a13db8198"
            "m1_ic39.bin;6cbbd8421f777f3d39644474daac2b15f9636810" "m1_ic40.bin;aa5a99ac697d673cf758eae323cbaeca0bb6f243" "m1_ic41.bin;6952b5b8c2a72c3a515444f1d1841dc27fadd62a"
            "m1_ic42.bin;9bda08cf5bddb733f203ed2f6622f18d9635d575" "m1_ic43.bin;bf87f16fa6af1a3076c19c12901b02cbefac3fce" "M1preld.syx;e806bfdd9f4e6e29101414ef74a15172a32fd06c")
    list(POP_FRONT rom file sum)
    twonk_rom(one korgm1 cells/korgm1/rom/${file} ${sum})
    list(APPEND M1_ROMS ${M1}/rom/${file})
    if(NOT one)
        set(KORGM1_OK OFF)
    endif()
endforeach()
if(KORGM1_OK AND NOT BUILD_CXX)
    message(WARNING "korgm1 is left out: its factory sounds are taken in by a program for the machine that builds, and there is no compiler for that")
    set(KORGM1_OK OFF)
endif()
if(KORGM1_OK)
    set(M1_CORE ${M1}/upstream/korgm1/core)
    set(M1_OUT ${CMAKE_BINARY_DIR}/korgm1)
    file(MAKE_DIRECTORY ${M1_OUT})
    file(GLOB M1_HEADERS CONFIGURE_DEPENDS ${M1_CORE}/*.h ${M1_CORE}/nec/*)
    set(M1_UNIT ${M1_CORE}/machine.cpp ${M1_CORE}/board.cpp ${M1_CORE}/tg.cpp ${M1_CORE}/vdf.cpp ${M1_CORE}/mde.cpp ${M1_CORE}/v50.cpp ${M1_CORE}/nec/nec.cpp)
    set(M1_CAPTURE ${M1}/capture/capture.cpp ${M1_CORE}/preload.cpp ${M1_UNIT})
    add_custom_command(OUTPUT ${M1_OUT}/capture DEPENDS ${M1_CAPTURE} ${M1_HEADERS}
                       COMMAND ${BUILD_CXX} -std=c++20 -O2 -w -I${M1}/upstream -o ${M1_OUT}/capture ${M1_CAPTURE} VERBATIM)
    add_custom_command(OUTPUT ${M1_OUT}/m1_ram.bin DEPENDS ${M1_OUT}/capture ${M1_ROMS}
                       COMMAND ${M1_OUT}/capture ${M1}/rom/m1_ic32.bin ${M1}/rom/m1_ic23.bin ${M1}/rom/M1preld.syx ${M1_OUT}/m1_ram.bin VERBATIM)
    add_custom_target(korgm1_ram DEPENDS ${M1_OUT}/m1_ram.bin)
    add_library(korgm1_engine STATIC ${M1_UNIT})
    set_target_properties(korgm1_engine PROPERTIES CXX_STANDARD 20)
    target_include_directories(korgm1_engine SYSTEM PUBLIC ${M1}/upstream)
    target_compile_options(korgm1_engine PRIVATE -O3 -w)
    twonk_cell(korgm1 SOURCES cells/korgm1/main.cpp cells/korgm1/Rom.S LUA cells/korgm1/panel.lua LUA_LIB cells/runtime/neon.lua LUA_DATA cells/korgm1/programs.lua)
    add_dependencies(korgm1 korgm1_ram)
    set_target_properties(korgm1 PROPERTIES CXX_STANDARD 20)
    target_link_libraries(korgm1 PRIVATE korgm1_engine)
    set_source_files_properties(cells/korgm1/main.cpp PROPERTIES COMPILE_OPTIONS "-O3")
    set_source_files_properties(cells/korgm1/Rom.S PROPERTIES COMPILE_OPTIONS "-Wa,-I${M1}/rom;-Wa,-I${M1_OUT}" OBJECT_DEPENDS "${M1_ROMS};${M1_OUT}/m1_ram.bin")
endif()

# VIRUSC: lemus's Access Virus C (AGPL-3.0) on dsp56300's DSP56300 (GPL-3.0), running the instrument's own firmware
twonk_rom(VIRUSC_ROM_OK virusc cells/virusc/rom/virus_c.bin 4c34546889d90522a8d85300c471f18339f88f72)
if(VIRUSC_ROM_OK)
    set(VC ${CMAKE_SOURCE_DIR}/cells/virusc)
    set(VC_CORE ${VC}/upstream/virusc/core)
    file(GLOB_RECURSE VC_SOURCES CONFIGURE_DEPENDS ${VC_CORE}/*.cpp)
    add_library(virusc_engine STATIC ${VC_SOURCES})
    set_target_properties(virusc_engine PROPERTIES CXX_STANDARD 17)
    target_include_directories(virusc_engine SYSTEM PUBLIC ${VC}/upstream ${VC_CORE}/dsp56300 ${VC_CORE}/dsp56300/asmjit/src)
    target_compile_definitions(virusc_engine PUBLIC ASMJIT_STATIC DSP56300_DEBUGGER=0)
    target_compile_options(virusc_engine PRIVATE -O3 -w -fconstexpr-loop-limit=10000000 $<$<STREQUAL:${CMAKE_SYSTEM_PROCESSOR},aarch64>:-mno-outline-atomics>)
    twonk_cell(virusc SOURCES cells/virusc/main.cpp cells/virusc/Rom.S LUA cells/virusc/panel.lua LUA_LIB cells/runtime/neon.lua LUA_DATA cells/virusc/programs.lua)
    target_link_libraries(virusc PRIVATE virusc_engine)
    set_source_files_properties(cells/virusc/main.cpp PROPERTIES COMPILE_OPTIONS "-O3")
    set_source_files_properties(cells/virusc/Rom.S PROPERTIES COMPILE_OPTIONS "-Wa,-I${VC}/rom" OBJECT_DEPENDS ${VC}/rom/virus_c.bin)
endif()

# VALVE: a synthesizer of vacuum tubes, its tubes and other parts read from files (cells/valve/tubes, copied beside the
# cells when it first runs); their equations are the METASONIX cell's
twonk_cell(valve SOURCES cells/valve/main.cpp cells/valve/Tubes.S LUA cells/valve/panel.lua LUA_LIB cells/runtime/neon.lua LUA_DATA cells/valve/presets.lua)
set_target_properties(valve PROPERTIES CXX_STANDARD 20)
target_include_directories(valve PRIVATE ${CMAKE_SOURCE_DIR}/cells/valve ${CMAKE_SOURCE_DIR}/cells/metasonix)
file(GLOB VALVE_TUBES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/cells/valve/tubes/*)
set_source_files_properties(cells/valve/main.cpp PROPERTIES COMPILE_OPTIONS "-O3")
set_source_files_properties(cells/valve/Tubes.S PROPERTIES COMPILE_OPTIONS "-Wa,-I${CMAKE_SOURCE_DIR}/cells/valve/tubes" OBJECT_DEPENDS "${VALVE_TUBES}")

# PRO-600: six voices of the Pro-One's board (src/ACID/ProOneBoard.cpp, as the ACID page's) as a Prophet-600
twonk_cell(pro600 SOURCES cells/pro600/main.cpp src/ACID/ProOneBoard.cpp LUA cells/pro600/panel.lua LUA_LIB cells/runtime/neon.lua LUA_DATA cells/pro600/presets.lua)
set_target_properties(pro600 PROPERTIES CXX_STANDARD 20)
target_include_directories(pro600 PRIVATE ${CMAKE_SOURCE_DIR}/cells/pro600)
set_source_files_properties(cells/pro600/main.cpp PROPERTIES COMPILE_OPTIONS "-O3")

# DEXED: a DX7, on Dexed's engine (GPL-3.0; cells/dexed/upstream/VERSION.txt)
file(GLOB DEXED_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/cells/dexed/upstream/source/*.cpp ${CMAKE_SOURCE_DIR}/cells/dexed/upstream/source/*/*.cpp ${CMAKE_SOURCE_DIR}/cells/dexed/upstream/source/*/*.cc)
add_library(dexed_engine STATIC ${DEXED_SOURCES})
set_target_properties(dexed_engine PROPERTIES CXX_STANDARD 20)
target_include_directories(dexed_engine SYSTEM PUBLIC ${CMAKE_SOURCE_DIR}/cells/dexed/upstream/source ${CMAKE_SOURCE_DIR}/cells/dexed/shims/include)
target_compile_options(dexed_engine PRIVATE -O3 -w)
twonk_cell(dexed SOURCES cells/dexed/main.cpp cells/dexed/Voices.S LUA cells/dexed/panel.lua LUA_LIB cells/runtime/neon.lua LUA_DATA cells/dexed/algorithms.lua)
set_target_properties(dexed PROPERTIES CXX_STANDARD 20)
target_link_libraries(dexed PRIVATE dexed_engine)
set_source_files_properties(cells/dexed/main.cpp PROPERTIES COMPILE_OPTIONS "-O3")
set_source_files_properties(cells/dexed/Voices.S PROPERTIES COMPILE_OPTIONS "-Wa,-I${CMAKE_SOURCE_DIR}/cells/dexed/voices" OBJECT_DEPENDS ${CMAKE_SOURCE_DIR}/cells/dexed/voices/builtin.bin)

# modular: the 99€ page's rack, every module and cable in one program
twonk_cell(modular SOURCES cells/modular/main.cpp cells/modular/fv1/upstream/engine.cpp cells/modular/fv1/upstream/spinasm.cpp LUA cells/modular/panel.lua LUA_LIB cells/runtime/neon.lua LUA_DATA cells/modular/patches.lua)
set_target_properties(modular PROPERTIES CXX_STANDARD 20)
set_source_files_properties(cells/modular/main.cpp cells/modular/fv1/upstream/engine.cpp PROPERTIES COMPILE_OPTIONS "-O3")
target_include_directories(modular SYSTEM PRIVATE cells/modular/fv1/upstream)
target_link_libraries(modular PRIVATE ${CMAKE_DL_LIBS})
# its Faust modules' sources, to copy from for a version of one's own (scripture/brain/cells/modular.md)
file(GLOB RACK_FAUST CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/cells/modular/faust/*.dsp ${CMAKE_SOURCE_DIR}/cells/modular/faust/*.lib)
add_custom_command(TARGET modular POST_BUILD COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/cells/faust
                   COMMAND ${CMAKE_COMMAND} -E copy_if_different ${RACK_FAUST} ${CMAKE_BINARY_DIR}/cells/faust
                   COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/cells/modular/faust/faustfilters ${CMAKE_BINARY_DIR}/cells/faust/faustfilters)
# the modules that are folders (Own.hpp): examples; the user's own are in cells/99E, which is never written here
add_custom_command(TARGET modular POST_BUILD
                   COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/cells/modular/examples ${CMAKE_BINARY_DIR}/cells/99E-examples)

# JD990: gearmulator's Roland JD-990 (GPL-3.0) running the instrument's own firmware, which is not in the
# repository either: left out without it, as QUADRAVERB is. Its waves are in more ROMs: the JD-990's own three
# (known by their MD5, as upstream knows them), or the JD-800's three, which have the first 108 of the 195
# waves, or none, and then the instrument is silent but for its effects (cells/jd990/rom/README.md).
twonk_rom(JD990_ROM_OK jd990 cells/jd990/rom/jd990_v105.bin 9e74c6e8b22b26e4427830487ca5074bdd2bd352)
if(JD990_ROM_OK)
    set(JD ${CMAKE_SOURCE_DIR}/cells/jd990)
    # upstream's code: as it came, C++20, and on the brain with its compiler for the two effects chips' programs
    # (asmjit); elsewhere they are interpreted
    file(GLOB_RECURSE JD_SOURCES CONFIGURE_DEPENDS ${JD}/upstream/*.cpp)
    list(FILTER JD_SOURCES EXCLUDE REGEX "jit_x64_")
    if(NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "aarch64")
        list(FILTER JD_SOURCES EXCLUDE REGEX "/asmjit/")
    endif()
    add_library(jd990_engine STATIC ${JD_SOURCES})
    set_target_properties(jd990_engine PROPERTIES CXX_STANDARD 20)
    target_include_directories(jd990_engine SYSTEM PUBLIC ${JD}/upstream ${JD}/upstream/ronaldo ${JD}/upstream/framework ${JD}/upstream/cpu
                               ${JD}/upstream/cpu/dsp56300/source ${JD}/upstream/cpu/dsp56300/source/asmjit/src)
    target_compile_options(jd990_engine PRIVATE -O3 -w)
    if(CMAKE_SYSTEM_PROCESSOR STREQUAL "aarch64")
        target_compile_definitions(jd990_engine PUBLIC ASMJIT_STATIC ASMJIT_NO_X86)
    else()
        target_compile_definitions(jd990_engine PUBLIC CHIPS_FORCE_NO_JIT=1)
    endif()
    target_link_libraries(jd990_engine PUBLIC Threads::Threads)
    twonk_cell(jd990 SOURCES cells/jd990/main.cpp cells/jd990/Rom.S
               LUA cells/jd990/panel.lua LUA_LIB cells/runtime/neon.lua LUA_DATA cells/jd990/programs.lua PRESETS cells/jd990/presets.txt)
    set_target_properties(jd990 PROPERTIES CXX_STANDARD 20)
    target_link_libraries(jd990 PRIVATE jd990_engine)
    set_source_files_properties(cells/jd990/main.cpp PROPERTIES COMPILE_OPTIONS "-O3")
    set(JD_ROMS JD990_FIRMWARE="${JD}/rom/jd990_v105.bin")
    set(JD_WAVES)
    foreach(set "990;jd990_wa.bin;f11ddecc8638b7c384170b79c58c035b;jd990_wb.bin;15f7111543fa9e5686a1e5cbd329d63e;jd990_wc.bin;68aba5ad943a52b00dcb1d3491a3bc0b"
                "800;roland_jd800_waverom1.bin;b32877ac0fd4f900891b96481e423c8c;roland_jd800_waverom2.bin;735ee0c95e9f32c86e8ac2e0efe1336e;roland_jd800_waverom3.bin;a8ef41761da9ed100c436ea516ae947c")
        list(POP_FRONT set which a ha b hb c hc)
        set(good ON)
        foreach(one "${a};${ha}" "${b};${hb}" "${c};${hc}")
            list(POP_FRONT one file sum)
            set(found missing)
            if(EXISTS ${JD}/rom/${file})
                file(MD5 ${JD}/rom/${file} found)
                if(NOT found STREQUAL sum)
                    message(WARNING "cells/jd990/rom/${file} is not the ROM jd990 can use (MD5 ${found}, not ${sum}; brain/cells/jd990/rom/README.md)")
                endif()
            endif()
            if(NOT found STREQUAL sum)
                set(good OFF)
            endif()
        endforeach()
        if(good AND NOT JD_WAVES)
            set(JD_WAVES ${which})
            list(APPEND JD_ROMS JD990_WAVES_A="${JD}/rom/${a}" JD990_WAVES_B="${JD}/rom/${b}" JD990_WAVES_C="${JD}/rom/${c}")
        endif()
    endforeach()
    if(JD_WAVES)
        message(STATUS "jd990: with the waves of the JD-${JD_WAVES}'s ROMs")
    else()
        message(WARNING "jd990 has no waves and will be silent: they are in more ROMs (brain/cells/jd990/rom/README.md)")
    endif()
    set_source_files_properties(cells/jd990/Rom.S PROPERTIES COMPILE_DEFINITIONS "${JD_ROMS}" OBJECT_DEPENDS "${CELL_ROMS}")
endif()

# OPENRIG: the three distortion pedals of Siryu6/openrig-fx, ported from its Rust. GPL-3.0-or-later,
# so as with GEONKICK nothing of it goes near the twonk target (cells/openrig/README.md).
twonk_cell(openrig SOURCES cells/openrig/main.cpp cells/openrig/Pedals.cpp cells/openrig/Dsp.cpp RACK LUA cells/openrig/panel.lua PRESETS cells/openrig/presets.txt)
target_include_directories(openrig PRIVATE ${CMAKE_SOURCE_DIR}/cells/openrig)

# SHER: sunskiefer/SHER's dual filterbank, its engine vendored under cells/sher/upstream. PolyForm
# NONCOMMERCIAL: not free software, and not for a Twonk that is sold. It stays in this cell's own
# process and nothing of it goes near the twonk target (cells/sher/README.md).
twonk_cell(sher SOURCES cells/sher/main.cpp cells/sher/upstream/sher_dsp.c RACK LUA cells/sher/panel.lua LUA_DATA cells/sher/presets.lua PRESETS cells/sher/presets.txt)
target_include_directories(sher PRIVATE ${CMAKE_SOURCE_DIR}/cells/sher/upstream)
set_source_files_properties(${CMAKE_SOURCE_DIR}/cells/sher/upstream/sher_dsp.c PROPERTIES COMPILE_OPTIONS "-w;-O2")

if(CMAKE_SYSTEM_PROCESSOR STREQUAL "aarch64")
    # The core's CPU: the Pi 4's Cortex-A72. ARMv8.0 with CRC like the A53 of the Pi 3 it was
    # tuned for before, so the code runs on either; only the scheduling is the A72's. (An RK3588
    # board would take cortex-a76.cortex-a55.) The cells' shared memory needs no LSE atomics: no
    # word there is ever read-modified-written (src/CELLS/cell/Abi.hpp).
    set(TWONK_CPU "cortex-a72" CACHE STRING "-mcpu for the aarch64 build")
    foreach(t twonk imgui audio_backends liquidsfz chipemu ctrlr_lua ctrlr_static cell_runtime stardust_lpd)
        target_compile_options(${t} PRIVATE -mcpu=${TWONK_CPU})
    endforeach()
endif()

# The UI fonts ship next to the binary (fonts/), found through SDL_GetBasePath(). Roboto is
# the default; the others are what SETTINGS > UI offers instead. The Proggy fonts are left
# out: they are bitmap faces drawn for 13 px and blur at the panel's sizes.
set(UI_FONTS Roboto-Medium.ttf Karla-Regular.ttf DroidSans.ttf Cousine-Regular.ttf)
set(UI_FONT_FILES)
foreach(font ${UI_FONTS})
    list(APPEND UI_FONT_FILES ${IMGUI_DIR}/misc/fonts/${font})
endforeach()
add_custom_command(TARGET twonk POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:twonk>/fonts
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${UI_FONT_FILES} $<TARGET_FILE_DIR:twonk>/fonts/)

install(TARGETS twonk RUNTIME DESTINATION bin)
install(FILES ${UI_FONT_FILES} DESTINATION bin/fonts)

