#pragma once

#include "TRANSPORT/TransportLine.hpp"
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

/// @file Looper.hpp
/// @brief A realtime looper in step with the transport: grab the last N beats, bars or steps
///        of an input, keep them in racks of loops, play them in sync, edit them.

struct LoopInsert;   // below: what a loop can play through

/// @brief The LOOP page's engine.
///
/// It listens all the time, on two tapes of the last @ref ringSeconds each, with a coarse peak
/// trace beside them for the screen: one of the chosen input (the audio input or either side of
/// it), one of the output as it is played (the main mix after the master). Either can be
/// grabbed at any time, so taking what is playing never loses the input's history.
/// It keeps its own beat clock, started and re-timed with the transport, so a grab
/// can end exactly on the last beat, bar or step, and a loop plays at the transport's phase.
///
/// A grab is held as the pending loop until it is committed to a rack. Each rack is a mixer
/// track of its own, and its loops - each playing or paused - are summed into it. A loop is
/// played at the transport's tempo by reading it at whatever speed fits its beats into the
/// time they take now: at the tempo it was grabbed at that is the recording as it was; at
/// another, it follows the tempo as a varispeed tape does, pitch and all.
///
/// Threads: @ref capture, @ref render and @ref endBlock are the audio thread's; everything
/// else is the control thread's. The racks are guarded by a mutex the audio thread only tries,
/// so an edit never blocks it (it renders silence for the block instead).
class Looper {
public:
    static constexpr int maxRacks = 8;   ///< Racks there can be, each a mixer track.
    static constexpr int ringSeconds = 64;   ///< Length of each tape.
    static constexpr int peakFrames = 128;   ///< input frames per point of the peak trace

    /// @brief What the live view shows and GRAB takes; @c output is the output tape.
    enum class Source : int { input, inputLeft, inputRight, output, count };
    /// @brief A source's name for the SOURCE list; "?" for a number that is none.
    static const char* sourceName(int source);

    /// @brief How a loop is played back: as recorded, or off a worn cassette.
    enum class Playback : int { digital, cassette };

    /// @brief A cassette's settings, each 0..1. Shared by a loop and its edited copies, and
    ///        set from the screen while the audio thread reads them, so atomics.
    struct TapeSettings {
        std::atomic<int> mode{static_cast<int>(Playback::digital)};   ///< @ref Playback
        std::atomic<float> wow{0.35f};         ///< the slow pitch waver (capstan, reel)
        std::atomic<float> flutter{0.3f};      ///< the fast one, with a little scrape
        std::atomic<float> age{0.4f};          ///< treble lost, head bump, wear
        std::atomic<float> saturation{0.35f};  ///< how hard the tape is driven
        std::atomic<float> hiss{0.25f};   ///< How loud the tape's noise is.
        std::atomic<float> dropouts{0.1f};     ///< how often the oxide lets go for a moment
        std::atomic<float> shownSpeed{0.0f};   ///< the tape's speed now (0 stopped .. 1), for the reels on screen
        /// PITCH, as the Yamaha MT4X's: the playback speed, -0.1 .. +0.1 (10 % down or up),
        /// pitch and tempo together, for either playback. Off 0 the loop drifts off the bar
        /// as a varispeeded tape does; the transport starting puts it back on.
        std::atomic<float> varispeed{0.0f};
        Playback playback() const { return static_cast<Playback>(mode.load(std::memory_order_relaxed)); }   ///< @brief How the loop plays now.
        /// @brief Take every setting of @p o, PITCH included, but not the speed shown.
        void copyFrom(const TapeSettings& o);
    };
    /// @brief A ready-made cassette: its name and settings.
    struct TapePreset {
        const char* name;   ///< As the picker shows it.
        /// Each 0..1, as in @ref TapeSettings.
        float wow, flutter, age, saturation, hiss, dropouts;   ///< The same.
    };
    static constexpr int tapePresetCount = 4;   ///< How many there are.
    static const TapePreset& tapePreset(int index);   ///< @brief Preset @p index, brought within the range.
    /// @brief Set @p t as preset @p index has it; whether the loop plays as a cassette, and its PITCH, stay.
    static void applyPreset(TapeSettings& t, int index);

    /// @brief What a cassette loop's playback carries from sample to sample. Audio thread.
    struct TapeState {
        double speed = 0.0;            ///< the tape's speed, 0..1: it winds down on PAUSE, up on PLAY
        double lag = 0.0;              ///< frames the tape is behind the transport (a start's wind-up, taken back)
        /// Phasors, a cosine and a sine each: the wow's (0.55 Hz), then the flutter's two (9.3 and 13.7 Hz).
        double wowC = 1.0, wowS = 0.0, flutC = 1.0, flutS = 0.0, flut2C = 1.0, flut2S = 0.0;   ///< The second flutter's sine.
        /// The slow wander, a damped random walk: where it is ...
        double drift = 0.0, driftV = 0.0;   ///< ... and how fast it moves.
        std::uint32_t noise = 0x1234567u;   ///< The noise generator's state (hiss, wander, dropouts).
        /// The level a dropout leaves now, 1 for none ...
        float dropEnv = 1.0f, dropTarget = 1.0f;   ///< ... and the one it is on its way to.
        int dropLeft = 0;              ///< frames the current dropout has to go
        /// Biquad states: the head bump's, left and right, then the treble loss's.
        float bumpL[2] = {0, 0}, bumpR[2] = {0, 0}, lpL[2] = {0, 0}, lpR[2] = {0, 0};   ///< The treble loss's, right.
        /// The dropout's extra dullness, a one-pole's state: left ...
        float darkL = 0.0f, darkR = 0.0f;   ///< ... and right.
        float coef[10] = {};           ///< the head bump's and the treble loss's coefficients
        float coefAge = -1.0f;         ///< the age they were made for
        unsigned int coefRate = 0;   ///< ... and the sample rate.
        // PITCH: the loop's own beat is the transport's times the speed, plus what earlier
        // speeds left it ahead or behind, so a change carries on from where it is
        /// The PITCH speed of the block before (1: as recorded); then the beats earlier speeds left it ahead (or behind) ...
        double vsSpeed = 1.0, vsOffset = 0.0, vsLastBeat = 0.0;   ///< ... and the transport's beat then.
    };

    /// @brief One loop: its audio, how many beats it lasts, and how it plays.
    struct Loop {
        /// Its audio at the looper's rate: left ...
        std::vector<float> left, right;   ///< ... and right, of the same length.
        double beats = 4.0;   ///< How many beats it lasts.
        /// A slice in place: it repeats every @ref period beats (0: its own length), sounding
        /// from @ref start beats into that period for its @ref beats - where it was in the loop
        /// it was cut from, so the slices together play the loop and any can be left out.
        double period = 0.0, start = 0.0;   ///< Where in the period it sounds, in beats.
        std::string name;   ///< As the rack and its files name it.
        bool playing = false;   ///< Whether PLAY is on (it may still wait for @c startBeat).
        double startBeat = -1e9;         ///< PLAY waits for this transport beat (the next division)
        /// @brief What the loop plays through before its rack: the editor's effect, heard live
        ///        while it is chosen and before it is applied. Set under the looper's lock.
        std::shared_ptr<LoopInsert> insert;
        std::vector<float> peaks;        ///< max |sample| per peakFrames, for the screens
        std::shared_ptr<TapeSettings> tape = std::make_shared<TapeSettings>();   ///< Its playback settings, shared with its edited copies; never null as made.
        TapeState tapeState;             ///< audio thread only
        /// @brief Make @c peaks again. Call it after changing the audio.
        void computePeaks();
        std::size_t frames() const { return left.size(); }   ///< @brief Its length in frames.
        bool cassette() const { return tape && tape->playback() == Playback::cassette; }   ///< @brief Whether it plays as a cassette does.
    };
    using LoopPtr = std::shared_ptr<Loop>;   ///< Loops are shared by the racks, the editor and UNDO.

    /// @brief Allocate the ring for @p rate. Control thread, the audio device stopped.
    void prepare(unsigned int rate);
    unsigned int rate() const { return sampleRate; }   ///< @brief The rate of the tapes and the loops, in Hz.

    // --- audio thread ---------------------------------------------------------
    /// @brief Record one block: the input's two channels onto the input tape (as the source
    ///        asks), the output (interleaved, @p channels wide) onto the output tape.
    /// @param inLeft,inRight the input, @p frames each.
    /// @param dryLeft,dryRight the same input before its effects (an insert's, the input's), for
    ///        GRAB DRY; null: the input as it is.
    /// @param mix the output, @p frames times @p channels samples.
    /// @param frames the block's length.
    /// @param channels how many channels @p mix has.
    void capture(const float* inLeft, const float* inRight, const float* dryLeft, const float* dryRight, const float* mix, unsigned int frames,
                 unsigned int channels);
    /// @brief Rack @p rack's playing loops summed into @p left and @p right (which it fills).
    /// @return false when the rack has nothing playing, so its mixer track can rest.
    bool render(int rack, float* left, float* right, unsigned int frames);
    /// @brief Move the beat clock on by @p frames, after every rack has rendered.
    /// @param blockStart the sample clock's frame at the block's start: with a line set, the
    ///        beat clock is the transport's, read from it.
    /// @param frames the block's length.
    void endBlock(unsigned int frames, std::uint64_t blockStart = 0);
    /// @brief The transport to keep time with (the engine's). Unset, the looper keeps its own
    ///        beat clock from setTransport().
    void setLine(const TransportLine* l) { line = l; }

    // --- control thread ------------------------------------------------------
    /// @brief The transport, every frame.
    void setTransport(bool running, double bpm);
    void setSource(Source s) { source.store(static_cast<int>(s), std::memory_order_relaxed); }   ///< @brief Record this from now on. Any thread.
    /// @brief What is recorded; a strip of the mixer counts as @c input. Any thread.
    Source currentSource() const
    {
        const int s = source.load(std::memory_order_relaxed);
        return s >= stripBase ? Source::input : static_cast<Source>(s);   // a strip records as an input does
    }
    /// @brief Any strip of the mixer as the source: @ref stripBase + its mixer track (a bus:
    ///        stripBase + trackCount + bus). Its signal comes in where the input's does.
    static constexpr int stripBase = 100;
    void setSourceCode(int code) { source.store(code, std::memory_order_relaxed); }   ///< @brief Record a @ref Source by number, or a strip. Any thread.
    int sourceCode() const { return source.load(std::memory_order_relaxed); }   ///< @brief The number set last. Any thread.

    /// @brief The peak trace of the last @p beats beats (or, stopped, that long at the tempo),
    ///        @p points of it, oldest first; @p beatOffset gets how far into its last beat the
    ///        trace ends, so the screen can draw the grid where the beats fall.
    ///        The tape is the source's: the output tape for @c output, else the input tape.
    void trace(double beats, int points, std::vector<float>& out, double& beatOffset) const;
    /// @brief Take the last @p beats beats as the pending loop: up to the last whole @p unit
    ///        (in beats) when the transport runs, up to now when it does not. It comes from the
    ///        source's tape, or from the output tape whatever the source when @p fromOutput.
    ///        With @p dry, from the source as it was before its effects (not for the output).
    bool grab(double beats, double unit, bool fromOutput = false, bool dry = false);
    const LoopPtr& pending() const { return pendingLoop; }   ///< @brief The loop grabbed or loaded and not yet in a rack; null for none.
    void discard() { pendingLoop.reset(); }   ///< @brief Drop it.
    /// @brief Hold @p loop as the pending one, as a grab would (a demo, a loaded file).
    void setPending(LoopPtr loop) { pendingLoop = std::move(loop); }
    /// @brief Put the pending loop in rack @p rack. @return its index there, or -1.
    int commit(int rack);
    /// @brief Put @p loop at the end of rack @p rack (a loaded one). @return its index, or -1.
    int add(int rack, LoopPtr loop);
    /// @brief @p loop as its cassette plays it - wow, flutter, saturation, the head bump, hiss,
    ///        dropouts, at its PITCH - rendered into a new loop of its own that plays as recorded.
    ///        A pass is run first so the tape is up to speed and its wander under way. Any thread.
    static LoopPtr renderTape(const Loop& loop, unsigned int rate);

    int rackCount() const;   ///< @brief How many racks are in use.
    bool rackActive(int rack) const { return rack >= 0 && rack < maxRacks && active[static_cast<std::size_t>(rack)]; }   ///< @brief Whether rack @p rack is in use; false for one there is not.
    int addRack();                       ///< @brief @return the new rack, or -1 when all are in use.
    void removeRack(int rack);   ///< @brief Take rack @p rack out of use, with its loops.
    /// @brief The loops of @p rack, as they are now (a copy of the list; the loops are shared).
    std::vector<LoopPtr> loops(int rack) const;
    /// @brief Play or pause a loop. Playing, with @p quantum beats (0: at once) while the
    ///        transport runs, it starts on the next multiple of @p quantum - in time.
    void setPlaying(int rack, int loop, bool on, double quantum = 0.0);
    /// @brief Whether a loop told to play is still waiting for its division.
    bool waiting(int rack, int loop) const;
    /// @brief Play @p only through @p insert, and every other loop through nothing (null for none).
    void setInsert(const LoopPtr& only, std::shared_ptr<LoopInsert> insert);
    void removeLoop(int rack, int loop);   ///< @brief Take loop @p loop out of rack @p rack.
    /// @brief Replace loop @p loop of @p rack with @p edited (an edit made on a copy), or insert
    ///        @p edited after it when @p insertAfter.
    void replaceLoop(int rack, int loop, LoopPtr edited, bool insertAfter = false);

    double beatNow() const { return beatShown.load(std::memory_order_relaxed); }   ///< @brief The clock, for the screens.
    double tempo() const { return wantBpm.load(std::memory_order_relaxed); }       ///< @brief The transport's, as last told.
    bool running() const { return wantRunning.load(std::memory_order_relaxed); }   ///< @brief Whether the transport runs, as last told.

private:
    /// @brief One tape: a ring of audio and its peak trace.
    struct Tape {
        std::vector<float> left, right;
        std::vector<float> peaks;            ///< one point per peakFrames
        float peakHold = 0.0f;
        void prepare(std::size_t frames);
        void put(std::uint64_t at, float l, float r, bool peakDone);
    };
    const Tape& tapeFor(bool output) const { return output ? outputTape : inputTape; }

    unsigned int sampleRate = 0;
    Tape inputTape, outputTape;
    Tape dryTape;   ///< the input tape's source before its effects
    std::atomic<std::uint64_t> written{0};   ///< frames ever written, the same on both tapes
    std::atomic<int> source{static_cast<int>(Source::input)};

    // the beat clock: asked for by the control thread, kept by the audio thread
    std::atomic<bool> wantRunning{false};
    std::atomic<double> wantBpm{120.0};
    bool clockRunning = false;
    double beat = 0.0;                       ///< audio thread: the beat at the start of this block
    const TransportLine* line = nullptr;     ///< the transport, read on the audio thread
    double bpm = 120.0;
    std::atomic<double> beatShown{0.0};
    std::atomic<std::uint64_t> anchorFrame{0};   ///< ring frame where beatAnchor was
    std::atomic<double> beatAnchor{0.0};

    mutable std::mutex lock;
    std::array<std::vector<LoopPtr>, maxRacks> racks;
    std::array<bool, maxRacks> active{};
    LoopPtr pendingLoop;
    std::vector<float> scratchLeft, scratchRight;   ///< audio thread: a loop on its way through its insert
};

/// @brief A loop's insert (see Looper::Loop::insert): processes its stereo block in place.
struct LoopInsert {
    virtual ~LoopInsert() = default;
    /// @brief @p frames of a loop, in place. The audio thread, under the looper's lock: it must not block or allocate.
    virtual void process(float* left, float* right, unsigned int frames) = 0;
};
