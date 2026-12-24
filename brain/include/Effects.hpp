#pragma once

#include "Drive.hpp"   // the odyssey board's drive models, shared rather than copied
#include "ToneBender.hpp" // the DRIVE insert's TBEND model, and its gate and cuts

#include <array>
#include <atomic>
#include <cstdint>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

/// @file Effects.hpp
/// @brief Mixer effects: the effect types, their parameters and the slot that runs one.

/// @brief Effects that run in the mixer's insert slots, on tracks and on the send buses.
///
/// A slot has a type and @ref paramsPerSlot values in [0, 1]; what each value means depends on the
/// type, so switching a slot's type never allocates. Each slot holds one instance of every effect
/// type, ready to run.
namespace fx {

constexpr int cellParams = 64;     ///< Values a cell may have (cell::maxParams): the mod matrix reaches them by the cell's index.
constexpr int paramsPerSlot = 12;  ///< Values every slot has, whatever its type uses (the DRIVE uses eight).

/// @brief The effect types. Stored in sessions by number, so new ones go at the end.
enum Type : int { none, ladder, eq, comp, drive, reverb, stardust, vacmod, bbd, tube2k2m, spring, alienator, proone, typeCount };

/// @brief Whether effects of @p type run as cells (a process each, see CellRack) rather than here.
bool isCell(int type);

/// @brief The transport at an audio block's first frame.
struct Timing {
    double beat = 0.0;                          ///< quarter notes since the start
    double beatsPerFrame = 120.0 / 60.0 / 48000.0;
    double bpm = 120.0;
    std::uint64_t frame = 0;                    ///< the engine's frame count
    bool running = false;
    std::int64_t startNs = 0;                   ///< CLOCK_MONOTONIC at the block's start: synchronous cells' deadline counts from it
};

/// @brief How a slot whose effect is a cell (@ref isCell) reaches it: set by whoever runs the
///        cells (CellRack), so this file needs none of it. It processes the block in place through
///        the cell of slot @p slot (the mixer's slot index, Slot::setIndex) and returns false when
///        it did nothing (the slot has no cell yet). @p timing is the block's.
/// @p mod and @p modMask: the core's modulation of the cell's values this block (bit i: mod[i],
/// in units of value i's range, the cell's index).
using ExternalHook = bool (*)(void* context, int slot, float* left, float* right, unsigned int frames, const Timing& timing,
                              const float* mod, std::uint64_t modMask);
/// @brief The transport for this audio block, for the effects that keep time. The audio thread,
///        before the slots run.
void setTransport(const Timing& timing);
/// @brief Install (or, with nullptr, remove) the cells' hook. Any thread.
void setExternal(ExternalHook hook, void* context);

/// @brief Another mixer track's audio, as a slot reads it (a cell's sidechain, CellRack): set by
///        the mixer that owns the slots. Returns the track's mono signal, before its fader, for
///        this block (or the last one, if the track has not run yet this block); null for none.
using SidechainReader = const float* (*)(void* context, int track);
void setSidechain(SidechainReader reader, void* context);
/// @brief Track @p track's signal through the installed reader (null without one). Audio thread.
const float* sidechainOf(int track);

/// @brief One parameter of an effect type.
struct ParamInfo {
    const char* label = "";              ///< Short name for the screen.
    float def = 0.0f;                    ///< Default, in [0, 1].
    int options = 0;                     ///< > 0: a choice among this many @ref names.
    const char* const* names = nullptr;  ///< Names of the choices.
};

/// @brief What an effect type is called and what its parameters are.
struct TypeInfo {
    const char* name = "";                         ///< Name in the type buttons.
    int paramCount = 0;                            ///< Parameters it uses (the first ones).
    std::array<ParamInfo, paramsPerSlot> params{}; ///< Its parameters.
};

const TypeInfo& typeInfo(int type);  ///< @brief Effect type @p type (clamped).
/// @brief Write value @p value of parameter @p param of type @p type as short text, e.g. "1.2k".
void valueText(int type, int param, float value, char* out, std::size_t size);
/// @brief Which choice value @p value of an option parameter with @p options choices is.
int optionIndex(float value, int options);
/// @brief The value that selects choice @p index of @p options.
float optionValue(int index, int options);

/// @brief The ladder filter of JUCE 8 (juce::dsp::LadderFilter), ported without the framework.
///
/// Same structure and constants as the original: four one-pole stages with a zero, tanh
/// saturation (a 128-point table) on the input and the resonance path, and 50 ms linear
/// smoothing of cutoff and resonance. Two channels.
class LadderFilter {
public:
    enum Mode { lp12, lp24, hp12, hp24, bp12, bp24, modeCount };

    void setSampleRate(float rate);
    void setMode(int mode);            ///< @brief Change the response; resets the state, as JUCE does.
    void setCutoff(float hz);          ///< @brief Cutoff in Hz.
    void setResonance(float amount);   ///< @brief Resonance in [0, 1].
    void setDrive(float drive);        ///< @brief Drive, >= 1.
    void reset();                      ///< @brief Clear the state; the smoothers jump to their targets.
    void advance();                    ///< @brief Step the smoothers by one sample.
    float process(float input, int channel);  ///< @brief One sample of @p channel.
    float processMono(float input);           ///< @brief One sample of identical channels, computed once.
    /// @brief A stereo block with the slot's feedback loop and dry/wet mix, all state held in
    ///        registers. @p mono: the channels are identical, so the filter runs once.
    void processBlock(float* left, float* right, unsigned int frames, bool mono, float feedback, float wet, float dcCoef,
                      std::array<float, 2>& last, std::array<float, 2>& dc);

private:
    /// @brief JUCE's SmoothedValue with linear steps.
    struct Smoothed {
        float current = 0.0f, target = 0.0f, step = 0.0f;
        int countdown = 0, steps = 0;
        void reset(float rate, float seconds);
        void setTarget(float value);
        void jump() { current = target; countdown = 0; }
        float next();
    };

    static float saturate(float x);  ///< @brief tanh from JUCE's 128-point table over [-5, 5].

    std::array<std::array<float, 5>, 2> state{};
    std::array<float, 5> mix{};   ///< Output weights of the input and the four stages (A in JUCE).
    float comp = 0.5f;            ///< Passband compensation of the resonance.
    int mode = -1;
    float cutoffScaler = 0.0f, cutoffHz = 200.0f, resonance = 0.0f;  // JUCE's defaults
    float drive = 1.2f, gain = 1.0f, drive2 = 1.0f, gain2 = 1.0f;
    float cutoffTransform = 0.0f, scaledResonance = 0.0f;
    Smoothed cutoffSmoother, resonanceSmoother;
};

/// @brief A biquad filter section (RBJ cookbook), two channels, transposed direct form II.
struct Biquad {
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    std::array<float, 2> z1{}, z2{};
    bool active = false;  ///< Off: the section passes the signal untouched and costs nothing.
    void reset() { z1.fill(0.0f); z2.fill(0.0f); }
};

/// @brief A console EQ: low shelf, mid bell, high shelf, low cut and high cut.
class Equalizer {
public:
    void setSampleRate(float rate) { sampleRate = rate; cached.fill(-1.0f); }
    /// @brief Take the slot's six values (recomputes only what changed).
    void configure(const std::array<float, paramsPerSlot>& values);
    void reset();
    void process(float* left, float* right, unsigned int frames);

private:
    std::array<Biquad, 5> sections{};  ///< Low cut, low shelf, mid, high shelf, high cut.
    std::array<float, paramsPerSlot> cached{};
    float sampleRate = 48000.0f;
};

/// @brief A feed-forward compressor, stereo linked, built to go as far as limiting and crushing.
///
/// Peak detection, a hard knee and attack/release smoothing in the dB domain. Threshold -60..0 dB,
/// ratio 1:1 to infinity, attack from instant to 100 ms, release 5 ms to 2 s, makeup up to +40 dB
/// and a dry/wet mix for parallel compression.
class Compressor {
public:
    void setSampleRate(float rate) { sampleRate = rate; }
    void reset() { smoothed = 0.0f; }
    /// @brief Compress a block. @return the most gain reduction in it, in dB (>= 0).
    float process(float* left, float* right, unsigned int frames, const std::array<float, paramsPerSlot>& values);

private:
    float smoothed = 0.0f;  ///< Smoothed gain change in dB (<= 0).
    float sampleRate = 48000.0f;
};

/// @brief A plate reverb after Jon Dattorro, "Effect Design, Part 1" (JAES, 1997).
///
/// The published figure-of-eight tank: a band-limited input through four diffusing
/// allpasses into two cross-coupled halves, each a modulated allpass, a delay, a damping
/// low-pass, a second allpass and another delay, with the output taken from seven taps
/// per side. The paper's lengths are for 29761 Hz and are scaled to the running rate.
/// The algorithm is published and free of licence terms; this is a plain implementation.
/// About fifty multiply-adds a sample, so it runs comfortably on a Pi 3.
class Plate {
public:
    /// @brief Allocate the delay lines for @p rate. Not on the audio thread.
    void prepare(float rate);
    void reset();   ///< @brief Silence the tank. Audio thread.
    /// @brief Add the reverb of a stereo block, in place.
    void process(float* left, float* right, unsigned int frames, const std::array<float, paramsPerSlot>& values);

private:
    /// @brief A delay line of a power-of-two length.
    struct Line {
        std::vector<float> data;
        unsigned int mask = 0, pos = 0;
        void allocate(unsigned int samples);
        void clear();
        void write(float x) { pos = (pos + 1) & mask; data[pos] = x; }
        float tap(unsigned int ago) const { return data[(pos - ago) & mask]; }
        float tapFrac(float ago) const;   ///< linear interpolation, for the modulated allpasses
    };
    /// @brief Dattorro's allpass: the line holds w = x + g * delayed, the output is delayed - g * w.
    static float allpass(Line& line, float x, float delayed, float g)
    {
        const float w = x + g * delayed;
        line.write(w);
        return delayed - g * w;
    }

    float rate = 48000.0f;
    float scale = 1.0f;     ///< this rate over the paper's 29761 Hz
    Line pre, in1, in2, in3, in4;
    Line ap1L, d1L, ap2L, d2L, ap1R, d1R, ap2R, d2R;
    float band = 0.0f, dampL = 0.0f, dampR = 0.0f;   ///< one-pole states
    float lfo = 0.0f;       ///< phase of the tank's modulation, 0..1
};

/// @brief One insert slot: a type, its values, and an instance of every effect.
class Slot {
public:
    Slot();
    /// @brief The slot's index in its mixer, which a cell is attached by. Before it runs.
    void setIndex(int i) { index = i; }
    void setSampleRate(float rate);           ///< @brief While the audio device is stopped.
    /// @brief Any thread; the control thread for @ref reverb, which allocates its tank the
    ///        first time a slot is given one.
    void setType(int type);
    void setParam(int param, float value);    ///< @brief Any thread.
    /// @brief Process a stereo block in place. Audio thread.
    void process(float* left, float* right, unsigned int frames);
    int currentType() const { return type.load(std::memory_order_relaxed); }  ///< @brief Any thread.
    /// @brief Modulate value @p param by @p depth times @p source (one value per frame of the next
    ///        block: the core's LFOs and envelopes) - for the next process only. Audio thread.
    ///        Each effect takes the block's mean. A cell's values (@ref isCell) are its own: @p param is the cell's index, up to
    ///        @ref cellParams, and the block's mean goes to the cell with the block.
    void setMod(int param, float depth, const float* source)
    {
        if (param < 0 || param >= cellParams) return;
        modDepth[static_cast<std::size_t>(param)] = depth;
        modSource[static_cast<std::size_t>(param)] = source;
    }
    /// @brief The compressor's gain reduction over the last block, in dB. Any thread.
    float reduction() const { return gainReduction.load(std::memory_order_relaxed); }

private:
    std::atomic<int> type{none};
    int index = -1;   ///< see setIndex
    std::atomic<float> gainReduction{0.0f};
    Equalizer equalizer;
    Compressor compressor;
    std::array<std::atomic<float>, paramsPerSlot> params;
    int active = none;  ///< Type running on the audio thread.
    float rate = 48000.0f;

    // drive: one per channel, as the board runs one per voice
    odyssey::Drive driveLeft, driveRight;
    ToneBender benderLeft, benderRight;   // TBEND, and GATE / LO CUT / HI CUT round every model
    // reverb: made the first time this slot is a reverb - a tank in all ~180 slots would be
    // ~18 MB for nothing - and kept, so the audio thread never sees it go
    std::unique_ptr<Plate> plateOwner;
    std::atomic<Plate*> plate{nullptr};
    // what the core's LFOs and envelopes add this block (see setMod)
    std::array<const float*, cellParams> modSource{};
    std::array<float, cellParams> modDepth{};
    std::array<float, cellParams> cellMod{};   ///< a cell's: the block's means, for the hook
    // ladder
    LadderFilter filter;
    std::array<float, 2> last{};     ///< Previous output, for the feedback loop.
    std::array<float, 2> dc{};       ///< DC in the feedback loop, taken out so it cannot lock up.
};

}  // namespace fx
