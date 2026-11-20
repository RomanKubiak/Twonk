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
    trackMute, trackLength, trackDivision, trackOutput,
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
    stardustCc,  ///< A parameter of the outboard Stardust; its index is the parameter (CC index + 1).
    evolverParam,  ///< An Evolver program parameter; its index is unit * 128 + parameter number.
};

/// @brief One automatable parameter: immutable metadata plus a thread-safe value.
///
/// @ref value / @ref set are safe from any thread (atomic). A monotonically increasing
/// @ref generation lets the control thread detect and apply changes regardless of who made them
/// (UI widget, MIDI CC, I2C-HUI), which is the whole point - control is decoupled from the UI.
class Parameter {
public:
    Parameter(std::string id, std::string label, ParamKind kind, float min, float max, float step,
              float value, ParamRole role, int index, std::vector<std::string> options = {});

    const std::string& id() const { return paramId; }
    const std::string& label() const { return paramLabel; }
    ParamKind kind() const { return paramKind; }
    float min() const { return paramMin; }
    float max() const { return paramMax; }
    float step() const { return paramStep; }
    float defaultValue() const { return paramDefault; }  ///< @brief The value it was registered with.
    ParamRole role() const { return paramRole; }
    int index() const { return paramIndex; }
    const std::vector<std::string>& options() const { return paramOptions; }

    /// @brief Current value (RT-safe atomic load).
    float value() const { return currentValue.load(std::memory_order_relaxed); }
    int intValue() const;
    bool boolValue() const { return value() >= 0.5f; }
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

private:
    float clamp(float v) const;

    std::string paramId;
    std::string paramLabel;
    ParamKind paramKind;
    float paramMin, paramMax, paramStep;
    float paramDefault;
    ParamRole paramRole;
    int paramIndex;
    std::vector<std::string> paramOptions;
    std::atomic<float> currentValue;
    std::atomic<std::uint64_t> changeGeneration{0};
};

/// @brief Registry of all parameters, addressable by id and by index.
class Parameters {
public:
    /// @brief Register a parameter and return a reference to it.
    Parameter& add(std::string id, std::string label, ParamKind kind, float min, float max, float step,
                   float value, ParamRole role, int index, std::vector<std::string> options = {});

    /// @brief Look up a parameter by id, or nullptr.
    Parameter* find(const std::string& id);
    /// @brief Look up a parameter by id, or nullptr.
    const Parameter* find(const std::string& id) const;

    int count() const { return static_cast<int>(list.size()); }
    Parameter& at(int i) { return *list[i]; }
    const Parameter& at(int i) const { return *list[i]; }

private:
    std::vector<std::unique_ptr<Parameter>> list;
    std::unordered_map<std::string, int> byId;
};
