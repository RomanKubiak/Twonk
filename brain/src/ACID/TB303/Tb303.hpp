#pragma once

#include "TRANSPORT/TransportLine.hpp"
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>

struct Modded303;   // Open303 with the Devil Fish / TD-3-MO mods, in Tb303.cpp

/// @file Tb303.hpp
/// @brief One TB-303 bass line voice: Robin Schmidt's Open303 with its acid sequencer.

/// @brief An Open303 voice and its 16-step acid sequencer, safe to set from the UI thread.
///
/// With the mods of the Devil Fish and the TD-3-MO on top: soft attack, accent decay,
/// overdrive, filter tracking, filter FM, sweep speed, accent sweep, hi-res, muffler and a sub
/// oscillator. Every one of them is at the stock 303's setting until it is turned.
///
/// Everything the screen sets is stored here as plain values and applied on the audio thread
/// at the start of the next block, so the Open303 itself is only ever touched by the audio
/// thread. The sequencer starts and stops with the transport and follows its tempo; started
/// together, step 1 lands on the transport's downbeat.
class Tb303 {
public:
    static constexpr int steps = 16;   ///< Open303's patterns are 16 steps

    /// @brief The knobs, in their own units.
    enum Param : int {
        waveform,    ///< 0 saw .. 1 square
        tuning,      ///< A4 in Hz, 400..480
        cutoff,      ///< Hz, 314..2394 as the 303's pot
        resonance,   ///< %, 0..100
        envMod,      ///< %, 0..100
        decay,       ///< ms, 200..2000
        accent,      ///< %, 0..100
        volume,      ///< dB, -60..0
        slideTime,   ///< ms, the 303's was 60
        // the mods (Devil Fish, TD-3-MO)
        softAttack,  ///< ms, filter envelope attack of a normal note, 0.3..30 (stock 3)
        accentDecay, ///< ms, filter envelope decay of an accented note, 30..3000 (stock 200)
        overdrive,   ///< 0..1: gain into a soft clipper after the filter
        filterTracking, ///< 0..1: the cutoff follows the note (1: an octave per octave)
        filterFm,    ///< 0..1: the oscillator sweeps the cutoff at audio rate
        sweepSpeed,  ///< switch: fast, normal, slow - how fast an accent's sweep charges
        accentSweep, ///< switch: 0, 1, 2 - how far accents push the cutoff
        hiRes,       ///< switch: off, on - resonance up into self-oscillation
        muffler,     ///< switch: 0, 1, 2 - soft clipping on the VCA
        subOsc,      ///< switch: off, on - a square an octave down, before the filter
        decayRange,  ///< switch: stock (200 ms .. 2 s), wide (30 ms .. 3 s, the Devil Fish's)
        outLevel,    ///< switch: low, mid, high - the TD-3-MO's output level (-6, 0, +6 dB)
        filterIn,    ///< 0..1: the core's audio input into the filter, with the oscillator
        shuffle,     ///< 0..0.33 of a step: every second one that much later, up to a triplet feel
        transpose,   ///< semitones, -12..+12: the whole pattern
        length,      ///< steps, 1..16: where the pattern turns round
        ampDecay,    ///< ms, 16..3000: the mods' DECAY knob, the VCA envelope (the stock 303's is fixed)
        accentHold,  ///< switch: the mods' red ACCENT button, held - every note accented
        oscOff,      ///< switch: the TD-3-MO's WAVE switch in its middle, OFF position
        model,       ///< which 303: see Model (its value, 0..2, not a 0..1 position)
        paramCount
    };

    /// @brief The three 303s. The sequencer is the same in all; the sound engine differs.
    /// The values are kept as the sessions saved them before PURE came: 0 was the original's
    /// panel with the Devil Fish's mods, 1 the TD-3-MO.
    enum Model : int {
        devilFish = 0,   ///< the TB-303 with the Devil Fish mods (Real World Interfaces)
        moddedOut = 1,   ///< Behringer's TD-3-MO: the Devil Fish's mods, plus SUB OSC, LEVEL, WAVE OFF
        pure = 2,        ///< the TB-303 as Roland made it: none of the mods, whatever they are set to
    };
    /// @brief Whether @p model has the knob or switch @p param (the sequencer's are in all).
    static bool has(int model, int param);

    /// @brief One step of the pattern.
    struct Step {
        int key = 0;          ///< 0..12: C .. the C above
        int octave = 0;       ///< -1 DOWN, 0, +1 UP
        bool accent = false;   ///< louder, and the filter pushed
        bool slide = false;   ///< held on into the next step and gliding to its note, if that one plays
        bool gate = false;    ///< false is a rest
        bool tie = false;     ///< the note before goes on through this step, not played again
    };

    /// @brief What the voice's sequencer played last, for the MOD sources and the MIDI out.
    struct Status {
        std::uint32_t steps = 0;   ///< steps played since start: a change means a new one
        int note = -1;             ///< MIDI note of the step, -1 on a rest
        /// The step's own, as in Step.
        bool gate = false, accent = false, slide = false, tie = false;
        double stepSeconds = 0.125;   ///< how long the step is, at the tempo
    };

    /// @brief A knob's position (0..1) in its own units: cutoff and decay sweep the way the
    ///        303's pots do (exponentially), the others straight.
    static float toUnits(int param, float position);
    /// @brief The same, for @p model: on the Devil Fish and the TD-3-MO the DECAY range is theirs
    ///        (NORMAL DECAY, 30 ms .. 3 s), on the original the 303's 200 ms .. 2 s.
    static float toUnits(int param, float position, int model);
    /// @brief Where a knob starts, 0..1: the 303's middle settings.
    static float defaultPosition(int param);
    /// @brief A knob's name, as printed on the 303's panel.
    static const char* label(int param);
    /// @brief A knob's value as short text, e.g. "820 Hz".
    static void valueText(int param, float position, char* out, std::size_t size, int model = pure);
    /// @brief How many positions a switch has (2 or 3), or 0 for a knob.
    static int positions(int param);
    /// @brief The id suffix of a knob in the parameters: "cutoff", "softattack", ...
    static const char* key(int param);

    Tb303();
    ~Tb303();
    Tb303(const Tb303&) = delete;
    Tb303& operator=(const Tb303&) = delete;

    void setSampleRate(double rate);                  ///< @brief While the audio device is stopped.
    void setParam(int param, float value);            ///< @brief Any thread.
    void setStep(int step, const Step& value);        ///< @brief Any thread.
    /// @brief Run the sequencer (or stop it and let the last note go) at @p bpm. Any thread.
    void setTransport(bool running, double bpm);

    /// @brief Render @p frames mono samples into @p out (overwritten). Audio thread.
    /// @param input the core's audio input for FILTER IN (mono, @p frames long), or nullptr.
    /// @param blockStart the sample clock's frame at @p out[0]: with a line set, the sequencer
    ///        fires each step on the frame the transport puts it.
    /// @param out the block, mono, overwritten.
    /// @param frames the block's length.
    void render(float* out, unsigned int frames, const float* input = nullptr, std::uint64_t blockStart = 0);
    /// @brief The transport to keep time with (the engine's). Unset, the voice keeps its own
    ///        time from setTransport().
    void setLine(const TransportLine* l) { line = l; }
    /// @brief A note played from outside its own sequencer (the 1601, say): on or off.
    ///        Control thread; the voice takes it at its next block.
    void liveNote(int note, bool on, std::uint64_t frame = 0);   ///< @p frame: on that sample of the audio clock (0: next block)
    /// @brief What it played last. Any thread.
    Status status() const;
    /// @brief Switch the voice off altogether (not just muted): it renders nothing, its notes
    ///        are dropped, and the engine skips its mixer track - no CPU at all. Any thread.
    void setEnabled(bool on) { enabled.store(on, std::memory_order_relaxed); }
    /// @brief The transport's ticks in which its pattern is heard (the ARRANGE page's clips of it); outside them each step is a
    ///        rest. Everything, as it is made. Any thread.
    void setWindow(double from, double to) { heardFrom.store(from, std::memory_order_relaxed), heardTo.store(to, std::memory_order_relaxed); }
    bool isEnabled() const { return enabled.load(std::memory_order_relaxed); }   ///< as @ref setEnabled left it. Any thread

private:
    void apply();                                     ///< take what the UI set, on the audio thread

    std::unique_ptr<Modded303> synth;
    std::array<std::atomic<float>, paramCount> params;
    std::array<std::atomic<std::uint32_t>, steps> pattern;   ///< a Step packed in a word
    std::atomic<std::uint32_t> generation{1};         ///< bumped by every set, so apply runs once
    std::atomic<bool> wantRunning{false};
    std::atomic<double> tempo{120.0};
    std::uint32_t appliedGeneration = 0;              ///< audio thread
    bool running = false;                             ///< audio thread: the sequencer as it is
    double appliedTempo = 0.0;                        ///< audio thread
    std::atomic<double> heardFrom{-1e18}, heardTo{1e18};   ///< see @ref setWindow
    std::atomic<bool> enabled{true};
    bool wasEnabled = true;                           ///< audio thread: as it was last block
    unsigned int quietFrames = 0;                     ///< audio thread: silent output since the stop
    std::atomic<std::uint32_t> playedSteps{0};        ///< see Status
    /// notes from outside, control thread to audio thread: note | on << 8, one writer, one reader
    std::array<std::atomic<std::uint32_t>, 32> liveQueue{};
    std::array<std::atomic<std::uint64_t>, 32> liveFrame{};   ///< each live note's frame (0: at once)
    std::atomic<std::uint32_t> liveHead{0}, liveTail{0};
    std::atomic<std::uint32_t> playedNote{0};         ///< note + 1 (0 a rest), then the flags in bits 8..11
    const TransportLine* line = nullptr;   ///< the transport, read on the audio thread
};
