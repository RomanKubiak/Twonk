#pragma once

#include "COMP/Compressor.hpp"
#include "EQ/Equalizer.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <cstddef>

/// @file Effects.hpp
/// @brief Mixer effects: the effect types, the channel strip's values and the slot that runs one.

/// @brief Effects that run in the mixer's slots: the inserts, on tracks and on the send buses,
///        and the channel strips' EQ and compressor.
///
/// Every insert effect is a cell (a process of its own, see CellRack): a slot hands its block to
/// the cell through the hook CellRack installs. A channel strip's two stages are slots too, and
/// run their EQ (Equalizer.hpp) and compressor (Compressor.hpp) here in the core - a process for
/// every strip would be hundreds - from the strip's @ref paramsPerSlot values in [0, 1].
namespace fx {

constexpr int cellParams = 64;     ///< Values of a cell the mod matrix reaches, by the cell's index: its first (cell::modParams).
constexpr int paramsPerSlot = 6;   ///< Values a channel strip stage has (the EQ's and the compressor's six).

/// @brief The effect types. Stored in sessions by number, so new ones go at the end.
enum Type : int { none, ladder, eq, comp, drive, reverb, stardust, vacmod, bbd, tube2k2m, spring, alienator, drop, grains, tresonator, glitch, openrig, sher, external, tuner, resonator, comb, ps101, metasonix, comp3630, bbe362, quadraverb, jd990, lex224, delay, riot, endless, choruz, fcomp, pulteq, openfilter, tube2k2drive, dingdong, typeCount };

/// @brief Whether @p type, as an insert, runs as a cell (every type but none and external does).
bool isCell(int type);

/// @brief The transport at an audio block's first frame.
struct Timing {
    double beat = 0.0;                          ///< quarter notes since the start
    double beatsPerFrame = 120.0 / 60.0 / 48000.0;   ///< quarter notes a frame
    double bpm = 120.0;   ///< the tempo
    std::uint64_t frame = 0;                    ///< the engine's frame count
    bool running = false;   ///< the transport plays
    std::int64_t startNs = 0;                   ///< CLOCK_MONOTONIC at the block's start: synchronous cells' deadline counts from it
};

/// @brief How an insert slot reaches its cell (@ref isCell): set by whoever runs the cells
///        (CellRack), so this file needs none of it. It processes the block in place through
///        the cell of slot @p slot (the mixer's slot index, Slot::setIndex) and returns false when
///        it did nothing (the slot has no cell yet). @p timing is the block's.
/// @p mod and @p modMask: the core's modulation of the cell's values this block (bit i: mod[i],
/// in units of value i's range, the cell's index).
using ExternalHook = bool (*)(void* context, int slot, float* left, float* right, unsigned int frames, const Timing& timing,
                              const float* mod, std::uint64_t modMask);
/// @brief The transport for this audio block, for the cells that keep time. The audio thread,
///        before the slots run.
void setTransport(const Timing& timing);
/// @brief Install (or, with nullptr, remove) the cells' hook. Any thread.
void setExternal(ExternalHook hook, void* context);

/// @brief How an EXTERNAL slot reaches the interface's outputs and inputs (ExternalLoop.hpp): set by
///        the mixer that owns the slots. Processes the block in place.
using HardwareHook = void (*)(void* context, int slot, float* left, float* right, unsigned int frames);
void setHardware(HardwareHook hook, void* context);

/// @brief Another mixer track's audio, as a slot reads it (a cell's sidechain, CellRack): set by
///        the mixer that owns the slots. Returns the track's mono signal, before its fader, for
///        this block (or the last one, if the track has not run yet this block); null for none.
using SidechainReader = const float* (*)(void* context, int track);
void setSidechain(SidechainReader reader, void* context);
/// @brief Track @p track's signal through the installed reader (null without one). Audio thread.
const float* sidechainOf(int track);

/// @brief One value of a channel strip stage.
struct ParamInfo {
    const char* label = "";              ///< Short name for the screen.
    float def = 0.0f;                    ///< Default, in [0, 1].
};

/// @brief What an effect type is called, and for the strip's EQ and COMP, what their values are.
struct TypeInfo {
    const char* name = "";                         ///< Name in the type lists.
    int paramCount = 0;                            ///< Values it has in the core (the strip's EQ and COMP: six; a cell's are its own).
    std::array<ParamInfo, paramsPerSlot> params{}; ///< Those values.
};

const TypeInfo& typeInfo(int type);  ///< @brief Effect type @p type (clamped).
/// @brief Write value @p value of the strip's value @p param of type @p type (eq, comp) as short text, e.g. "1.2k".
void valueText(int type, int param, float value, char* out, std::size_t size);

/// @brief One slot: an insert (its type's cell) or a channel strip stage (EQ or COMP, here).
class Slot {
public:
    Slot();
    /// @brief The slot's index in its mixer, which a cell is attached by. Before it runs.
    void setIndex(int i) { index = i; }
    /// @brief A channel strip's stage: its EQ or COMP runs here, never through a cell. Before it runs.
    void setStrip(bool on) { strip = on; }
    void setSampleRate(float rate);           ///< @brief While the audio device is stopped.
    void setType(int type);                   ///< @brief Any thread.
    void setParam(int param, float value);    ///< @brief A strip stage's value. Any thread.
    /// @brief Process a stereo block in place. Audio thread.
    void process(float* left, float* right, unsigned int frames);
    int currentType() const { return type.load(std::memory_order_relaxed); }  ///< @brief Any thread.
    /// @brief Modulate value @p param by @p depth times @p source (one value per frame of the next
    ///        block: the core's LFOs and envelopes) - for the next process only. Audio thread.
    ///        The block's mean counts. An insert's values are its cell's: @p param is the cell's
    ///        index, up to @ref cellParams, and the mean goes to the cell with the block.
    void setMod(int param, float depth, const float* source)
    {
        if (param < 0 || param >= cellParams) return;
        modDepth[static_cast<std::size_t>(param)] = depth;
        modSource[static_cast<std::size_t>(param)] = source;
    }
    /// @brief A strip compressor's gain reduction over the last block, in dB. Any thread.
    float reduction() const { return gainReduction.load(std::memory_order_relaxed); }

private:
    std::atomic<int> type{none};
    int index = -1;   ///< see setIndex
    bool strip = false;   ///< see setStrip
    std::atomic<float> gainReduction{0.0f};
    Equalizer equalizer;
    Compressor compressor;
    std::array<std::atomic<float>, paramsPerSlot> params;
    int active = none;  ///< Type running on the audio thread.
    // what the core's LFOs and envelopes add this block (see setMod)
    std::array<const float*, cellParams> modSource{};
    std::array<float, cellParams> modDepth{};
    std::array<float, cellParams> cellMod{};   ///< an insert's: the block's means, for the hook
};

}  // namespace fx
