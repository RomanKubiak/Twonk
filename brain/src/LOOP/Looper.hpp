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
struct LoopInsert;   // below: what a loop can play through

/// so an edit never blocks it (it renders silence for the block instead).
class Looper {
public:
    static constexpr int maxRacks = 8;
    static constexpr int ringSeconds = 64;
    static constexpr int peakFrames = 128;   ///< input frames per point of the peak trace

    /// @brief What the live view shows and GRAB takes; @c output is the output tape.
    enum class Source : int { input, inputLeft, inputRight, output, count };
    static const char* sourceName(int source);

    /// @brief How a loop is played back: as recorded, or off a worn cassette.
    enum class Playback : int { digital, cassette };

    /// @brief A cassette's settings, each 0..1. Shared by a loop and its edited copies, and
    ///        set from the screen while the audio thread reads them, so atomics.
    struct TapeSettings {
        std::atomic<int> mode{static_cast<int>(Playback::digital)};
        std::atomic<float> wow{0.35f};         ///< the slow pitch waver (capstan, reel)
        std::atomic<float> flutter{0.3f};      ///< the fast one, with a little scrape
        std::atomic<float> age{0.4f};          ///< treble lost, head bump, wear
        std::atomic<float> saturation{0.35f};  ///< how hard the tape is driven
        std::atomic<float> hiss{0.25f};
        std::atomic<float> dropouts{0.1f};     ///< how often the oxide lets go for a moment
        std::atomic<float> shownSpeed{0.0f};   ///< the tape's speed now (0 stopped .. 1), for the reels on screen
        /// PITCH, as the Yamaha MT4X's: the playback speed, -0.1 .. +0.1 (10 % down or up),
        /// pitch and tempo together, for either playback. Off 0 the loop drifts off the bar
        /// as a varispeeded tape does; the transport starting puts it back on.
        std::atomic<float> varispeed{0.0f};
        Playback playback() const { return static_cast<Playback>(mode.load(std::memory_order_relaxed)); }
        void copyFrom(const TapeSettings& o);
    };
    /// @brief A ready-made cassette: its name and settings.
    struct TapePreset {
        const char* name;
        float wow, flutter, age, saturation, hiss, dropouts;
    };
    static constexpr int tapePresetCount = 4;
    static const TapePreset& tapePreset(int index);
    static void applyPreset(TapeSettings& t, int index);

    /// @brief What a cassette loop's playback carries from sample to sample. Audio thread.
    struct TapeState {
        double speed = 0.0;            ///< the tape's speed, 0..1: it winds down on PAUSE, up on PLAY
        double lag = 0.0;              ///< frames the tape is behind the transport (a start's wind-up, taken back)
        double wowC = 1.0, wowS = 0.0, flutC = 1.0, flutS = 0.0, flut2C = 1.0, flut2S = 0.0;   ///< phasors
        double drift = 0.0, driftV = 0.0;   ///< the slow wander, a damped random walk
        std::uint32_t noise = 0x1234567u;
        float dropEnv = 1.0f, dropTarget = 1.0f;
        int dropLeft = 0;              ///< frames the current dropout has to go
        float bumpL[2] = {0, 0}, bumpR[2] = {0, 0}, lpL[2] = {0, 0}, lpR[2] = {0, 0};   ///< biquad states
        float darkL = 0.0f, darkR = 0.0f;   ///< the dropout's extra dullness
        float coef[10] = {};           ///< the head bump's and the treble loss's coefficients
        float coefAge = -1.0f;         ///< the age they were made for
        unsigned int coefRate = 0;
        // PITCH: the loop's own beat is the transport's times the speed, plus what earlier
        // speeds left it ahead or behind, so a change carries on from where it is
        double vsSpeed = 1.0, vsOffset = 0.0, vsLastBeat = 0.0;
    };

    /// @brief One loop: its audio, how many beats it lasts, and how it plays.
    struct Loop {
        std::vector<float> left, right;
        double beats = 4.0;
        /// A slice in place: it repeats every @ref period beats (0: its own length), sounding
        /// from @ref start beats into that period for its @ref beats - where it was in the loop
        /// it was cut from, so the slices together play the loop and any can be left out.
        double period = 0.0, start = 0.0;
        std::string name;
        bool playing = false;
        double startBeat = -1e9;         ///< PLAY waits for this transport beat (the next division)
        /// @brief What the loop plays through before its rack: the editor's effect, heard live
        ///        while it is chosen and before it is applied. Set under the looper's lock.
        std::shared_ptr<LoopInsert> insert;
        std::vector<float> peaks;        ///< max |sample| per peakFrames, for the screens
        std::shared_ptr<TapeSettings> tape = std::make_shared<TapeSettings>();
        TapeState tapeState;             ///< audio thread only
        void computePeaks();
        std::size_t frames() const { return left.size(); }
        bool cassette() const { return tape && tape->playback() == Playback::cassette; }
    };
    using LoopPtr = std::shared_ptr<Loop>;

    /// @brief Allocate the ring for @p rate. Control thread, the audio device stopped.
    void prepare(unsigned int rate);
    unsigned int rate() const { return sampleRate; }

    // --- audio thread ---------------------------------------------------------
    /// @brief Record one block: the input's two channels onto the input tape (as the source
    ///        asks), the output (interleaved, @p channels wide) onto the output tape.
    /// @param dryLeft,dryRight the same input before its effects (an insert's, the input's), for
    ///        GRAB DRY; null: the input as it is.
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
    void setSource(Source s) { source.store(static_cast<int>(s), std::memory_order_relaxed); }
    Source currentSource() const
    {
        const int s = source.load(std::memory_order_relaxed);
        return s >= stripBase ? Source::input : static_cast<Source>(s);   // a strip records as an input does
    }
    /// @brief Any strip of the mixer as the source: @ref stripBase + its mixer track (a bus:
    ///        stripBase + trackCount + bus). Its signal comes in where the input's does.
    static constexpr int stripBase = 100;
    void setSourceCode(int code) { source.store(code, std::memory_order_relaxed); }
    int sourceCode() const { return source.load(std::memory_order_relaxed); }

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
    const LoopPtr& pending() const { return pendingLoop; }
    void discard() { pendingLoop.reset(); }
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

    int rackCount() const;
    bool rackActive(int rack) const { return rack >= 0 && rack < maxRacks && active[static_cast<std::size_t>(rack)]; }
    int addRack();                       ///< @brief @return the new rack, or -1 when all are in use.
    void removeRack(int rack);
    /// @brief The loops of @p rack, as they are now (a copy of the list; the loops are shared).
    std::vector<LoopPtr> loops(int rack) const;
    /// @brief Play or pause a loop. Playing, with @p quantum beats (0: at once) while the
    ///        transport runs, it starts on the next multiple of @p quantum - in time.
    void setPlaying(int rack, int loop, bool on, double quantum = 0.0);
    /// @brief Whether a loop told to play is still waiting for its division.
    bool waiting(int rack, int loop) const;
    /// @brief Play @p only through @p insert, and every other loop through nothing (null for none).
    void setInsert(const LoopPtr& only, std::shared_ptr<LoopInsert> insert);
    void removeLoop(int rack, int loop);
    /// @brief Replace loop @p loop of @p rack with @p edited (an edit made on a copy), or insert
    ///        @p edited after it when @p insertAfter.
    void replaceLoop(int rack, int loop, LoopPtr edited, bool insertAfter = false);

    double beatNow() const { return beatShown.load(std::memory_order_relaxed); }   ///< @brief The clock, for the screens.
    double tempo() const { return wantBpm.load(std::memory_order_relaxed); }       ///< @brief The transport's, as last told.
    bool running() const { return wantRunning.load(std::memory_order_relaxed); }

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
    virtual void process(float* left, float* right, unsigned int frames) = 0;
};
