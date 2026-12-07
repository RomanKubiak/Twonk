#pragma once

#include <array>
#include <atomic>
#include <cstdint>

/// @file ProOne.hpp
/// @brief A Sequential Circuits Pro-One: two VCOs, noise, a four-pole resonant lowpass, two ADSRs,
///        the LFO/CLOCK, the MODULATION matrix, glide, the arpeggiator and the 40-note sequencer -
///        and the mods of tellun.com/proone (oscillator A's triangle, coloured noise, inverted LFO
///        and sample & hold, resonance as a destination, the filter envelope inverted).

/// @brief One Pro-One (the ACID page has two).
///
/// As the operation manual (CM 100B, 5/81) has it:
///
/// - OSC A: one-octave FREQUENCY, four-position OCTAVE, SAW and PULSE switches (both on: summed,
///   neither: silent), PULSE WIDTH 0 - 100 % (silent at the ends), SYNC to OSC B. Always played
///   by the keyboard.
/// - OSC B: the same plus TRIANGLE, LO FREQ (sub-audio) and KYBD (off: it ignores the keys).
/// - MIXER: OSC A, OSC B and NOISE into the filter.
/// - FILTER: 24 dB/octave lowpass, self-oscillating above about 7 on RESONANCE; ENVELOPE AMOUNT
///   and KEYBOARD AMOUNT (tracking the keys at about 7.5).
/// - Two ADSRs, 2 ms to 6 s a stage, released from wherever the key lets go.
/// - LFO/CLOCK 0.1 - 30 Hz, SAW, TRIANGLE and PULSE switches (summed); it clocks the arpeggiator,
///   the sequencer and REPEAT.
/// - MODULATION: FIL ENV, OSC B and LFO, each an AMOUNT and a ROUTE (WHEEL or DIRECT); OSC A
///   FREQ, OSC A PW, OSC B FREQ, OSC B PW and FILTER each take the WHEEL bus (scaled by the mod
///   wheel), nothing, or the DIRECT bus. OSC B on OSC A FREQ is audio-rate FM.
/// - GLIDE: RATE, and AUTO (only between keys held legato).
/// - MODE: NORMAL (lowest key, single trigger) or RETRIG (the last key, a gate each); REPEAT
///   (gates at the clock rate); DRONE (the gate held on). With REPEAT or DRONE the keys only
///   change the pitch.
/// - ARPEGGIATE UP or UP/DOWN over the keys held, latched by RECORD while it runs.
/// - SEQUENCER: 40 notes shared by SEQ 1 and SEQ 2, recorded a key at a time (a rest: RECORD to
///   PLAY and back), played at the clock rate, transposed by a key from C1 (MIDI 48).
///
/// Settings from any thread (the parameters "proone.N.*"), notes from the MIDI thread through a
/// small queue, rendered on the audio thread; nothing allocates there.
class ProOne {
public:
    /// @brief Every control on the panel and the mods', as a value: a knob 0..1, a switch its
    ///        position (0 the top / left one as printed).
    enum Control : int {
        // MODULATION
        modEnvAmount, modEnvRoute, modOscBAmount, modOscBRoute, modLfoAmount, modLfoRoute,
        destAFreq, destAPw, destBFreq, destBPw, destFilter,
        // OSCILLATOR A
        aFreq, aOctave, aSaw, aPulse, aPw, aSync,
        // OSCILLATOR B
        bFreq, bOctave, bSaw, bTri, bPulse, bPw, bLoFreq, bKybd,
        // LFO/CLOCK, SEQUENCER, ARPEGGIATE, MODE
        lfoFreq, lfoSaw, lfoTri, lfoPulse, seqBank, seqRecord, arpMode, retrig, repeat, drone,
        // MIXER, GLIDE
        mixA, mixB, mixNoise, glideRate, glideAuto,
        // FILTER
        cutoff, resonance, filterEnv, filterKybd, fAttack, fDecay, fSustain, fRelease,
        // AMPLIFIER, and the right-hand column
        aAttack, aDecay, aSustain, aRelease, masterTune, volume,
        // the tellun mods, and the clock from the transport
        aTriMix, noiseColour, lfoSource, destRes, envInvert, clockSync,
        modWheel,
        // the step sequencer under the panel: per step a knob on each page and two switches,
        // then its own controls (see sqKnob, sqGate, sqFlow)
        sqKnobs,
        sqGates = sqKnobs + 3 * 16,   ///< SKIP / OFF / ON
        sqFlows = sqGates + 16,       ///< STOP / CONT / JUMP
        sqRun = sqFlows + 16, sqSync, sqClock, sqWidth, sqDir, sqLength, sqTranspose, sqRange, sqQuant,
        sqDest,                       ///< a page's destination: OFF, PITCH or a knob (sqDestControl)
        sqAmount = sqDest + 3,        ///< a page's amount, 0..1 for -1..+1
        sqPage = sqAmount + 3,        ///< the page the screen shows
        controlCount
    };
    /// @brief What a control is: its parameter key, name, positions (0: a knob) and default.
    struct Spec {
        const char* key;
        const char* name;
        int positions;
        float def;
    };
    static const Spec& spec(int c);
    /// @brief A switch's position names, top to bottom ("WH", "OFF", "DIR").
    static const char* positionName(int c, int position);

    // --- the step sequencer -----------------------------------------------------------------
    /// 16 steps; on each of its 3 pages a step has a knob, and each page goes to a destination -
    /// PITCH (then the sequencer plays the voice: the gates from the steps' ON switches and the
    /// PULSE WIDTH, the keys transposing it) or any of the panel's knobs, its step's value
    /// added there, scaled by the page's amount. It runs FREE at its CLOCK, or on the
    /// transport's beat at the CLOCK's note value (TEMPO).
    static constexpr int sqSteps = 16, sqPages = 3;
    static int sqKnob(int page, int step) { return sqKnobs + page * sqSteps + step; }
    static int sqGate(int step) { return sqGates + step; }
    static int sqFlow(int step) { return sqFlows + step; }
    /// @brief How many destinations a page can take, and what position @p d is: -1 OFF,
    ///        -2 PITCH, else the knob (a control).
    static int sqDestCount();
    static int sqDestControl(int d);
    /// @brief What the CLOCK knob at @p k says: a rate (FREE) or a note value (TEMPO).
    static float sqHz(float k);
    static double sqBeats(float k);
    static const char* sqDivisionName(float k);

    void sqReset() { sqResetReq.fetch_add(1, std::memory_order_relaxed); }    ///< @brief Back to the first step.
    void sqAdvance() { sqStepReq.fetch_add(1, std::memory_order_relaxed); }   ///< @brief One step on, now.
    /// @brief To step @p step now (its JUMP switch), running again if a STOP halted it.
    void sqJump(int step) { sqJumpTo.store(step, std::memory_order_relaxed); sqJumpReq.fetch_add(1, std::memory_order_release); }
    int sqStepShown() const { return sqLed.load(std::memory_order_relaxed); }   ///< -1, or the step it is on
    bool sqHaltedShown() const { return sqHaltLed.load(std::memory_order_relaxed); }

    /// @brief The transport, for TEMPO: its beat at the block's first frame, beats per frame,
    ///        and whether it plays. Audio thread, before render.
    void setTransport(double beat, double beatsPerFrame, bool running) { tBeat = beat; tBeatsPerFrame = beatsPerFrame; tRunning = running; }

    static constexpr int memorySize = 40;   ///< the sequencer's notes, both banks
    static constexpr int rest = -1;          ///< a step that plays nothing

    ProOne();
    void prepare(unsigned int sampleRate);

    // --- settings, any thread ---------------------------------------------------------------
    void set(int c, float v) { if (c >= 0 && c < controlCount) controls[static_cast<std::size_t>(c)].store(v, std::memory_order_relaxed); }
    float get(int c) const { return controls[static_cast<std::size_t>(c)].load(std::memory_order_relaxed); }
    std::atomic<bool> on{false};
    std::atomic<float> bend{0.0f};        ///< the pitch wheel, -1..1 (a fifth each way)
    std::atomic<bool> transportRunning{false};
    std::atomic<float> transportTempo{120.0f};

    // --- notes, one producer (the MIDI thread or the screen's keys) ----------------------------
    void noteOn(int note, int velocity);
    void noteOff(int note);
    void allNotesOff();

    // --- the sequencer's memory: the audio thread records it, the session keeps it ---------------
    /// @brief The memory as it is now: @p notes (rest for a rest), SEQ 1's length then SEQ 2's.
    void memory(std::array<int, memorySize>& notes, int& seq1, int& seq2) const;
    /// @brief Replace the memory (a session loaded); the lengths are clamped to fit.
    void setMemory(const std::array<int, memorySize>& notes, int seq1, int seq2);
    /// @brief Bumped each time the audio thread records into the memory.
    unsigned memoryVersion() const { return memVersion.load(std::memory_order_acquire); }

    // --- audio thread ------------------------------------------------------------------------
    /// @brief Render a block (mono, into both). @return false when it is off and silent.
    bool render(float* left, float* right, unsigned int frames);

    // --- for the screen ----------------------------------------------------------------------
    bool gateShown() const { return gateLed.load(std::memory_order_relaxed); }
    int noteShown() const { return noteLed.load(std::memory_order_relaxed); }
    int stepShown() const { return stepLed.load(std::memory_order_relaxed); }   ///< -1, or the step playing
    float lfoShown() const { return lfoLed.load(std::memory_order_relaxed); }

    /// @brief Seconds of an envelope stage for knob @p k: 2 ms .. 6 s.
    static float stageSeconds(float k);
    /// @brief The LFO's rate for knob @p k: 0.1 .. 30 Hz.
    static float lfoHz(float k);

private:
    std::array<std::atomic<float>, controlCount> controls;
    float rate = 48000.0f;

    // the note queue (single producer, the audio thread consumes)
    struct Event { std::uint8_t on, note, velocity; };
    std::array<Event, 64> queue{};
    std::atomic<unsigned> qHead{0}, qTail{0};
    std::atomic<bool> panic{false};
    void push(Event e);

    // keys and what they play (audio thread)
    std::array<int, 16> held{};   ///< the keys down, in the order they went
    int heldCount = 0;
    std::array<int, 16> latched{};   ///< the arpeggiator's notes, latched by RECORD
    int latchedCount = 0;
    bool latching = false;
    void keyDown(int note);
    void keyUp(int note);

    // the sequencer's memory (written here, read by the screen through memory())
    std::array<std::atomic<int>, memorySize> mem;
    std::atomic<int> len1{0}, len2{0};
    std::atomic<unsigned> memVersion{0};
    void record(int bank, int note);
    int recordedThisTake = 0;
    bool wasRecording = false;
    float sinceToPlay = 10.0f;   ///< seconds since RECORD went to PLAY (a rest if it comes back soon)
    int lastBank = 1;            ///< the bank switch last block (1: OFF)

    // the clock and what it drives
    double clockPhase = 0.0;
    bool clockHigh = false;      ///< the clock's first half (REPEAT's and a step's gate)
    int arpIndex = -1, arpDir = 1, seqIndex = -1;
    int transpose = 0;           ///< the sequencer's, from C1
    int stepNote = -1;           ///< what the arpeggiator or the sequencer plays
    bool stepGate = false;

    // the voice
    int keyNote = 48;            ///< the pitch the keyboard asks for (MIDI note)
    bool keyGate = false;
    bool gateWas = false;
    bool legato = false;         ///< the new key came while another was held (AUTO glide)
    float glideNote = 48.0f;
    double phaseA = 0.0, phaseB = 0.0, lfoPhase = 0.0;
    float lfoSah = 0.0f;
    struct Env {
        enum Stage { idle, attack, decay, sustain, release } stage = idle;
        float level = 0.0f;
        void gate(bool on) { stage = on ? attack : (stage == idle ? idle : release); }
        float tick(float a, float d, float s, float r);   ///< per-sample coefficients
    } fEnv, aEnv;
    std::array<float, 4> ladder{};
    float ladderOut = 0.0f;
    float dcIn = 0.0f, dcOut = 0.0f;
    float pink[3] = {0.0f, 0.0f, 0.0f}, red = 0.0f;
    float levelSmooth = 0.0f;
    std::uint32_t seed = 0x2545F491u;
    float noise();   ///< white, -1..1

    // the step sequencer (audio thread, but the requests)
    int sqStepNext(int length);             ///< the step it goes to next, -1 none (all skipped)
    void sqLand(int step);                  ///< on @p step: its gate, and a STOP halts it there
    int sqPos = -1, sqDirNow = 1;
    double sqPhase = 0.0;                   ///< FREE: through the step, 0..1
    long long sqLastDiv = 0;
    bool sqDivKnown = false;                ///< TEMPO: sqLastDiv says where it was
    bool sqHalted = false, sqWasRun = false, sqWasTransport = false;
    bool sqStepGate = false, sqGateWas = false, sqLanded = false;
    int sqKeyShift = 0;                     ///< the keys' transpose, from C1
    std::array<int, sqSteps> sqFlowWas{};
    unsigned sqResetSeen = 0, sqStepSeen = 0, sqJumpSeen = 0;
    std::atomic<unsigned> sqResetReq{0}, sqStepReq{0}, sqJumpReq{0};
    std::atomic<int> sqJumpTo{-1};
    std::array<float, controlCount> modOff{};   ///< what the pages add to the knobs this block
    double tBeat = 0.0, tBeatsPerFrame = 0.0;
    bool tRunning = false;
    std::atomic<int> sqLed{-1};
    std::atomic<bool> sqHaltLed{false};

    std::atomic<bool> gateLed{false};
    std::atomic<int> noteLed{-1}, stepLed{-1};
    std::atomic<float> lfoLed{0.0f};
};
