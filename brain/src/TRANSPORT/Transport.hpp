#pragma once

#include "Clock.hpp"
#include "TransportLine.hpp"

#include <cstdint>

/// @file Transport.hpp
/// @brief The transport: its state, its tempo, who it follows.

/// @brief Play/stop state and tempo on top of the @ref Clock.
class Transport {
public:
    /// @brief Transport run state.
    enum class State { stopped, playing, paused };

    /// @brief Timing source: its own clock, or the MIDI clock of the device marked CLOCK IN (MidiSync). External comes later.
    enum class SyncSource { internal, midi, external };

    void play();        ///< @brief Start (or resume) playback.
    void pause();       ///< @brief Pause, holding the position.
    /// @brief Where @ref play starts from when it was stopped: 0, or a place in the song (Arrange).
    void setStart(double tick) { startTick = tick; }
    void togglePlay();  ///< @brief Play if stopped/paused, else pause.
    void stop();        ///< @brief Stop and rewind to the start.
    /// @brief Play on a line from elsewhere (Clock::startAt).
    void playAt(std::int64_t frame, double tick, double bpm) { clock.startAt(frame, tick, bpm); currentState = State::playing; publish(); }
    /// @brief Keep to a line from elsewhere (Clock::align). @return seconds ahead of it.
    double align(std::int64_t frame, double tick, double bpm) { const double e = clock.align(frame, tick, bpm); publish(); return e; }

    State state() const { return currentState; }                    ///< @brief Current run state.
    bool isPlaying() const { return currentState == State::playing; }///< @brief Whether playing.

    void setTempo(double bpm) { clock.setTempo(bpm); publish(); }  ///< @brief Set tempo in BPM.
    double tempo() const { return clock.tempo(); }      ///< @brief Current tempo in BPM.

    void setSyncSource(SyncSource source) { syncSource = source; }  ///< @brief Choose the timing source.
    SyncSource sync() const { return syncSource; }                 ///< @brief Current timing source.

    /// @brief How the MIDI clock is: no device marked CLOCK IN; one is, but it has no tempo yet; followed.
    enum class MidiClock { none, waiting, locked };
    void setMidiClock(MidiClock state) { midiClockState = state; }   ///< the App, every frame
    MidiClock midiClock() const { return midiClockState; }   ///< for the screens
    /// @brief Whether the tempo comes from outside now, so it cannot be set here.
    bool tempoFollows() const { return syncSource == SyncSource::midi && midiClockState == MidiClock::locked; }

    /// @brief Advance the clock and publish its line if it moved; call once per frame.
    void update();
    int64_t tick() const { return clock.tick(); }  ///< @brief Current tick (24 PPQN).
    /// @brief The clock's time: the audio engine's frames (see Clock::setFrameSource).
    void setFrameSource(std::function<std::int64_t()> frames, std::function<double()> rate) { clock.setFrameSource(std::move(frames), std::move(rate)); }
    /// @brief Where the line goes for the audio thread to read (the engine's). Published on
    ///        every change.
    void setLine(TransportLine* target) { line = target; publish(); }
    TransportLine::Snapshot snapshot() const { return clock.line(); }   ///< @brief The line as it is.
    std::int64_t now() const { return clock.now(); }                    ///< @brief The frame now.

private:
    void publish();
    double startTick = 0.0;                         ///< see @ref setStart
    Clock clock;                                    ///< Backing tempo clock.
    TransportLine* line = nullptr;                  ///< The audio thread's copy of the line.
    std::uint32_t published = ~0u;                  ///< The clock's version last published.
    State currentState = State::stopped;            ///< Run state.
    SyncSource syncSource = SyncSource::internal;   ///< Timing source.
    MidiClock midiClockState = MidiClock::none;     ///< See @ref setMidiClock.
};
