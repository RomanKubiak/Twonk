#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>
#include <memory>

/// @file LoopCapture.hpp
/// @brief What the host feeds the plugin, recorded a whole number of bars at a time.
///
/// A take starts on a bar line of the host's own grid and ends on the next one that is @ref bars
/// away, so what is recorded is exactly the loop the other peers will line it up against. A take
/// that was not heard whole - the transport stopped, the user jumped about the timeline, the tempo
/// moved far enough that it would not fit - is thrown away rather than sent as something it is not.
///
/// Two buffers are used in turn, both made when recording is armed: the audio thread fills one while
/// the message thread is encoding the other, so no loop is missed between them. The audio thread
/// never allocates.
class LoopCapture {
public:
    /// @brief Gets ready for a host of this rate and this many input channels.
    /// @note Message thread, before playing.
    void prepare(double sampleRate, int channels);

    /// @brief How many bars a take is; it takes effect at the next take.
    void setBars(int bars);
    int bars() const { return wantedBars.load(std::memory_order_relaxed); }

    /// @brief Starts or stops recording. Stopping throws away the take in progress.
    void setArmed(bool armed);
    bool armed() const { return on.load(std::memory_order_relaxed); }

    /// @brief Makes the buffers a take of @p bars at @p bpm needs; call when either changes.
    /// @note Message thread, and not while a take is in progress.
    void resize(double bpm, int beatsPerBar);

    /// @brief Records @p in against the host's position.
    /// @param ppq the host's position in quarter notes at the first sample of the block.
    /// @param bpm the host's tempo.
    /// @param playing whether its transport is running.
    /// @note Audio thread. Allocates nothing.
    void process(const juce::AudioBuffer<float>& in, double ppq, double bpm, bool playing, int beatsPerBar);

    /// @brief A finished take, waiting to be encoded and sent.
    struct Take {
        const juce::AudioBuffer<float>* audio = nullptr;   ///< valid until @ref doneWith
        int frames = 0;
        double bpm = 120.0;
        int bars = 4, beatsPerBar = 4;
        double tick = 0.0;                                  ///< the transport tick it starts on
    };

    /// @brief Takes the finished take, if there is one.
    /// @note Message thread. Call @ref doneWith when the bytes have been read.
    bool finished(Take& out);

    /// @brief Gives a take back, so the buffer can be filled again.
    void doneWith(const Take& take);

    /// @brief How far through the take in progress, 0 to 1; 0 when none is.
    double progress() const;

    /// @brief How many takes were thrown away because they were not heard whole.
    int dropped() const { return lost.load(std::memory_order_relaxed); }

private:
    /// @brief One of the two buffers and what is known about what is in it.
    struct Slot {
        juce::AudioBuffer<float> audio;
        std::atomic<bool> full{false};   ///< the audio thread has finished with it, waiting to be sent
        int frames = 0;
        double bpm = 120.0, tick = 0.0;
        int bars = 4, beatsPerBar = 4;
    };

    Slot slots[2];
    std::atomic<int> filling{0};         ///< which slot the audio thread writes into
    std::atomic<bool> on{false};
    std::atomic<int> wantedBars{4};
    std::atomic<int> lost{0};
    std::atomic<double> through{0.0};

    double rate = 48000.0;
    int channels = 2;
    bool taking = false;                 ///< audio thread: inside a take
    double startPpq = 0.0;               ///< where the take began
    int wrote = 0;                       ///< frames put in so far
    int takeBars = 4;
};
