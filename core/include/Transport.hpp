#pragma once

#include "Clock.hpp"

#include <cstdint>

class Transport {
public:
    enum class State { stopped, playing, paused };
    // Only the internal clock exists so far; MIDI and external clock inputs come later.
    enum class SyncSource { internal, midi, external };

    void play();
    void pause();
    void togglePlay();
    void stop();

    State state() const { return currentState; }
    bool isPlaying() const { return currentState == State::playing; }

    void setTempo(double bpm) { clock.setTempo(bpm); }
    double tempo() const { return clock.tempo(); }

    void setSyncSource(SyncSource source) { syncSource = source; }
    SyncSource sync() const { return syncSource; }

    void update() { clock.update(); }
    int64_t tick() const { return clock.tick(); }

private:
    Clock clock;
    State currentState = State::stopped;
    SyncSource syncSource = SyncSource::internal;
};
