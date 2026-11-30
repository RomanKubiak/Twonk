#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <string>

/// @file Mc202.hpp
/// @brief A Roland MC-202 MicroComposer: its monophonic synth (the SH-101's voice) and its
///        two-channel note sequencer, as the owner's manual has them (resources/MC-202_OM.pdf).

/// @brief The MC-202 (the ACID page's third instrument).
///
/// The synth (manual p.61): VCO RANGE 16' / 8' / 4' / 2', PULSE WIDTH (50 % to the minimum) moved
/// by the LFO, by hand or by the envelope, MOD (the LFO on the pitch), TUNE +-100 cents; the SOURCE
/// MIXER - pulse, saw and SUB OSC (1 octave down square, 2 down square, 2 down narrow pulse);
/// a 24 dB VCF, 10 Hz - 20 kHz, RES to self-oscillation, ENV, MOD (the LFO) and KYBD (0 - 100 %);
/// the VCA on the envelope or the gate; one ADSR (A 2 ms - 1.5 s, D 2 ms - 5 s, S, R 1 ms - 5 s);
/// the LFO, triangle, 0.1 - 30 Hz, with a DELAY of 0 - 1 s; PORTAMENTO 0 - 2 s; ACCENT on the VCA,
/// or the VCF and the VCA (SHIFT + ACCENT on the unit).
///
/// The MicroComposer: two channels of notes, each its pitch, its step time (48 to a quarter
/// note: 192 a whole, 24 an eighth, 32 / 16 / 8 the triplets), its gate time (REST, STACC a
/// quarter of the step, NON LEG a half, LEGATO three quarters, TIE the whole), ACCENT and
/// PORTAMENTO (a glide into the note). CH-1 plays the synth here and CH-2 goes out as MIDI (the
/// unit's CV / GATE OUT), or swapped (CHANNEL). It plays with the transport, or on its own at
/// TEMPO with START and STOP; CYCLE loops it.
///
/// Settings from any thread; notes from the MIDI thread (a small queue); the sequence edited on
/// the UI thread and read by the audio thread through a sequence lock; rendered on the audio
/// thread, nothing allocated there.
class Mc202 {
public:
    enum Control : int {
        lfoRate, lfoDelay,
        vcoMod, vcoRange, pulseWidth, pwSource,
        mixPulse, mixSaw, mixSub, subMode,
        vcfFreq, vcfRes, vcfEnv, vcfMod, vcfKybd,
        vcaMode,
        envA, envD, envS, envR,
        tune, portamento, tempo, accent, volume,
        accentMode, cycle, sync, swap,
        controlCount
    };
    struct Spec { const char* key; const char* name; int positions; float def; };
    static const Spec& spec(int c);
    static const char* positionName(int c, int position);

    // --- the sequence --------------------------------------------------------------------------
    static constexpr int maxNotes = 512;   ///< a channel's (the unit holds 2600 steps in all)
    struct Note {
        std::uint8_t pitch = 60;   ///< MIDI note
        std::uint8_t flags = 0;    ///< accent, portamento
        std::uint16_t step = 24;   ///< step time, 48 a quarter note
        std::uint16_t gate = 12;   ///< gate time, the same units (0: a rest)
    };
    static constexpr std::uint8_t accentFlag = 1, portaFlag = 2;
    struct Channel {
        std::array<Note, maxNotes> notes{};
        int count = 0;
    };
    /// @brief A channel's notes as they are (UI thread).
    const Channel& channel(int ch) const { return seq[static_cast<std::size_t>(ch & 1)]; }
    /// @brief Change a channel's notes: @p edit gets the channel to change, then it is published
    ///        to the audio thread (UI thread).
    template <class F> void edit(int ch, F&& f)
    {
        seqVersion.fetch_add(1, std::memory_order_acq_rel);   // odd: being written
        f(seq[static_cast<std::size_t>(ch & 1)]);
        seqVersion.fetch_add(1, std::memory_order_acq_rel);   // even: done
    }
    /// @brief The sequence as session lines ("mc202 CH PITCH STEP GATE FLAGS ...") and back.
    std::string capture() const;
    bool apply(const std::string& line);
    void clearAll();

    Mc202();
    void prepare(unsigned int sampleRate);

    // --- settings, any thread ---------------------------------------------------------------------
    void set(int c, float v) { if (c >= 0 && c < controlCount) controls[static_cast<std::size_t>(c)].store(v, std::memory_order_relaxed); }
    float get(int c) const { return controls[static_cast<std::size_t>(c)].load(std::memory_order_relaxed); }
    std::atomic<bool> on{false};
    std::atomic<bool> transportRunning{false};
    std::atomic<float> transportTempo{120.0f};
    std::atomic<bool> running{false};   ///< its own START / STOP (sync off)

    // --- notes, one producer (MIDI, or the screen's keys): play the synth live -----------------------
    void noteOn(int note, int velocity);
    void noteOff(int note);

    // --- CH-2's notes, out to MIDI: the audio thread puts them, the app takes them -------------------
    struct OutEvent { std::uint64_t frame; std::uint8_t note, velocity; };   ///< velocity 0: off
    bool popOut(OutEvent& e);
    void setFrameCounter(std::uint64_t f) { frameAt = f; }   ///< the block's first frame (audio thread)

    // --- audio thread --------------------------------------------------------------------------------
    bool render(float* left, float* right, unsigned int frames);

    // --- for the screen ------------------------------------------------------------------------------
    int playingIndex(int ch) const { return playIndexShown[static_cast<std::size_t>(ch & 1)].load(std::memory_order_relaxed); }
    bool gateShown() const { return gateLed.load(std::memory_order_relaxed); }
    float lfoShown() const { return lfoLed.load(std::memory_order_relaxed); }

    static float attackSeconds(float k);
    static float decaySeconds(float k);
    static float releaseSeconds(float k);
    static float lfoHz(float k);
    static float tempoBpm(float k) { return 40.0f + 260.0f * k; }

private:
    std::array<std::atomic<float>, controlCount> controls;
    float rate = 48000.0f;
    std::array<Channel, 2> seq;               ///< written by the UI thread
    std::array<Channel, 2> playing;           ///< the audio thread's copy
    std::atomic<unsigned> seqVersion{0};
    unsigned seenVersion = ~0u;

    // the live keys
    struct KeyEvent { std::uint8_t on, note, velocity; };
    std::array<KeyEvent, 64> keys{};
    std::atomic<unsigned> keyHead{0}, keyTail{0};
    std::array<int, 16> held{};
    int heldCount = 0;

    // CH-2 out
    std::array<OutEvent, 256> out{};
    std::atomic<unsigned> outHead{0}, outTail{0};
    void pushOut(OutEvent e);
    std::uint64_t frameAt = 0;
    int outNote = -1;

    // the sequencer
    double pos = 0.0;                         ///< within the current note, in 48ths of a quarter
    std::array<int, 2> index{-1, -1};
    std::array<double, 2> inNote{0.0, 0.0};
    std::array<bool, 2> gateOpen{false, false};
    bool wasPlaying = false;

    // the voice
    float pitch = 60.0f, target = 60.0f;      ///< MIDI notes, gliding
    bool glide = false, accentNow = false, gate = false, gateWas = false;
    double phase = 0.0, subPhase = 0.0, lfoPhase = 0.0;
    float lfoFade = 0.0f;                     ///< the DELAY's fade-in
    enum Stage { idle, attackStage, decayStage, sustainStage, releaseStage };
    Stage stage = idle;
    float env = 0.0f;
    std::array<float, 4> ladder{};
    float ladderOut = 0.0f, dcIn = 0.0f, dcOut = 0.0f, levelSmooth = 0.0f;
    void startNote(int note, bool accented, bool porta, bool legato);

    std::array<std::atomic<int>, 2> playIndexShown{};
    std::atomic<bool> gateLed{false};
    std::atomic<float> lfoLed{0.0f};
};
