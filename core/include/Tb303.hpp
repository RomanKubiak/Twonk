#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace rosic { class Open303; }

/// @file Tb303.hpp
/// @brief One TB-303 bass line voice: Robin Schmidt's Open303 with its acid sequencer.

/// @brief An Open303 voice and its 16-step acid sequencer, safe to set from the UI thread.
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
        paramCount
    };

    /// @brief One step of the pattern.
    struct Step {
        int key = 0;          ///< 0..12: C .. the C above
        int octave = 0;       ///< -1 DOWN, 0, +1 UP
        bool accent = false;
        bool slide = false;
        bool gate = false;    ///< false is a rest
    };

    /// @brief A knob's position (0..1) in its own units: cutoff and decay sweep the way the
    ///        303's pots do (exponentially), the others straight.
    static float toUnits(int param, float position);
    /// @brief Where a knob starts, 0..1: the 303's middle settings.
    static float defaultPosition(int param);
    /// @brief A knob's name, as printed on the 303's panel.
    static const char* label(int param);
    /// @brief A knob's value as short text, e.g. "820 Hz".
    static void valueText(int param, float position, char* out, std::size_t size);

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
    void render(float* out, unsigned int frames);

private:
    void apply();                                     ///< take what the UI set, on the audio thread

    std::unique_ptr<rosic::Open303> synth;
    std::array<std::atomic<float>, paramCount> params;
    std::array<std::atomic<std::uint32_t>, steps> pattern;   ///< a Step packed in a word
    std::atomic<std::uint32_t> generation{1};         ///< bumped by every set, so apply runs once
    std::atomic<bool> wantRunning{false};
    std::atomic<double> tempo{120.0};
    std::uint32_t appliedGeneration = 0;              ///< audio thread
    bool running = false;                             ///< audio thread: the sequencer as it is
    double appliedTempo = 0.0;                        ///< audio thread
    unsigned int quietFrames = 0;                     ///< audio thread: silent output since the stop
};
