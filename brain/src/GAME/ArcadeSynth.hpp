#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <string>

/// @file ArcadeSynth.hpp
/// @brief The strip's GAME: its sound effects, synthesized, on a mixer strip of their own.
///
/// Every effect is one voice of a small synth: an oscillator (or pitched noise) whose pitch
/// sweeps from PITCH by SWEEP semitones over TIME (again every REPEAT), white NOISE mixed in, a
/// TONE low-pass, CRUSH (fewer bits, a lower rate), WARBLE (a fast vibrato), an attack and an
/// exponential DECAY. Each effect's twelve controls are parameters ("sfx.blast.decay"), edited
/// on the CHIP page and kept with the session; a hit carries a copy of them, so the audio side
/// reads nothing shared.
namespace arcade {

/// @brief The game's sounds.
enum class Sound : int { launch, blast, incoming, split, cityLost, wave, bonus, empty, over, count };
constexpr int soundCount = static_cast<int>(Sound::count);   ///< sounds, each with its controls

/// @brief A sound's controls, each 0..1 as its knob turns.
enum Control : int { cWave, cPitch, cSweep, cTime, cAttack, cDecay, cNoise, cTone, cCrush, cWarble, cRepeat, cLevel, controlCount };
/// @brief The oscillator's waves; noise is a new random level each half cycle, so it has a pitch.
enum Wave : int { sine, square, saw, triangle, noise, waveCount };

/// @brief A sound's controls, by @ref Control, each 0..1.
using Values = std::array<float, controlCount>;

const char* soundKey(Sound s);    ///< @brief Its part of a parameter's id: "launch".
const char* soundName(Sound s);   ///< @brief As the screens show it: "LAUNCH".
const char* controlKey(int c);    ///< @brief "pitch".
const char* controlName(int c);   ///< @brief "PITCH".
const char* waveName(int w);      ///< @brief "SQUARE".
/// @brief The factory sound @p s.
const Values& defaults(Sound s);
/// @brief Control @p c at @p v, as shown: "440 Hz", "-24 st", "120 ms".
std::string text(int c, float v);

// what the knobs mean
int waveOf(float v);                 ///< @brief SINE .. NOISE.
float pitchHz(float v);              ///< @brief 30 Hz .. 4 kHz.
float sweepSemitones(float v);       ///< @brief -48 .. +48.
float sweepSeconds(float v);         ///< @brief 5 ms .. 3 s.
float attackSeconds(float v);        ///< @brief 0 .. 300 ms.
float decaySeconds(float v);         ///< @brief 10 ms .. 4 s.
float toneHz(float v);               ///< @brief 100 Hz .. 16 kHz.
float repeatSeconds(float v);        ///< @brief 0 (off) or 20 ms .. 500 ms.

/// @brief One effect to play: the sound's controls as they are, where it is and how.
struct Hit {
    Sound sound = Sound::launch;   ///< which it is; the synth goes by @c values
    Values values{};   ///< copied, so a knob turned later does not reach it
    float pan = 0.0f;     ///< -1 left .. 1 right
    float pitch = 1.0f;   ///< a ratio on PITCH
    float gain = 1.0f;   ///< over LEVEL, 0..4
};

/// @brief The effects' synth. @ref play from the control thread, @ref render on the audio thread.
class Synth {
public:
    static constexpr int voices = 24;   ///< effects at once; one more takes the oldest's
    void setSampleRate(float rate);   ///< Hz. While the audio device is stopped; it stops every voice
    /// @brief Queue @p hit. @return false when the queue is full (it is dropped).
    bool play(const Hit& hit);
    /// @brief Stop every voice at the next block, and drop the hits still queued.
    void silence() { hush.store(true, std::memory_order_release); }
    /// @brief The block, into @p left and @p right (overwritten). @return whether anything
    ///        sounded; both are silent when not.
    bool render(float* left, float* right, int frames);
    /// @brief Voices sounding at the last block's end. Any thread.
    int sounding() const { return active.load(std::memory_order_relaxed); }

private:
    struct Voice {
        bool on = false;
        unsigned age = 0;
        int wave = square;
        float t = 0.0f, f0 = 440.0f, semis = 0.0f, sweepT = 0.1f, attack = 0.0f, decay = 0.2f, noiseMix = 0.0f;
        float lp = 0.5f, crush = 0.0f, warble = 0.0f, repeat = 0.0f, gain = 0.0f, gl = 1.0f, gr = 1.0f;
        double phase = 0.0;
        float noiseHeld = 0.0f, lp1 = 0.0f, lp2 = 0.0f, held = 0.0f;
        int holdLeft = 0, hold = 1;
        float levels = 4096.0f;
    };
    void start(const Hit& h);
    float white();

    static constexpr unsigned queueSize = 64;
    std::array<Hit, queueSize> queue{};
    std::atomic<unsigned> head{0}, tail{0};   ///< written by play, read by render
    std::array<Voice, voices> voice{};
    float rate = 48000.0f;
    std::uint32_t seed = 0x2545F491u;
    unsigned age = 0;
    std::atomic<int> active{0};
    std::atomic<bool> hush{false};
};

}  // namespace arcade
