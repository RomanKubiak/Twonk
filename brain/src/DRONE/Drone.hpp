#pragma once

#include "LOOP/Looper.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

/// @file Drone.hpp
/// @brief A drone synth: grains scanned and scattered across a recording, or a recording (or a
///        built-in table) scanned as a wavetable.

/// @brief One drone voice set: up to four voices of a chord, held, from one source.
///
/// GRAIN: grains are struck at a density, each from where the scan has got to in the source
/// plus a random scatter, as long as SIZE, at the chord's pitches plus a random spread
/// (optionally quantized), forwards or - as often as REVERSE says - backwards, panned across
/// the stereo field, under a window. The scan moves through the source at a speed (relative to
/// how it was recorded), loops, ping-pongs, drifts at random, or stands still (FREEZE); synced,
/// it crosses the whole source in a note value of the transport. Timing keeps its fraction and
/// takes a jitter (after drizel); a full pool of grains drops the new one, so nothing allocates
/// on the audio thread; overlap sets the gain so the level does not pump.
///
/// WAVETABLE: the source is cut into single cycles (FRAME samples each, up to 128 across it),
/// band-limited into mipmaps when it is chosen, and played as oscillators at the chord's notes,
/// the scan moving through the frames (sample by sample, so an LFO at audio rate scans it).
///
/// The values in [0, 1] (@ref Value) are what the MOD page's routes reach (@ref setMod, as an
/// effect slot's); the rest are settings. Everything is set from any thread and rendered on the
/// audio thread; a source is built on the control thread and handed over whole.
class Drone {
public:
    /// @brief The values, each 0..1; @ref valueText says what one stands for.
    ///
    /// SCAN is a speed, -4 .. +4 times, still at 0.5; SIZE 5 ms .. 1 s; DENSITY 1 .. 300 grains a second;
    /// PITCH SPREAD up to 24 semitones; NOTE C1 .. C7; DETUNE up to 50 cents; TONE 100 Hz .. 20 kHz, open at
    /// the top; ATTACK and RELEASE 10 ms .. 20 s; SKEW is where in a grain its window peaks.
    enum Value : int {
        position, scan, scatter, size, density, jitter, pitchSpread, stereo, reverse,
        note, detune, tone, level, attack, release, skew, valueCount
    };
    static const char* valueName(int value);   ///< "PITCH SPREAD"; in small letters with _ for a space it is the parameter's key
    /// @brief What value @p v of @p which stands for, as text ("120ms", "C3", "+0.4x").
    static std::string valueText(int which, float v);

    /// @brief How the source is played (see the class).
    enum Mode : int { grain, wavetable, modeCount };
    /// @brief How the scan moves on: round, to and fro, at random, not at all.
    enum ScanMode : int { loopScan, pingPong, drift, freeze, scanModeCount };
    /// @brief A grain's shape; tukey is flat with short ends, decay is struck and dies away.
    enum Window : int { hann, triangle, tukey, decay, windowCount };
    /// @brief What PITCH SPREAD's random interval is rounded to.
    enum Quantize : int { free, semitones, chordTones, octaves, quantizeCount };
    static constexpr int chordCount = 8;   ///< UNISON .. CLUSTER, of four notes each
    /// @name The settings' names, as the screen shows them
    /// A number out of range gets the nearest.
    /// @{
    static const char* modeName(int m);
    static const char* scanModeName(int m);
    static const char* windowName(int w);
    static const char* quantizeName(int q);
    static const char* chordName(int c);
    /// @}
    static constexpr int frameSizes = 5;              ///< 256 .. 4096
    static int frameSize(int index) { return 256 << index; }   ///< samples, for @p index 0..4
    static constexpr int builtinCount = 6;   ///< tables made here
    static const char* builtinName(int index);   ///< "SAW TO SQUARE"

    /// @brief What it plays: a loop (read where it is) and/or a table, with the wavetable's mipmaps.
    struct Source {
        Looper::LoopPtr loop;                ///< a recording, read in place (GRAIN)
        /// Or audio of its own (a built-in, as frames end to end).
        std::vector<float> left, right;
        /// The wavetable: samples a frame, and how many frames.
        int frame = 2048, frames = 0;
        static constexpr int levels = 5;     ///< copies of a frame, each band-limited to frame/2, /8, /32, /128, /512 harmonics
        std::vector<float> table;            ///< [frame][level][sample]
        float rate = 48000.0f;               ///< the audio's sample rate
        std::string name;   ///< the loop's or the table's, for the screen
        const float* l() const { return loop ? loop->left.data() : left.data(); }   ///< the audio grains read, left
        const float* r() const { return loop ? loop->right.data() : right.data(); }   ///< ... and right
        std::size_t length() const { return loop ? loop->left.size() : left.size(); }   ///< its samples a side
    };
    /// @brief A loop as a source: read in place for grains, cut into @p frame-sample cycles for the
    ///        wavetable. Control thread (it does the FFTs).
    static std::shared_ptr<const Source> fromLoop(const Looper::LoopPtr& loop, int frame, float rate);
    /// @brief Built-in table @p index (64 frames of 2048). Control thread.
    static std::shared_ptr<const Source> builtin(int index, float rate);

    Drone();
    /// @brief Take the output's rate (Hz) and empty the live input's ring. Allocates: while the audio device is stopped.
    void prepare(unsigned int sampleRate);
    /// @brief Play @p source from now (null: nothing). Control thread; the old one is kept until
    ///        the audio thread cannot be using it (@ref collect).
    void setSource(std::shared_ptr<const Source> source);
    /// @brief Null: none. For the control thread, which keeps it alive.
    const Source* currentSource() const { return active.load(std::memory_order_acquire); }
    /// @brief Let go of sources replaced over a second ago. Control thread, now and then.
    void collect(double now);

    // --- settings, any thread ---------------------------------------------------------------
    /// @brief Value @p which (a @ref Value) to @p v, 0..1; an unknown one is ignored.
    void setValue(int which, float v) { if (which >= 0 && which < valueCount) values[static_cast<std::size_t>(which)].store(v, std::memory_order_relaxed); }
    /// @brief Without the modulation; @p which is not checked.
    float valueOf(int which) const { return values[static_cast<std::size_t>(which)].load(std::memory_order_relaxed); }
    std::atomic<bool> on{false};   ///< it sounds; off, it plays its release out
    /// The settings, by their enumerations; the chord 0 .. chordCount - 1, its voices 1 .. 4.
    std::atomic<int> mode{grain}, scanMode{loopScan}, window{hann}, quantize{free}, chord{0}, voices{1};
    std::atomic<bool> sync{false};   ///< the scan goes by the transport's beat (not in FREEZE)
    std::atomic<int> division{1};            ///< synced: the time the scan crosses the source in, 0..5: 32, 16, 8, 4, 2, 1 beats
    /// @brief KEYS: notes play it - a held note opens it and is its pitch (ON still holds it open).
    std::atomic<bool> keys{false};
    /// @brief LIVE INPUT: grains from the audio input as it comes, kept for the last
    ///        @ref liveSeconds (FREEZE stops the keeping, so a moment can be held and scanned).
    std::atomic<bool> live{false};
    static constexpr float liveSeconds = 8.0f;   ///< the ring's length
    /// @brief A note for KEYS: on (@p velocity > 0) or off. One thread only (the MIDI hub's).
    void noteEvent(int note, int velocity);

    // --- audio thread ------------------------------------------------------------------------
    /// @brief Modulate value @p which for the next block (see fx::Slot::setMod): @p source is a value a
    ///        sample of that block, not owned; the next @ref render uses it and forgets it.
    void setMod(int which, float depth, const float* source);
    /// @brief Render a block into @p left and @p right (overwritten). @return false when silent.
    bool render(float* left, float* right, unsigned int frames, double beat, double beatsPerFrame, bool running,
                const float* inLeft = nullptr, const float* inRight = nullptr);

    // --- for the screen ----------------------------------------------------------------------
    float scanShown() const { return scanAt.load(std::memory_order_relaxed); }   ///< where the scan is, 0..1
    /// @brief The live grains' positions (0..1 of the source) and how far through they are, 0..1.
    /// @return how many there are, 64 at most.
    int grainsShown(std::array<float, 64>& where, std::array<float, 64>& age) const;
    float levelShown() const { return envShown.load(std::memory_order_relaxed); }   ///< the gate's fade, 0..1
    /// @brief The live input's ring, for drawing: its audio, its length, where it writes now.
    const float* liveRing(std::size_t& length, std::size_t& writing) const
    {
        length = liveL.size();
        writing = liveWrite.load(std::memory_order_relaxed);
        return liveL.data();
    }
    int heldNote() const { return held.load(std::memory_order_relaxed) - 1; }   ///< -1: none

private:
    struct Grain {
        bool live = false;
        double pos = 0.0, step = 1.0;        ///< in source samples, per output sample (negative: backwards)
        int age = 0, length = 1;
        float invLength = 1.0f;              ///< 1 / length, for the window
        float gainL = 0.0f, gainR = 0.0f;
    };
    static constexpr int poolSize = 96;
    std::array<Grain, poolSize> pool;
    std::array<std::atomic<float>, valueCount> values;
    std::array<const float*, valueCount> modSource{};
    std::array<float, valueCount> modDepth{};
    std::atomic<const Source*> active{nullptr};
    std::shared_ptr<const Source> owned;
    std::vector<std::pair<std::shared_ptr<const Source>, double>> retired;
    float rate = 48000.0f;
    double countdown = 0.0;                  ///< samples to the next grain
    int voiceTurn = 0;                       ///< the chord's voice the next grain sounds
    std::vector<float> liveL, liveR;         ///< the live input's ring
    std::atomic<std::size_t> liveWrite{0};
    std::array<int, 16> stack{};             ///< the notes held, the last on top (the hub's thread)
    int depth = 0;
    std::atomic<int> held{0};                ///< the note playing, plus one (0: none)
    float played = -1.0f;                    ///< the last note played, kept through the release
    double scanOffset = 0.0, driftVelocity = 0.0;
    float env = 0.0f, gainSmooth = 1.0f;
    float toneL = 0.0f, toneR = 0.0f;
    std::array<double, 4> phase{};           ///< the wavetable's oscillators
    std::uint32_t seed = 0x2545F491u;
    std::atomic<float> scanAt{0.0f}, envShown{0.0f};
    std::array<std::atomic<float>, 64> grainWhere{}, grainAge{};
    std::atomic<int> grainCount{0};
    float random();                          ///< -1..1
};
