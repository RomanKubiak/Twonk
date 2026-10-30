#pragma once

#include "Clock.hpp"

#include <cstdint>

/// @brief Play/stop state and tempo on top of the @ref Clock.
class Transport {
public:
    /// @brief Transport run state.
    enum class State { stopped, playing, paused };

    /// @brief Timing source. Only the internal clock exists so far; MIDI and external come later.
    enum class SyncSource { internal, midi, external };

    void play();        ///< @brief Start (or resume) playback.
    void pause();       ///< @brief Pause, holding the position.
    void togglePlay();  ///< @brief Play if stopped/paused, else pause.
    void stop();        ///< @brief Stop and rewind to the start.

    State state() const { return currentState; }                    ///< @brief Current run state.
    bool isPlaying() const { return currentState == State::playing; }///< @brief Whether playing.

    void setTempo(double bpm) { clock.setTempo(bpm); }  ///< @brief Set tempo in BPM.
    double tempo() const { return clock.tempo(); }      ///< @brief Current tempo in BPM.

    void setSyncSource(SyncSource source) { syncSource = source; }  ///< @brief Choose the timing source.
    SyncSource sync() const { return syncSource; }                 ///< @brief Current timing source.

    void update() { clock.update(); }      ///< @brief Advance the clock; call once per frame.
    int64_t tick() const { return clock.tick(); }  ///< @brief Current tick (24 PPQN).

private:
    Clock clock;                                    ///< Backing tempo clock.
    State currentState = State::stopped;            ///< Run state.
    SyncSource syncSource = SyncSource::internal;   ///< Timing source.
};
