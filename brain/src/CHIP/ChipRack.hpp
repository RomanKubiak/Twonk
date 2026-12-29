#pragma once

#include "Chip.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

/// @file ChipRack.hpp
/// @brief The CHIP page's engine: eight slots, each an emulated sound chip on a mixer track.

/// @brief Eight slots of emulated chips, played by notes from anywhere.
///
/// A slot holds one chip (OPL3, SID, AY ...), its patch knobs, and its notes; it renders into
/// its own mixer track. Notes come from the sequencers (through MidiHub's CHIP destination,
/// the MIDI channel naming the slot), the 1601, or the screen's keys; they are queued and the
/// audio thread hands them to the chip's channels, the oldest note giving way when all are busy.
///
/// Threads: @ref render is the audio thread's; the rest is any thread. A slot's chip is swapped
/// under a mutex the audio thread only tries, so a change of chip costs a block of silence,
/// never a wait.
class ChipRack {
public:
    static constexpr int slots = 8;   ///< each on a mixer track of its own

    ChipRack();
    ~ChipRack();

    void setSampleRate(double rate);           ///< @brief While the audio device is stopped.

    /// @brief Put a chip of @p type in @p slot (none empties it). Its knobs keep the values set
    ///        with @ref setParam, so set those after a change of chip.
    void setType(int slot, chip::Type type);
    chip::Type type(int slot) const;   ///< none for an empty slot, or one there is not
    /// @brief Knob @p index (its place in chip::params) of @p slot to @p value; the chip gets it at its next block.
    void setParam(int slot, int index, int value);

    /// @brief MIDI note @p key on (velocity > 0) or off for @p slot. Any thread; past 256 waiting it is dropped.
    void note(int slot, int key, int velocity, std::uint64_t frame = 0);   ///< @p frame: on that sample of the audio clock (0: next block)
    /// @brief Every note of @p slot off.
    void allNotesOff(int slot);

    /// @brief Render @p slot into @p left and @p right (overwritten).
    /// @return false when the slot is empty, so its mixer track can rest.
    /// @param blockStart the audio clock's frame at the block's start, for notes with a frame.
    /// @param slot the chip slot (= track).
    /// @param left,right the block's channels, overwritten.
    /// @param frames the block's length.
    bool render(int slot, float* left, float* right, unsigned int frames, std::uint64_t blockStart = 0);

    /// @brief The chip in @p slot, for its panel (the ESQ-1's display and buttons), or null.
    ///        Control thread only: that is the thread that swaps chips in and out.
    chip::Chip* chip(int slot) const { return slot >= 0 && slot < slots ? rack[static_cast<std::size_t>(slot)].chip.get() : nullptr; }

    /// @brief How many of its voices @p slot is sounding (for the screen).
    int sounding(int slot) const;
    /// @brief For the load report: each loaded slot's type, keys down, loudest sample lately, resting or not.
    std::string idleReport();

private:
    struct Event {
        int key, velocity;
        std::uint64_t at = 0;   ///< the frame it plays on, 0 at once
    };
    struct Slot {
        std::unique_ptr<chip::Chip> chip;
        std::atomic<int> type{0};
        std::array<std::atomic<int>, chip::maxParams> values{};
        std::array<int, chip::maxParams> applied{};
        std::atomic<std::uint32_t> generation{0};
        std::uint32_t appliedGeneration = 0;
        bool fresh = true;                   ///< a new chip: every knob is written once
        std::vector<Event> queue;            ///< notes waiting for the audio thread
        std::mutex queueLock;
        // the voices, audio thread
        std::array<int, 32> voiceKey{};
        std::array<std::uint32_t, 32> voiceAge{};
        std::uint32_t age = 0;
        std::atomic<int> sounding{0};
        std::vector<Event> taken;            ///< the queue, swapped out by the audio thread
        std::atomic<float> peak{0.0f};       ///< loudest sample since the last report
        std::atomic<float> swing{0.0f};      ///< widest range within a block since the last report
        float holdLeft = 0.0f, holdRight = 0.0f;   ///< the level a resting chip sits at (DC, often)
        unsigned int quietFrames = 0;        ///< frames the chip has been steady with no key down (audio thread)
    };
    void start(Slot& slot, int key, int velocity);
    void stop(Slot& slot, int key);

    std::array<Slot, slots> rack;
    std::mutex swapLock;                     ///< held to swap a chip in or out
    double rate = 48000.0;
};
