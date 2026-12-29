#pragma once

#include "AUDIO/Engine.hpp"

#include <cstdint>
#include <string>
#include <vector>

class Parameter;
class Parameters;
class Sequencer;
class Transport;

/// @file ModSources.hpp
/// @brief Catalog of modulation sources: live signals plus every automatable parameter.

/// @brief One modulation source, addressed by a stable @ref key (persisted in routings).
struct ModSource {
    std::string key;              ///< Stable id: "audio.low", "clock.beat", or a parameter id.
    std::string label;            ///< Short upper-case name for the UI, e.g. "BASS".
    std::string group;            ///< Picker group, e.g. "AUDIO", "TRACK 3".
    Parameter* param = nullptr;   ///< The parameter read for parameter sources, else nullptr.
    bool there = true;            ///< whether it is connected (a controller's), always for the rest
};

/// @brief Every value that can drive a shader parameter, each normalized to [0, 1].
///
/// Two kinds share one list: computed signals (clock phases and pulses, sequencer trigger
/// envelopes and positions, audio level and bands of the output mix), refreshed once per frame by
/// @ref update; and every registered @ref Parameter (read live as @ref Parameter::normalized), so
/// whatever the UI, MIDI or a HUI surface controls is automatically a source too. Parameters whose
/// id starts with "video." are left out, so a shader parameter can never modulate itself.
class ModSources {
public:
    /// @brief Build the list: the signals for @p trackCount tracks, then the parameters.
    /// @param params     Registry to expose (not owned; must outlive this object).
    /// @param trackCount Number of sequencer tracks.
    /// @note Call after every parameter is registered; parameters added later are not listed.
    void build(Parameters& params, int trackCount);

    /// @brief Recompute the signal sources for this frame. Control thread.
    /// @param transport Play state and tick.
    /// @param sequencer Tracks (per-track position) and the global step.
    /// @param hit       Any-track trigger envelope in [0, 1].
    /// @param trackEnv  Per-track trigger envelopes in [0, 1] (may be shorter than the tracks).
    /// @param audio     Output mix levels from the engine (linear).
    void update(const Transport& transport, const Sequencer& sequencer, float hit,
                const std::vector<float>& trackEnv, const Engine::AudioLevels& audio);

    int count() const { return static_cast<int>(list.size()); }        ///< @brief Number of sources.
    const ModSource& at(int i) const { return list[static_cast<std::size_t>(i)]; }  ///< @brief Source @p i.

    /// @brief Current value of source @p i in [0, 1] (0 for an invalid index).
    float value(int i) const;

    /// @brief Index of the source with @p key, or -1.
    int find(const std::string& key) const;

    /// @brief What 303 @p voice plays now: its note (0..1 over C1..C6), and whether the step
    ///        is open, accented and sliding. Control thread, every frame.
    void setTb303(int voice, int note, bool gate, bool accent, bool slide);
    static constexpr int tb303Voices = 4;   ///< voices listed as sources, as many as Engine::tb303Count

    /// @brief The visualizer's touch screen (the C2's): a finger at @p x, @p y (0..1, y up), or
    ///        lifted. X and Y hold where the finger last was, as a CV would. Control thread.
    void setTouch(float x, float y, bool down);

    /// @brief The Bluetooth controllers' controls there are now (key, label, group). One that was
    ///        listed before keeps its place; one that has gone keeps it too, not @ref listed.
    void setControllers(const std::vector<ModSource>& controls);
    /// @brief Where control @p i of the last @ref setControllers is, 0..1.
    void setController(std::size_t i, float value);

    /// @brief List the parameters from index @p from on as well: the ones added since @ref build
    ///        (a CTRLR instance's). Only ever appends, so the sources' indexes stay; a retired
    ///        parameter keeps its place (see @ref listed).
    void addParams(Parameters& params, int from);
    /// @brief Whether source @p i is one to offer: not a retired parameter, nor a controller that has gone.
    bool listed(int i) const;

    /// @brief Group names in display order.
    const std::vector<std::string>& groups() const { return groupList; }

private:
    /// @brief Append a signal source and return its index.
    int addSignal(std::string key, std::string label, std::string group);

    std::vector<ModSource> list;          ///< All sources in display order.
    std::vector<float> signal;            ///< Per-source signal value (unused for parameters).
    std::vector<std::string> groupList;   ///< Distinct groups in display order.

    // Indices of the signal sources, set by build().
    int beatRamp = -1, beatSine = -1, barRamp = -1, beatPulse = -1, barPulse = -1, playing = -1;
    int anyHit = -1, barStep = -1;
    int trackHit0 = -1, trackPos0 = -1, trackCount = 0;
    int tb303First = -1;   ///< four per voice: note, gate, accent, slide
    std::vector<int> controllerAt;   ///< the sources of setControllers' controls
    int touchX = -1, touchY = -1, touchDown = -1;   ///< the C2's touch screen
    int level = -1, peak = -1, low = -1, mid = -1, high = -1;

    std::int64_t lastBeat = -1;   ///< Beat index of the previous frame (pulse onset detection).
    std::int64_t lastBar = -1;    ///< Bar index of the previous frame.
};
