#pragma once

#include "Engine.hpp"
#include "View.hpp"

#include <array>
#include <string>
#include <vector>

class Parameter;
class Parameters;
class SamplePacks;
class Sequencer;

/// @brief The MIXER screen: the input's meters, one strip per drum track, and the mixdown's meters.
///
/// Eight strips show at a time: the sampler's tracks or the drum synth's. A track strip has its name, pan, a fader with a post-fader meter, mute and solo. The input and
/// mixdown strips show stereo peak and RMS bars plus peak, RMS, VU and momentary, short-term and
/// integrated loudness as numbers.
class MixerView : public View {
public:
    /// @brief Construct over the engine it meters and the state its strips edit (none owned).
    MixerView(Engine& engine, Sequencer& sequencer, Parameters& params, SamplePacks& packs);

    const char* name() const override { return "MIXER"; }
    void draw(ImVec2 pos, ImVec2 size) override;

private:
    /// @brief A meter's held peak and clip light, kept between frames.
    struct Hold {
        float level = 0.0f;         ///< Held peak, linear.
        float age = 0.0f;           ///< Seconds it has been held.
        std::uint32_t clips = 0;    ///< Clip count last seen.
        float clipAge = 99.0f;      ///< Seconds since the meter last clipped.
    };

    /// @brief One track's parameters.
    struct Strip {
        Parameter* machine = nullptr;  ///< Its machine (for the name and colours).
        Parameter* sound = nullptr;    ///< Its sound.
        Parameter* level = nullptr;    ///< Fader, in dB.
        Parameter* pan = nullptr;      ///< Pan, -1 to 1.
        Parameter* mute = nullptr;     ///< Mute.
        Parameter* solo = nullptr;     ///< Solo.
        Parameter* preset = nullptr;   ///< Its preset, on a drum synth track.
    };

    /// @brief The numbers shown on a bus strip, refreshed slower than the bars so they can be read.
    struct BusText {
        std::array<std::array<char, 16>, 6> values{};  ///< Peak, RMS, VU, M, S, I.
    };

    void bind();                                               ///< @brief Find the parameters once.
    void drawStrip(int track, ImVec2 pos, ImVec2 size, float dt);  ///< @brief One track's strip.
    /// @brief The input or mixdown strip. @p holds has one entry per channel.
    void drawBus(const char* id, const char* title, const Engine::BusLevels& bus, std::array<Hold, 2>& holds,
                 BusText& text, ImVec2 pos, ImVec2 size, float dt);
    /// @brief Bring a hold up to date and report whether the clip light is on.
    static bool updateHold(Hold& hold, float peak, std::uint32_t clips, float dt);

    Engine& engine;           ///< Metered engine (not owned).
    Sequencer& sequencer;     ///< Tracks (not owned).
    Parameters& params;       ///< Strip parameters (not owned).
    SamplePacks& packs;       ///< Names and colours (not owned).
    std::vector<Strip> strips;    ///< One per track.
    std::vector<Hold> trackHolds; ///< One per track.
    std::array<Hold, 2> inputHolds;   ///< Input left/right.
    std::array<Hold, 2> outputHolds;  ///< Mixdown left/right.
    BusText inputText;        ///< Input numbers.
    BusText outputText;       ///< Mixdown numbers.
    float textAge = 1.0f;     ///< Seconds since the numbers were refreshed.
    bool showDrumSynth = false;  ///< The strips show the drum synth's tracks.
};
