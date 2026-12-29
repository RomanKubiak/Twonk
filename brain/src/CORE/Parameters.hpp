#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

/// @file Parameters.hpp
/// @brief Central, automatable parameter model shared by the UI and external control sources.

/// @brief Value type of a @ref Parameter.
enum class ParamKind { real, integer, boolean, option };

/// @brief What a parameter controls, for fast routing when a change is applied.
///
/// The applier (App) switches on @ref Parameter::role + @ref Parameter::index instead of parsing
/// the id string, so the UI, MIDI and I2C-HUI all funnel through one apply path.
enum class ParamRole {
    none, tempo,
    trackMute, trackLength, trackDivision, trackOutput, trackSwing,
    trackGroove, ///< A setting of a track's GROOVE; its index is track * groove::fieldCount + field.
    trackLevel, trackPan, trackSolo,
    trackMachine, trackSound, trackVelocity,
    trackFilter, trackCutoff, trackReso,
    trackEnvA, trackEnvD, trackEnvS, trackEnvR,
    drumPreset,  ///< Which preset a drum synth track last loaded; a label, nothing to apply.
    drumSound,   ///< A drum synth sound parameter; its index is voice * DrumSynth::paramCount + param.
    fxType,      ///< An insert slot's effect; its index is the slot (ChannelMixer::trackSlot/busSlot).
    fxParam,     ///< A value of an insert slot; its index is slot * fx::paramsPerSlot + value.
    fxEnable,    ///< A channel strip stage on or off; its index is the slot (ChannelMixer::stripSlot).
    trackSend,   ///< A track's send; its index is track * ChannelMixer::busCount + bus.
    trackTrim,   ///< A track's IN TRIM (dB) or phase invert; its index is the track.
    busLevel,    ///< A send bus's return level in dB; its index is the bus.
    inputMix,    ///< The input's level (index 0, dB), pan (1) or mute (2).
    inputSend,   ///< The input's send; its index is the bus.
    masterLevel, ///< The master fader, in dB.
    tb303Knob,   ///< A 303 knob, 0..1; its index is voice * Tb303::paramCount + knob.
    tb303Step,   ///< A field of a 303 step; its index is (voice * 16 + step) * 5 + field (key, oct, accent, slide, gate).
    tb303Mix,    ///< A 303's level (0, dB), pan (1) or mute (2); its index is voice * 3 + which.
    externalParam,  ///< A setting of an EXTERNAL insert (ExternalInserts); its index is slot * external::fieldCount + field.
    cellParam,      ///< A cell effect's value (CellRack); its index is slot * cell::maxParams + the slot's own index.
    evolverParam,  ///< An Evolver program parameter; its index is unit * 128 + parameter number.
    evolverStep,   ///< An Evolver sequencer step; its index is unit * 64 + step.
    loopMix,       ///< A looper rack's level, pan, mute or solo; its index is the rack.
    chipType,      ///< Which chip a CHIP slot holds; its index is the slot.
    chipParam,     ///< A knob of a CHIP slot's patch; its index is slot * chip::maxParams + knob.
    chipMix,       ///< A CHIP slot's level, pan, mute or solo; its index is the slot.
    inputTrackMix, ///< An input strip's level, pan, mute or solo; its index is its first channel.
    coreMod,       ///< One of the MOD page's LFO, envelope or route settings ("mod.*").
    droneParam,    ///< One of a drone synth's settings ("drone.N.*").
    droneMix,      ///< A drone's strip: level, pan, mute or solo.
    synthParam,    ///< One of the controls of an ACID synth that comes and goes ("wasp.2.*", Synths.hpp), a Pro-One's memory; its index: kind * synths::each + instance.
    synthMix,      ///< Such a synth's strip: level, pan, mute or solo.
    mc202Param,    ///< One of the MC-202's controls ("mc202.1.*").
    mc202Mix,      ///< The MC-202's strip: level, pan, mute or solo.
    partialsParam, ///< One of PARTIALS' controls ("partials.1.*").
    partialsMix,   ///< PARTIALS' strip: level, pan, mute or solo.
    tascamParam,   ///< The US-16x08's hardware: a strip's "in.N.hw.*", "tascam.*" (master, routes).
    outputRoute,   ///< Where audio leaves: "out.main", "out.phones", a strip's or bus's ".out".
    ctrlrParam,    ///< A control of a CTRLR device instance ("ctrlr.<instance>.<param>"); its index is the parameter's in the device file.
    ctrlrProgram,  ///< A CTRLR device instance's program ("ctrlr.<instance>.program").
};

/// @brief One automatable parameter: immutable metadata plus a thread-safe value.
///
/// @ref value / @ref set are safe from any thread (atomic). A monotonically increasing
/// @ref generation lets the control thread detect and apply changes regardless of who made them
/// (UI widget, MIDI CC, I2C-HUI), which is the whole point - control is decoupled from the UI.
class Parameter {
public:
    /// @brief Made by Parameters::add. @p value is the default and the first value; @p step what one
    ///        @ref nudge moves; @p index what @p role says it counts; @p options the names of an option's values.
    Parameter(std::string id, std::string label, ParamKind kind, float min, float max, float step,
              float value, ParamRole role, int index, std::vector<std::string> options = {});

    /// @name What it was registered as
    /// Fixed from then on, but for the range (@ref setRange) and the options (@ref setOptions). Any thread
    /// may read what is fixed.
    /// @{
    const std::string& id() const { return paramId; }
    const std::string& label() const { return paramLabel; }
    ParamKind kind() const { return paramKind; }
    float min() const { return paramMin; }
    float max() const { return paramMax; }
    float step() const { return paramStep; }   ///< what one @ref nudge moves
    float defaultValue() const { return paramDefault; }  ///< @brief The value it was registered with.
    ParamRole role() const { return paramRole; }   ///< what it controls
    int index() const { return paramIndex; }   ///< which one of those: what it counts is said at the role
    const std::vector<std::string>& options() const { return paramOptions; }
    /// @}
    /// @brief New names for the options (as many as there are values). Control thread.
    void setOptions(std::vector<std::string> names) { paramOptions = std::move(names); }
    /// @brief The folder it is listed in, as a path ("CTRLR/EVOLVER 1/OSCILLATORS"), or "" for
    ///        the one its id implies (see Parameters::groupOf).
    const std::string& group() const { return paramGroup; }
    void setGroup(std::string path) { paramGroup = std::move(path); }   ///< @brief Control thread.
    /// @brief The box of its cell's panel it sits in ("FILTER"), or "": a level of its path (ParamPath.hpp).
    const std::string& section() const { return paramSection; }
    void setSection(std::string name) { paramSection = std::move(name); }   ///< @brief Control thread.
    /// @brief Taken out of the registry (its owner went away): not found by id, not listed, not
    ///        saved. The object stays, so pointers to it and every index stay good.
    bool retired() const { return isRetired; }

    /// @brief Current value (RT-safe atomic load).
    float value() const { return currentValue.load(std::memory_order_relaxed); }
    int intValue() const;   ///< the value rounded, for integers and options
    bool boolValue() const { return value() >= 0.5f; }   ///< on: 0.5 and up
    /// @brief Label of the current option (for ParamKind::option), or "".
    const char* optionLabel() const;

    /// @brief Set the value (clamped to range); bumps @ref generation. Safe from any thread.
    void set(float v);
    /// @brief Add @p steps * @ref step to the value, clamped. Safe from any thread.
    void nudge(int steps);
    /// @brief Change the value range (and re-clamp the value). Control thread only. Used when a
    ///        parameter's span depends on state, e.g. the variation count of a loaded instrument.
    void setRange(float min, float max);
    /// @brief Set a normalized [0,1] value (used by MIDI CC / HUI). Safe from any thread.
    void setNormalized(float t);
    /// @brief Current value as [0,1] across the range (for sending back to a surface).
    float normalized() const;

    /// @brief Monotonic counter bumped on every @ref set; the applier compares it to its last-seen.
    std::uint64_t generation() const { return changeGeneration.load(std::memory_order_acquire); }
    /// @brief The same over all parameters there are: while it stands still nobody has set any.
    static std::uint64_t changes() { return anyChange.load(std::memory_order_acquire); }

private:
    friend class Parameters;
    float clamp(float v) const;

    std::string paramId;
    std::string paramLabel;
    ParamKind paramKind;
    float paramMin, paramMax, paramStep;
    float paramDefault;
    ParamRole paramRole;
    int paramIndex;
    std::vector<std::string> paramOptions;
    std::string paramGroup;
    std::string paramSection;      ///< See @ref section.
    bool isRetired = false;
    std::atomic<float> currentValue;
    std::atomic<std::uint64_t> changeGeneration{0};
    inline static std::atomic<std::uint64_t> anyChange{0};
};

/// @brief A folder of parameters: the ones in it (by index) and the folders under it.
struct ParamFolder {
    std::string name;   ///< its last level: "OSCILLATORS"; "" for the root
    std::vector<int> params;   ///< indexes for Parameters::at
    std::vector<ParamFolder> folders;   ///< the folders under it
    /// @brief The folder at @p path ("CTRLR/EVOLVER 1"), or nullptr.
    const ParamFolder* find(const std::string& path) const;
    int total() const;   ///< @brief The parameters in it and in every folder under it.
};

/// @brief Registry of all parameters, addressable by id and by index.
///
/// The list grows while the app runs (a CTRLR device instance brings its controls) and its
/// parameters can be retired again, but none is ever destroyed or moved: an index, once
/// given, names the same parameter for good. Adding and retiring are for the control thread.
class Parameters {
public:
    /// @brief Register a parameter and return a reference to it. An id that was retired comes
    ///        back as the same parameter (same index) when nothing about it changed, set to @p value.
    Parameter& add(std::string id, std::string label, ParamKind kind, float min, float max, float step,
                   float value, ParamRole role, int index, std::vector<std::string> options = {});
    /// @brief Take parameter @p id out (see Parameter::retired). @return whether it was in.
    bool retire(const std::string& id);
    /// @brief Keep a value for a parameter that is not registered (yet): a session's value for
    ///        a parameter that comes with something it starts, such as a cell's, which exists
    ///        only once its slot has the cell. @ref add sets the parameter to it.
    void stash(const std::string& id, float value) { stashed[id] = value; }
    /// @brief Forget the stashed values whose ids start with @p prefix (a slot's effect changes again).
    void unstash(const std::string& prefix)
    {
        for (auto it = stashed.begin(); it != stashed.end();) it = it->first.rfind(prefix, 0) == 0 ? stashed.erase(it) : std::next(it);
    }
    void clearStash() { stashed.clear(); }   ///< @brief Forget every stashed value (a session load starts).
    /// @brief Bumped by every add and retire, for lists built from the registry.
    std::uint64_t layoutVersion() const { return layout; }
    void touchLayout() { ++layout; }   ///< @brief After changing groups by hand.

    /// @brief The folder a parameter is listed in: its own group, or the one its id implies -
    ///        the first part ("transport.tempo" -> "TRANSPORT") and the number after it, counted
    ///        from one: a family whose ids start at 0 is shown one up ("track.3.x" -> "TRACK 4"),
    ///        one that starts at 1 as it is ("chip.1.type" -> "CHIP 1").
    std::string groupOf(const Parameter& param) const;
    /// @brief Every parameter not retired, in folders by @ref groupOf, in the order they first appear.
    ParamFolder tree() const;

    /// @brief Look up a parameter by id, or nullptr.
    Parameter* find(const std::string& id);
    /// @brief Look up a parameter by id, or nullptr.
    const Parameter* find(const std::string& id) const;

    /// @brief Parameters ever registered, retired ones too: the indexes are 0 .. count() - 1.
    int count() const { return static_cast<int>(list.size()); }
    /// @brief Parameter @p i, unchecked. The reference stays good for as long as the registry lives.
    Parameter& at(int i) { return *list[i]; }
    /// @brief Parameter @p i, unchecked.
    const Parameter& at(int i) const { return *list[i]; }

private:
    Parameter& addNew(std::string id, std::string label, ParamKind kind, float min, float max, float step, float value,
                      ParamRole role, int index, std::vector<std::string> options);
    std::vector<std::unique_ptr<Parameter>> list;
    std::unordered_map<std::string, int> byId;
    std::unordered_map<std::string, int> retiredById;   ///< for a parameter coming back
    std::unordered_map<std::string, bool> zeroBased;    ///< numbered id families ("track"), and whether one has a 0
    std::unordered_map<std::string, float> stashed;     ///< see stash
    std::uint64_t layout = 0;
};
