#pragma once

#include "CORE/SpscQueue.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

/// @file NoteSampler.hpp
/// @brief Plays the sounds linked to notes of the piano roll: a loop or a sample, through an envelope.

/// @brief A few voices reading audio that is held elsewhere (a LOOP rack's loop, a pack's sample). Each goes through the
///        mixer strip of the rack it names, with that rack's own loops.
///
/// The control thread starts and stops them, with the frames; the audio thread never frees anything: it reports a voice done,
/// and @ref poll lets go of the audio it held.
class NoteSampler {
public:
    static constexpr int racks = 8, maxVoices = 24;

    struct Start {
        const float *left = nullptr, *right = nullptr;
        std::uint32_t frames = 0;
        std::uint64_t key = 0, frame = 0;   ///< frame 0: now
        std::uint32_t from = 0;             ///< the first frame played
        double rate = 1.0;                  ///< frames of it a frame
        float gain = 1.0f;
        float attack = 0.002f, decay = 0.2f, sustain = 1.0f, release = 0.05f;   ///< seconds, and 0..1
        int rack = 0;
        bool around = false;                ///< from its end back to @ref from
    };

    // --- the control thread's --------------------------------------------------------------------------------------
    void start(const Start& s, std::shared_ptr<const void> keep);
    void stop(std::uint64_t key, std::uint64_t frame);
    void stopAll();
    bool playing(std::uint64_t key) const { return held.count(key) != 0; }
    unsigned used = 0;                           ///< @brief The racks the roll's notes have sounds on, a bit each: their strips are shown.
    void poll();                                 ///< @brief Every frame: the audio of the voices that are done is let go.

    // --- the audio thread's ----------------------------------------------------------------------------------------
    void begin(std::uint64_t blockStart, double sampleRate);
    /// @brief The voices of @p rack added to the block. @return whether there were any.
    bool render(int rack, float* left, float* right, unsigned int frames);

private:
    struct Command {
        enum Kind : int { startIt, stopIt, stopEvery } kind = startIt;
        Start s;
    };
    struct Voice {
        Start s;
        bool on = false, letGo = false;
        std::uint64_t endAt = ~std::uint64_t{0};
        double at = 0.0;
        float level = 0.0f;
        int stage = 0;                      ///< 0 attack, 1 decay to sustain, 2 release
    };
    void finish(Voice& v);

    SpscQueue<Command, 256> commands;
    SpscQueue<std::uint64_t, 1024> done;
    std::array<Voice, maxVoices> voices{};
    std::uint64_t block = 0;
    double rate = 48000.0;
    std::unordered_map<std::uint64_t, std::shared_ptr<const void>> held;
};
