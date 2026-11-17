#pragma once

#include "Engine.hpp"
#include "View.hpp"

#include <array>
#include <string>
#include <vector>

class ExternalFx;
class Parameter;
class Parameters;
class SamplePacks;
class Sequencer;

/// @brief The MIXER screen: the input, a scrolling row of one strip per track, and the mix.
///
/// A strip has pan, its level with the fader's thumb riding in it, mute, solo and FX down the
/// side, and its name along the rest of the side. FX opens the effects page: two inserts, and the
/// sends to bus A and B. The input and mix strips show stereo peak and RMS bars plus peak, RMS, VU
/// and loudness as numbers, an FX button for their own inserts, and on the mix the buttons that
/// open the send buses.
class MixerView : public View {
public:
    /// @brief Construct over the engine it meters and the state its strips edit (none owned).
    MixerView(Engine& engine, Sequencer& sequencer, Parameters& params, SamplePacks& packs);

    const char* name() const override { return "MIX"; }
    const char* alias() const override { return "mixer"; }   ///< what --view and the scripts call it

    /// @brief Open an effects page: a track; bus b as trackCount + b; then the mix; then the input. -1 closes it.
    void openEffects(int target, int page = 0) { fxTarget = target; fxPage = page; }
    /// @brief The link to the effects stick, for the STARDUST page's status (not owned).
    void setExternal(const ExternalFx* link) { external = link; }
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

    void bind();                                               ///< @brief Find the parameters once.
    void drawStrip(int track, ImVec2 pos, ImVec2 size, float dt);  ///< @brief One track's strip.
    /// @brief The input or mix strip, laid out as a track's. @p holds has one entry per channel.
    /// @p effectsTarget is what its FX button opens; @p withBuses adds the send bus buttons.
    void drawBus(const char* id, const char* title, const Engine::BusLevels& bus, std::array<Hold, 2>& holds,
                 ImVec2 pos, ImVec2 size, float dt, int effectsTarget, bool withBuses);
    /// @brief Whether any insert of @p owner ("track.3", "bus.a", "master", "input") holds an effect.
    bool hasEffects(const std::string& owner) const;
    /// @brief The effects page of @ref fxTarget, over the whole view.
    void drawEffects(ImVec2 pos, ImVec2 size);
    /// @brief Whether any insert of @p owner runs the outboard Stardust.
    bool usesStardust(const std::string& owner) const;
    /// @brief The Stardust page: the plugin's 22 values in its five sections, and the link's state.
    void drawStardust(ImVec2 pos, ImVec2 size);
    /// @brief A channel strip page: the EQ (@p stage 0) or compressor (1) of a bus or the master.
    void drawStripStage(const std::string& owner, int stripOwner, int stage, ImVec2 pos, ImVec2 size);
    /// @brief How many insert slots of @p owner to list: up to the last effect, plus one empty slot.
    int visibleInserts(const std::string& owner) const;
    /// @brief The insert slots of @p owner as a list of @p rowH rows, scrolling when they overflow.
    void drawInsertList(const std::string& owner, ImVec2 pos, ImVec2 size, float rowH, float gap);
    /// @brief One insert slot of @p owner ("track.3", "bus.a") in the effects page.
    void drawInsert(const std::string& owner, int insert, ImVec2 pos, ImVec2 size);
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
    int fxTarget = -1;          ///< Effects page showing (see @ref openEffects), or -1.
    int fxPage = 0;             ///< Page of a bus's or the mix's effects: inserts, EQ, compressor.
    float reductionShown = 0.0f;///< Gain reduction on the meter, falling back slowly.
    const ExternalFx* external = nullptr;  ///< The effects stick's link, for its status.
};
