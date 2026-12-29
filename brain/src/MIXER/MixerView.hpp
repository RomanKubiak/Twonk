#pragma once

#include "ChannelMixer.hpp"
#include "AUDIO/Engine.hpp"
#include "UI/View.hpp"

#include <functional>
#include <map>
#include <cstdlib>
#include <set>
#include <array>
#include <unordered_map>
#include <string>
#include <vector>

class CellRack;
class StripPresets;
class Parameter;
class Parameters;
class SamplePacks;
class Sequencer;

/// @file MixerView.hpp
/// @brief The MIX screen: the strips, their effects pages and the buses.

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
    void home() override { fxTarget = -1; }   ///< @brief The MIX tab tapped again: the mixer, its effects page closed.
    static int mixEffects();   ///< @brief The mix's target for @ref openEffects.
    /// @brief The link to the effects stick, for the STARDUST page's status (not owned).
    void setCells(CellRack* rack) { cells = rack; }
    void setExternals(class ExternalInserts* inserts) { externals = inserts; }   ///< @brief The EXTERNAL inserts, for their panels.
    /// @brief The strip preset library (not owned).
    void setPresets(StripPresets* library) { presets = library; }
    /// @brief The insert effects' presets, for the effect list (not owned).
    void setInsertPresets(class InsertPresets* library) { insertPresets = library; }
    /// @brief The groups' names (ChannelMixer::groupTracks of them, "" for GROUP N; not owned).
    void setGroupNames(std::string* names) { groupNames = names; }
    /// @brief Open track @p track's console strip panels, or its presets page (launch options).
    void expandStrip(int track) { if (track >= 0) { expanded.assign(ChannelMixer::trackCount, false); expanded[static_cast<std::size_t>(track)] = true; } }
    /// @brief Open insert slot @p slot's effect list (launch options), at the effect in it.
    void openEffectList(const std::string& slot) { pickSlot = slot, pickType = -2, pickSaving = false; }
    /// @brief Open track @p track's presets page (launch options); @p track from 0.
    void openPresets(int track) { presetTrack = track; presetName = "TRACK " + std::to_string(track + 1); }
    void draw(ImVec2 pos, ImVec2 size) override;
    /// @brief The glitch look (the strip screen's): neon on black, wider strips, bigger faders and buttons.
    void setGlitch(bool on) { glitchLook = on; }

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

    void drawBody(ImVec2 pos, ImVec2 size);
    bool glitchLook = false;
    void bind();                                               ///< @brief Find the parameters once.
    void drawStrip(int track, ImVec2 pos, ImVec2 size, float dt);  ///< @brief One track's strip.
    /// @brief One track as a console strip: trim and phase, pan, the four sends, FX and EXPAND,
    ///        solo and cut, its preset, and the fader. With EXPAND, its EQ to the left and its
    ///        compressor to the right. @p width is the strip's own, without the two panels.
    void drawConsoleStrip(int track, ImVec2 pos, float width, float height, float dt);
    /// @brief A console fader from @p y down to @p bottom: the LED meter of @p reading (when
    ///        @p metered), the slot and its cap for @p level, and the scale.
    void consoleFader(Parameter* level, const LevelMeter::Reading& reading, bool metered, Hold& hold, float x, float y, float w,
                      float bottom, float dt, bool monitor = false, ImU32 cap = 0xFFDEE4E4u);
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
    /// @brief The strip presets page for `presetTrack`: load one, or name and save this strip's.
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
    /// @brief The page of `groupPage`: its name typed on the keys, and its colour.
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
    /// @brief An EXTERNAL insert's panel: where it goes and comes back, its levels, MIX and round trip.
    void drawExternal(const std::string& prefix, ImVec2 pos, ImVec2 size);
    /// @brief The devices' page for @ref devicePage: put one in the slot, or name and keep the slot's settings.
    void drawDevices(ImVec2 pos, ImVec2 size);
    std::string devicePage;      ///< The insert slot whose devices' page is open ("track.2.fx1"), or "".
    std::string deviceName;      ///< The name being typed there.
    std::string deviceSaid;      ///< What came of the last button there.
    bool deviceShift = true;     ///< Its keys give capitals.
    class ExternalInserts* externals = nullptr;
    std::map<std::string, std::array<float, 2>> externalMeters;   ///< its levels as shown, falling
    CellRack* cells = nullptr;        ///< The cell effects, for their panels.

    /// @brief The effect list of @ref pickSlot: categories, their effects, an effect's presets.
    void drawEffectList(ImVec2 pos, ImVec2 size);
    /// @brief Put effect @p chosen in slot @p slot: a type (fx::), or past fx::typeCount one of the
    ///        devices on the desk, by its place in their list. Its cell starts from its defaults.
    void putEffect(const std::string& slot, int chosen);
    /// @brief Put type @p type in slot @p slot with @p values (a preset's: id, value; what it does
    ///        not name, its default). A cell already running there takes them now; one that starts
    ///        finds them waiting (Parameters::stash).
    void putPreset(const std::string& slot, int type, const std::vector<std::pair<std::string, float>>& values);
    /// @brief Slot @p slot's cell values that are not their defaults (id, value), for a preset.
    std::vector<std::pair<std::string, float>> cellValues(const std::string& slot) const;
    class InsertPresets* insertPresets = nullptr;
public:
    std::function<void()> openRouting;   ///< The ROUTING page brought up, for the EXTERNAL's ends.
private:
    /// @brief The slots whose effect shows its full view, not its rack strip; TWONK_FULL opens one (screenshots).
    std::set<std::string> fullView = [] {
        const char* slot = std::getenv("TWONK_FULL");
        return slot ? std::set<std::string>{slot} : std::set<std::string>{};
    }();
    std::string scrollTo;        ///< The slot the insert list is to scroll to (its view just opened), or "".
    std::string pickSlot;        ///< The insert slot whose effect list is open ("track.2.fx1"), or "".
    int pickCategory = 0;        ///< The category shown there.
    int pickType = -1;           ///< The effect whose presets are shown, or -1.
    bool pickSaving = false;     ///< Naming the slot's settings as a preset, on the keys.
    std::string pickName;        ///< That name.
    std::string pickSaid;        ///< What came of the last button there.
    bool pickShift = true;       ///< The keys give capitals.
    /// The preset last put in each slot, with its effect: shown under the effect's name while it is still in.
    std::map<std::string, std::pair<int, std::string>> slotPreset;
    /// What a slot's preset selector says: the preset its values are, or the one they come from and that they have
    /// been changed; looked at again at most a few times a second, when a value has moved.
    struct PresetSeen {
        std::uint64_t layout = ~std::uint64_t{0}, changes = ~std::uint64_t{0};
        int type = -1;
        double when = -10.0;
        std::vector<class Parameter*> values;   ///< the slot's, without what the ROUTING page patches
        std::string name;                       ///< "": the defaults
        bool changed = false;                   ///< not (any longer) as the preset has them
    };
    std::map<std::string, PresetSeen> presetSeen;
    const PresetSeen& seePreset(const std::string& slot, int type);
    /// @brief The presets of effect @p type as the lists show them: without a cell's own "Default", which DEFAULT is.
    std::vector<std::pair<std::string, int>> presetNames(int type) const;   ///< name, its place in InsertPresets::of
    /// @brief Put preset @p which of @ref presetNames in slot @p slot, -1 the defaults.
    void choosePreset(const std::string& slot, int type, int which);
    /// @brief The selector on an insert's ear, from @p pos down: the preset's name, < and >; and the list of them
    ///        in what is left of @p height, when that is enough.
    void drawPresetSelector(const std::string& slot, int type, ImVec2 pos, float width, float height);
};
