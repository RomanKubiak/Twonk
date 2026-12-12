#pragma once

#include "ChannelMixer.hpp"
#include "Engine.hpp"
#include "View.hpp"

#include <array>
#include <unordered_map>
#include <string>
#include <vector>

class ExternalFx;
class StripPresets;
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
    /// @brief The US-16x08: while it is there, an input strip's EQ and COMP are its hardware's.
    void setTascam(const class Tascam* t) { tascam = t; }
    /// @brief The US-16x08's hardware mix as console strips - the sixteen inputs' MON LEVEL, PAN
    ///        and MUTE with their meters, and the mix's - drawn as the mixer's own, the meters in
    ///        the monitor's teal (the ROUTING page's MONITOR MIXER).
    void drawMonitorMixer(ImVec2 pos, ImVec2 size);

    const char* name() const override { return "MIX"; }
    const char* alias() const override { return "mixer"; }   ///< what --view and the scripts call it

    /// @brief Open an effects page: a track; bus b as trackCount + b; then the mix; then the input. -1 closes it.
    void openEffects(int target) { fxTarget = target; }
    /// @brief The link to the effects stick, for the STARDUST page's status (not owned).
    void setExternal(const ExternalFx* link) { external = link; }
    /// @brief The strip preset library (not owned).
    void setPresets(StripPresets* library) { presets = library; }
    /// @brief The groups' names (ChannelMixer::groupTracks of them, "" for GROUP N; not owned).
    void setGroupNames(std::string* names) { groupNames = names; }
    /// @brief Open track @p track's console strip panels, or its presets page (launch options).
    void expandStrip(int track) { if (track >= 0) { expanded.assign(ChannelMixer::trackCount, false); expanded[static_cast<std::size_t>(track)] = true; } }
    void openPresets(int track) { presetTrack = track; presetName = "TRACK " + std::to_string(track + 1); }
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
    /// @brief One track as a console strip: trim and phase, pan, the four sends, FX and EXPAND,
    ///        solo and cut, its preset, and the fader. With EXPAND, its EQ to the left and its
    ///        compressor to the right. @p width is the strip's own, without the two panels.
    void drawConsoleStrip(int track, ImVec2 pos, float width, float height, float dt);
    /// @brief A console fader from @p y down to @p bottom: the LED meter of @p reading (when
    ///        @p metered), the slot and its cap for @p level, and the scale.
    void consoleFader(Parameter* level, const LevelMeter::Reading& reading, bool metered, Hold& hold, float x, float y, float w,
                      float bottom, float dt, bool monitor = false);
    std::array<Hold, 17> monitorHolds{};   ///< the monitor mixer's meters
    std::array<Hold, 4> outputStripHolds{};  ///< the output strips' meters
    /// @brief Output pair @p pair (OUT 1/2 ...) as a console strip: what feeds it, CUT, its fader
    ///        and the level of both its sides.
    void drawOutputStrip(int pair, ImVec2 pos, float width, float height, float dt);
    /// @brief The input or the mix as a console strip, beside the tracks' console strips.
    void drawConsoleBus(const char* id, const char* title, const Engine::BusLevels& bus, std::array<Hold, 2>& holds, ImVec2 pos,
                        ImVec2 size, float dt, int effectsTarget, bool withBuses);
    void drawEqPanel(int track, ImVec2 pos, ImVec2 size);    ///< @brief The console strip's EQ, expanded.
    void drawDynPanel(int track, ImVec2 pos, ImVec2 size);   ///< @brief ... and its compressor.
    /// @brief The strip presets page for @ref presetTrack: load one, or name and save this strip's.
    void drawPresets(ImVec2 pos, ImVec2 size);
    /// @brief A console knob bound to parameter @p id (0..1 over its range), its value from @p text.
    void consoleKnob(const char* id, const char* label, int style, ImVec2 pos, ImVec2 size, const char* text = nullptr, bool scale = true);
    /// @brief The group (0-based) track @p track is in, or -1.
    int groupOf(int track) const;
    /// @brief Whether group @p group's tracks are folded away behind its strip.
    bool folded(int group) const;
    bool grouping = false;          ///< GROUP on the mix strip: a tap on a strip's name picks it
    std::vector<bool> picked;       ///< the strips picked for NEW GROUP / UNGROUP
    int ungroupAsk = -1;            ///< the group whose UNGROUP was tapped once (a second tap dissolves it)
    std::string* groupNames = nullptr;   ///< see setGroupNames
    int groupPage = -1;             ///< the group whose page (its name, its colour) is open, or -1
    /// @brief Group @p group's colour, as its COLOUR says.
    ImU32 groupColourOf(int group) const;
    /// @brief Group @p group's name: its own, or "GROUP N".
    std::string groupName(int group) const;
    /// @brief The page of @ref groupPage: its name typed on the keys, and its colour.
    void drawGroupPage(ImVec2 pos, ImVec2 size);
    /// @brief A track's EQ (@p stage 0) or compressor (1) in its wide strip: ON and six small
    ///        knobs, and the compressor's gain reduction. @return its height.
    float drawStripSection(int track, int stage, ImVec2 pos, float width);
    /// @brief The input or mix strip, laid out as a track's. @p holds has one entry per channel.
    /// @p effectsTarget is what its FX button opens; @p withBuses adds the send bus buttons.
    void drawBus(const char* id, const char* title, const Engine::BusLevels& bus, std::array<Hold, 2>& holds,
                 ImVec2 pos, ImVec2 size, float dt, int effectsTarget, bool withBuses);
    /// @brief An effect value as a console knob, coloured by what it does (blue a frequency,
    ///        red a gain, white a time...) and bigger for an effect's main control (a filter's
    ///        cutoff, a drive's drive). @p steps > 1 rounds it to that many positions.
    /// @return the width it took.
    float fxKnob(const char* id, Parameter* value, const char* label, const char* text, ImVec2 pos, float height, int steps = 0,
                 float width = 0.0f);
    /// @brief Whether @p owner ("in.3") is an input strip the US-16x08's DSP processes now.
    bool hardwareStrip(const std::string& owner) const;
    /// @brief An input strip's hardware EQ (@p stage 0) or compressor and monitor mix (1).
    void drawHwStage(const std::string& owner, int stage, ImVec2 pos, ImVec2 size);
    const class Tascam* tascam = nullptr;
    float hwReductionShown = 0.0f;
    /// @brief Whether any insert of @p owner ("track.3", "bus.a", "master", "input") holds an effect.
    bool hasEffects(const std::string& owner) const;
    /// @brief The effects page of @ref fxTarget, over the whole view.
    void drawEffects(ImVec2 pos, ImVec2 size);
    /// @brief The page's PRE and POST meters: the strip's level before and after its inserts.
    void drawEffectsMeters(ImVec2 pos, ImVec2 size);
    /// @brief A Stardust unit's 22 values in its five sections, in two rows filling @p size:
    ///        an insert's own panel (one row when it is short).
    void drawStardustSections(int unit, ImVec2 pos, ImVec2 size);
    /// @brief Every STARDUST insert on a live strip, by unit: "<owner>.fxN" of each.
    std::array<std::vector<std::string>, 4> stardustHolders() const;
    /// @brief The lowest unit no insert but @p slot ("<owner>.fxN") holds and the host carries,
    ///        or -1 when there is none.
    int freeStardustUnit(const std::string& slot) const;
    /// @brief The notice that every unit is taken (see @ref stardustFull), over the whole view.
    void drawStardustFull(ImVec2 pos, ImVec2 size);
    bool stardustFull = false;   ///< A STARDUST insert was refused: every unit is in use.
    /// @brief How many insert slots of @p owner to list: up to the last effect, plus one empty slot.
    int visibleInserts(const std::string& owner) const;
    /// @brief The insert slots of @p owner as a list of @p rowH rows, scrolling when they overflow.
    void drawInsertList(const std::string& owner, ImVec2 pos, ImVec2 size, float rowH, float gap);
    /// @brief One insert slot of @p owner ("track.3", "bus.a") in the effects page.
    void drawInsert(const std::string& owner, int insert, ImVec2 pos, ImVec2 size);
    /// @brief Swap inserts @p a and @p b of @p owner (their effects and values), so the
    ///        processing order changes; the MOD page's routes on them follow.
    void swapInserts(const std::string& owner, int a, int b);
    /// @brief The ALIENATOR's panel, drawn after the pedal: its knobs round the mode selector, the
    ///        12-bit word's ring lit live, ORIENTATION, the rhythm's PERIOD. @p p "<owner>.fxN".
    void drawAlienator(const std::string& p, int slot, ImVec4 area);
    std::unordered_map<int, std::array<float, 12>> alienLeds;   ///< a ring's segments, decaying
    float alienDrag = 0.0f;                                      ///< the selector knob's drag, carried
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
    bool wideStrips = false;    ///< This frame's strips are wide enough for the console layout.
    std::vector<bool> expanded;  ///< Each track's console strip shows its EQ and compressor.
    StripPresets* presets = nullptr;   ///< see setPresets
    int presetTrack = -1;        ///< The track whose presets page is open, or -1.
    std::string presetName;      ///< The name being typed there.
    std::string presetChosen;    ///< The preset picked in the list (for DELETE).
    std::vector<float> trackReduction;   ///< Each track's compressor reduction as shown, falling back slowly.
    float reductionShown = 0.0f;///< Gain reduction on the meter, falling back slowly.
    std::array<float, ChannelMixer::slotCount> insertReductionShown{};   ///< an insert's reduction meter, held
    const ExternalFx* external = nullptr;  ///< The effects stick's link, for its status.
};
