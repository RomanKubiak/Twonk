#pragma once

/// @file AppParts.hpp
/// @brief What the App*.cpp files share: their headers and a few small helpers. For them only.

#include "App.hpp"
#include "UI/GlDraw.hpp"
#include "SAMPLER/SampleCc.hpp"
#include "CELLS/CellPanelView.hpp"
#include "NOTES/NoteRecorder.hpp"
#include "ACID/PROONE/ProOneSession.hpp"
#include "MOD/ModEngine.hpp"
#include "ROLL/NoteSampler.hpp"
#include "UI/Widgets/Glitch.hpp"
#include "UI/Widgets/Touch.hpp"
#include "MIXER/ChannelMixer.hpp"
#include "DRUMS/DrumPresets.hpp"
#include "StallWatch.hpp"
#include "MIXER/Effects.hpp"
#include "CONTROL/MidiControl.hpp"
#include "MIDI/MidiNames.hpp"
#include "SESSION/Prefs.hpp"
#include "UI/Theme.hpp"
#include "ACID/TB303/Tb303.hpp"
#include "ACID/TB303/Tb303Bank.hpp"
#include "DRUMS/TrackParams.hpp"
#include "UI/Widgets/Button.hpp"
#include "UI/Widgets/Choice.hpp"
#include "UI/Widgets/Keyboard.hpp"
#include "MIDI/LiveKeys.hpp"
#include "imgui.h"
#include "imgui_impl_sdl2.h"
#include "imgui_impl_sdlrenderer2.h"
#include "imgui_internal.h"
#include "ProgramSpec.hpp"
#include <optional>
#include <algorithm>
#include <memory>
#include <unordered_map>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <thread>
#include <utility>

using namespace trackparams;


namespace appparts {

/// @brief The media folder for the one @p chosen ("" = @p dataDir, the app's data folder). One
///        that is not there - its drive not mounted - gives @p dataDir too, with @p missing set:
///        nothing is written into an empty mount point on the SD card.
inline std::string mediaFolder(const std::string& chosen, const std::string& dataDir, bool& missing)
{
    missing = false;
    if (chosen.empty())
        return dataDir;
    if (MediaWatch::usable(chosen))
        return chosen;
    missing = true;
    return dataDir;
}

/// @brief Whether @p dir holds a pack (a folder) at all.
inline bool holdsPacks(const std::filesystem::path& dir)
{
    std::error_code ec;
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_directory(ec))
            return true;
    return false;
}

/// @brief Millimetres one design pixel should be on a panel: a 34 px button is then about 9 mm,
///        a comfortable finger. The 5" panel cannot afford that (its 800x480 is the whole
///        layout), so its scale stops at what fits; a big monitor gets it, and with it the room.
constexpr float mmPerDesignPixel = 0.265f;

/// @brief The panel's own size, from its EDID: the scale that makes a design pixel
///        @ref mmPerDesignPixel on the monitor whose native mode is @p width x @p height, or 0
///        when no connected monitor has that native mode (a forced mode, a window).
inline float physicalScale(int width, int height)
{
    std::error_code ec;
    for (std::filesystem::directory_iterator it("/sys/class/drm", ec), end; !ec && it != end; it.increment(ec)) {
        std::ifstream file(it->path() / "edid", std::ios::binary);
        std::vector<unsigned char> e((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        if (e.size() < 128)
            continue;
        const unsigned char* d = e.data() + 54;   // the first detailed timing: the native mode
        const int w = d[2] | (d[4] & 0xF0) << 4;
        const int h = d[5] | (d[7] & 0xF0) << 4;
        const int mm = d[12] | (d[14] & 0xF0) << 4;
        if (w == width && h == height && mm > 0)
            return static_cast<float>(width) / static_cast<float>(mm) * mmPerDesignPixel;
    }
    return 0.0f;
}

/// @brief The UI scale for a screen of @p width x @p height: the panel's physical scale, but no
///        more than fits the 800x480 layout (a smaller panel keeps its whole layout), and never
///        below 0.75, where text would be too small to read.
inline float uiScaleFor(int width, int height)
{
    const float fit = std::min(width / Theme::designWidth, height / Theme::designHeight);
    const float physical = physicalScale(width, height);
    if (physical > 0.0f)
        return std::max(0.75f, std::min(fit, physical));
    // No size from the display (no EDID - a monitor forced on without hot-plug): a large one
    // is a desk monitor at about the HD design's density, so the design size rather than the
    // small panel's layout blown up to fill it.
    return width >= 1600 ? std::min(fit, 1.0f) : fit;
}
// MIDI CCs the sample engine listens on for live filter/envelope control (must match the _oncc
// numbers baked into the generated SFZ by samples/tools/build_packs.py and writeTrackSfz()).
/// @brief The controllers' numbers, by the shorter names used here.
constexpr int kCcRelease = samplecc::release, kCcReso = samplecc::reso, kCcAttack = samplecc::attack, kCcCutoff = samplecc::cutoff, kCcDecay = samplecc::decay, kCcSustain = samplecc::sustain;
/// Per-step hit level (amplitude) on sample tracks. writeTrackSfz() maps it with amplitude_oncc76
/// (defaulting to full) - the MIDI velocity is not used for level since it picks the variation.
constexpr int kCcLevel = samplecc::level;

/// The kit every track starts on: its machine, and each track's sound (matching Sequencer's demo pattern).
constexpr const char* defaultMachine = "tr808";
/// @brief By track, over again past the last: the pack sounds looked for in @ref defaultMachine.
constexpr const char* defaultSounds[] = {"kick", "snare", "clap", "closedhat", "openhat", "lotom", "hitom", "cowbell"};

constexpr auto engineRetryInterval = std::chrono::seconds(2);  ///< Between attempts to open the audio device.
constexpr int engineRetryLimit = 60;                           ///< Quick attempts before slowing down.
constexpr auto engineRetrySlowInterval = std::chrono::seconds(10);  ///< Between attempts after that.
constexpr auto audioStallLimit = std::chrono::milliseconds(1500);   ///< No audio this long: the device is gone.

/// @brief A normalized value in [0, 1] as a MIDI CC value.
inline int toCc(float normalized) { return samplecc::from(normalized); }

/// @brief A real/normalized parameter as a MIDI CC value in [0, 127].
inline int toCc(const Parameter& param) { return toCc(param.normalized()); }

}  // namespace appparts

using namespace appparts;
