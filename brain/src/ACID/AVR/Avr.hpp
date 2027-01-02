#pragma once

#include "AvrCore.hpp"
#include "NOTES/StepSeq.hpp"

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

/// @file Avr.hpp
/// @brief The ACID page's AVR: a microcontroller that plays. A .hex for an Arduino Uno or Nano runs on a chip in software (AvrCore.hpp),
///        and what its pins do is the sound.

/// @brief An ATmega328P with things soldered to it: eight knobs, its pins to pull, a MIDI socket, a pitch voltage, a gate, a clock, and
///        a jack that goes to a PWM pin, a ladder of resistors or a converter chip. Behind the jack: a resistor and a capacitor, drive, a
///        filter with an envelope, and a VCA for programs that never stop by themselves.
class Avr {
public:
    /// @brief The panel's controls (a knob 0..1, a switch its position), then the step sequencer's. Those before @c volume are what
    ///        a preset sets.
    enum Control : int {
        program, out, mhz, warp, warpKeys,
        pots, pinHolds = pots + 8,
        serial = pinHolds + 14, gateTo, gateIs, pitchTo, touchTo, clockTo, clockEvery,
        rc, drive, filter, cutoff, res, envTo, envDecay,
        keysAs, attack, release, glide, octave, restart, flips,
        volume, resetButton,
        sqKnobs,
        sqGates = sqKnobs + StepSeq::gates, sqFlows = sqKnobs + StepSeq::flows,
        sqRun = sqKnobs + StepSeq::run, sqSync, sqClock, sqWidth, sqDir, sqLength, sqTranspose, sqRange, sqQuant,
        sqDest, sqAmount = sqKnobs + StepSeq::amount, sqPage = sqKnobs + StepSeq::page,
        controlCount = sqKnobs + StepSeq::count
    };
    static int sqKnob(int page, int step) { return sqKnobs + StepSeq::knob(page, step); }   ///< the control of @p step's knob (0..15) on @p page (0..2)
    static int sqGate(int step) { return sqGates + step; }   ///< the control of its SKIP / OFF / ON switch
    static int sqFlow(int step) { return sqFlows + step; }   ///< the control of its STOP / CONT / JUMP switch
    static int sqDestCount();   ///< positions of a page's destination switch
    static int sqDestControl(int d);   ///< @brief What position @p d of that switch goes to: -1 OFF, -2 PITCH, else a control.
    /// @brief A control: its key in the parameters' ids, its name, its positions (0: a knob, 0..1) and its default.
    struct Spec { const char* key; const char* name; int positions; float def; };
    static const Spec& spec(int c);   ///< of control @p c, clamped into the list
    static const char* positionName(int c, int position);   ///< the name of @p position of switch @p c
    static std::string valueText(int c, float v);   ///< @brief A control's value as its panel writes it.

    /// @brief Where the jack may be (@ref out).
    enum Jack : int { automatic, pinD3, pinD5, pinD6, pinD8, pinD9, pinD10, pinD11, fine, stereo9, stereo3, ladder, spi, wire, jacks };

    /// @name Programs: those it comes with, then the user's (Shelf.hpp)
    /// @{
    /// @brief One it comes with: its name, a line about it, what its knobs A0 .. A7 do (null: nothing), and its source in programs/.
    struct Firmware { const char* name; const char* what; std::array<const char*, 8> knobs; const char* source; };
    static constexpr int ownFrom = 16, ownCount = 48;   ///< PROGRAM's positions of the user's
    static const std::vector<Firmware>& firmwares();
    static const std::vector<std::uint8_t>& image(int firmware);   ///< its bytes
    /// @brief A program of the user's: empty bytes when its file is none (@c trouble says why), or there is no file (no name either).
    struct Own { std::string name, trouble; std::vector<std::uint8_t> bytes; std::uint32_t stamp = 0; };
    using Owns = std::array<Own, ownCount>;
    /// @brief The user's programs, for the next block. The one that plays starts again when its file is another. Audio thread.
    /// @return the ones it had, to be deleted elsewhere. Not owned.
    const Owns* setOwns(const Owns* list);
    /// @}

    /// @brief A sound: its name, and the controls that differ from their defaults.
    struct Preset {
        const char* name;
        std::vector<std::pair<int, float>> values;   ///< a @ref Control and its value; those left out go to their defaults
    };
    static const std::vector<Preset>& presets();   ///< the first is the defaults
    static bool ofSound(int c) { return c < volume; }   ///< @brief Whether a preset sets control @p c.

    Avr();
    Avr(const Avr&) = delete;
    Avr& operator=(const Avr&) = delete;
    /// @brief Take the output's rate (Hz; 0 is taken as 48000) and start the program over.
    void prepare(unsigned int sampleRate);
    /// @brief Control @p c to @p v: a knob 0..1, a switch its position. Any thread; an unknown @p c is ignored.
    void set(int c, float v) { if (c >= 0 && c < controlCount) controls[static_cast<std::size_t>(c)].store(v, std::memory_order_relaxed); }
    float get(int c) const { return controls[static_cast<std::size_t>(c)].load(std::memory_order_relaxed); }   ///< as set, without what the sequencer adds; @p c is not checked
    std::atomic<bool> on{false};   ///< the power
    std::atomic<float> midiBend{0.0f};   ///< -1..1

    /// @brief A MIDI note down (velocity 0: up), for the next block. One thread only. A full queue (64) drops the event.
    void noteOn(int note, int velocity);
    void noteOff(int note) { noteOn(note, 0); }   ///< from the thread of @ref noteOn
    void allNotesOff() { panic.store(true, std::memory_order_release); }   ///< any thread: at the next block every key is let go

    /// @brief Render a block, stereo. Audio thread.
    /// @return false when it rests (off, or no key held where keys are the VCA's gate); the block is then left as it was.
    bool render(float* left, float* right, unsigned int frames);
    /// @brief The transport, for the sequencer and the clock pin. Audio thread, before render.
    void setTransport(double beat, double beatsPerFrame, bool running)
    {
        seq.setTransport(beat, beatsPerFrame, running);
        beatNow = beat, perFrame = beatsPerFrame, rolling = running;
    }
    void sqMonitor(bool m) { seq.setMonitor(m); }   ///< being recorded (StepSeq::setMonitor). Audio thread
    void sqReset() { seq.reset(); }   ///< back to the first step. Any thread, as the next two: taken at the next block
    void sqAdvance() { seq.advance(); }   ///< one step on
    void sqJump(int step) { seq.jump(step); }   ///< to @p step (0..15), running again if a STOP halted it
    int sqStepShown() const { return seq.stepShown(); }   ///< -1, or the step it is on
    bool sqHaltedShown() const { return seq.haltedShown(); }   ///< a STOP switch halted it
    bool gateShown() const { return gateLed.load(std::memory_order_relaxed); }   ///< a key or the sequencer holds a note

    /// @brief What the panel shows.
    enum Light : int { lLeft, lRight, lJack, lMhz, lProgram, lResets, lights };
    /// @brief Levels 0..1; the @ref Jack it listens at; the clock in MHz; the program that runs, -1 none; how often its watchdog bit.
    float light(int l) const { return lamps[static_cast<std::size_t>(l)].load(std::memory_order_relaxed); }

    /// @brief What the panel draws of it: memory shared with the core.
    struct View {
        static constexpr unsigned size = 2048, talk = 512, nameLength = 24, troubleLength = 28;
        std::atomic<std::uint32_t> written{0};                        ///< samples ever
        std::array<std::atomic<std::int8_t>, size> left{}, right{};   ///< a ring, behind everything but the volume
        std::array<std::atomic<std::uint8_t>, 2048> ram{};
        std::array<std::atomic<std::uint8_t>, 20> bright{}, mode{};   ///< the pins: how much they are high; 0 in, 1 out, 2 a timer's
        std::atomic<std::uint32_t> pc{0}, stack{0}, bytes{0};         ///< in bytes; the last is the program's size
        std::atomic<std::uint32_t> said{0};                           ///< letters it ever wrote to its serial port
        std::array<std::atomic<char>, talk> text{};                   ///< a ring of them
        std::atomic<std::uint32_t> list{0};                           ///< the names' version
        char names[ownCount][nameLength]{}, troubles[ownCount][troubleLength]{};
    };
    View* view = nullptr;   ///< where to write it, or null. Set from the audio thread; not owned

    /// @name What the controls mean
    /// @{
    static float logHz(float k, float low, float high) { return low * std::pow(high / low, k); }
    static float cutoffHz(float k) { return logHz(k, 30.0f, 18000.0f); }
    static float rcHz(float k) { return logHz(k, 200.0f, 20000.0f); }                ///< at the end: none
    static float driveOf(float k) { return std::pow(40.0f, k); }
    static float attackSeconds(float k) { return 0.001f * std::pow(1000.0f, k); }    ///< 1 ms .. 1 s
    static float releaseSeconds(float k) { return 0.003f * std::pow(1000.0f, k); }   ///< 3 ms .. 3 s
    static float decaySeconds(float k) { return 0.02f * std::pow(200.0f, k); }       ///< 20 ms .. 4 s
    static float glideSeconds(float k) { return k <= 0.005f ? 0.0f : 0.005f * std::pow(200.0f, k); }   ///< 5 ms .. 1 s
    static float warpOf(float k) { return std::exp2(2.0f * k - 1.0f); }              ///< the crystal, an octave either way
    static float flipsPerSecond(float k) { return k <= 0.005f ? 0.0f : 400.0f * k * k * k; }
    static double crystal(int position);   ///< in Hz
    static constexpr double fastest = 24e6;   ///< nothing makes it run faster than this
    /// @}

private:
    void boot();                                     ///< the program PROGRAM says, from its start
    void wireUp(int jack);
    void listenWhere();                              ///< AUTO: which pin is making the sound
    void strike(int note, int velocity);
    void lift(int note);
    void sendHeld();
    void show();

    std::array<std::atomic<float>, controlCount> controls;
    std::array<std::atomic<float>, lights> lamps{};
    std::atomic<bool> panic{false}, gateLed{false};
    StepSeq seq;
    std::array<float, controlCount> modOff{};
    struct Key { std::uint8_t note, velocity; };
    std::array<Key, 64> keys{};
    std::atomic<unsigned> keyHead{0}, keyTail{0};

    avr::Core chip;
    const Owns* owns = nullptr;
    int running = -2;                                ///< the program in it; -1: none
    std::uint32_t runningStamp = 0;
    std::size_t runningBytes = 0;
    float resetWas = -1.0f;
    int wired = -1, found = -1;
    int charging = 0;                    ///< samples in which the capacitor to the jack takes the new pin's level, unheard
    int foundKind = 0;                   ///< of which kind that is: listenWhere()
    std::array<std::uint32_t, avr::sources> movesWas{};
    unsigned sinceLook = 0, sinceShown = 0;
    int mostFine = 0;

    float outRate = 48000.0f;
    std::array<Key, 16> held{};                      ///< as sent, the newest last
    int heldCount = 0;
    std::array<std::uint8_t, 128> sentAs{};          ///< a key's note with the octave it had
    bool hears = false, rolling = false, clockWas = false;
    int seqNote = -1;
    float bendWas = 0.0f;
    double beatNow = 0.0, perFrame = 0.0;
    std::int64_t tickWas = 0;
    double owed = 0.0;                               ///< cycles
    float pitch = 60.0f, amp = 0.0f, env = 0.0f, volNow = 0.0f;
    std::uint32_t dice = 0x2545F491u;
    float flipsOwed = 0.0f;
    std::array<float, 2> dcIn{}, dcOut{}, rcAt{}, s1{}, s2{};
};
