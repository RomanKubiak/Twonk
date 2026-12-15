#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

/// @file Granulator.hpp
/// @brief The GRAINS insert's granulator, after Boris (github.com/glesdora/boris-granular-station,
///        GPL v3): its scheduler, grains and envelopes, written anew without RNBO and in stereo.

/// @brief A live granulator: the last ten seconds of the input, played back in grains.
namespace grains {

/// @brief The values, in the cell's order.
enum Param : int {
    pDensity, pChance, pJitter, pSync, pNote, pRhythm,   // when grains start
    pLength, pLengthRandom, pShape,                      // how long they are, and their envelope
    pPosition, pDrift, pFreeze,                          // where in the past they play
    pPitch, pPitchRandom, pReverse,                      // how
    pPan, pVolumeRandom,                                 // how loud, and where
    pGain, pFeedback, pLevel, pMix, pMute, paramCount
};

constexpr int voices = 24;              ///< Grains at once; more are not started.
constexpr float history = 10.0f;        ///< How far back POSITION and DRIFT reach, seconds.
constexpr float maxFeedback = 0.9f;     ///< FEEDBACK's top.

/// @brief The values a fresh cell has: Boris's own, with half the dry signal, a little drift and spread.
constexpr std::array<float, paramCount> defaults = {0.52f, 1.0f, 0.0f, 0.0f, 3.0f, 0.0f, 0.5f, 0.0f, 1.0f, 0.02f, 0.2f,
                                                    0.0f,  0.0f, 0.0f, 0.0f, 0.5f, 0.0f, 1.0f, 0.0f, 1.0f, 0.5f,  0.0f};

float lengthMs(float value);                       ///< @brief LENGTH in ms: 20 to 2000.
float grainsPerSecond(float density, float ms);    ///< @brief What DENSITY makes of grains this long: fewer of long ones.
/// @brief The beats between grains in SYNC: @p note 0..6 is 1/64..1/1, @p rhythm straight, dotted, triplet.
double beatsPerGrain(int note, int rhythm);
/// @brief The grain envelope at @p x (0..1): @p shape 0 a quick attack, 1 a bell, 2 a swell that stops short,
///        and everything between.
float envelope(float shape, float x);

/// @brief The granulator, stereo. No allocation after prepare.
class Granulator {
public:
    void prepare(float sampleRate);   ///< @brief Size the history and clear it. Allocates.
    void reset();                     ///< @brief Clear the history and stop every grain.
    /// @brief Process a stereo block in place; @p v holds @ref paramCount values, @p beat the transport's
    ///        at the first frame and @p beatsPerFrame its pace.
    void process(float* left, float* right, unsigned int frames, const float* v, double beat, double beatsPerFrame);
    int active() const;                                        ///< @brief Grains sounding or waiting.
    unsigned int started() const { return startedCount; }      ///< @brief Grains started since prepare, for the tests.

private:
    static constexpr unsigned int chunk = 64;   ///< Frames rendered at once: the feedback's delay.
    static constexpr int tableSize = 256;
    static constexpr unsigned int lookahead = 96;   ///< The limiter's, frames.

    struct Grain {
        bool on = false;
        unsigned int wait = 0;        ///< frames until it starts
        std::uint64_t at = 0;         ///< where it reads: a frame, 32 bits of fraction
        std::int64_t step = 0;        ///< each frame's move, the same format
        float phase = 0.0f, phaseStep = 0.0f;   ///< through its envelope, 0..1
        float left = 0.0f, right = 0.0f;
        float behind = 0.0f;          ///< where it will start, frames behind the writing
    };

    float random();
    void launch(const float* v, unsigned int wait);
    void schedule(const float* v, unsigned int frames, double beat, double beatsPerFrame);
    void render(float* left, float* right, unsigned int frames);
    void limit(float* left, float* right, unsigned int frames);

    std::vector<float> past;          ///< the history, left and right in turn
    std::uint32_t mask = 0;
    std::uint32_t write = 0;          ///< the next frame written
    std::uint32_t frozenAt = 0;       ///< where the writing was when FREEZE came on
    bool frozen = false;
    std::uint32_t runOn = 0;          ///< frames still recorded after FREEZE, for the grains under way
    float rate = 48000.0f;
    std::array<Grain, voices> grains{};
    std::array<float, tableSize + 1> table{};
    float tableShape = -1.0f;
    float phase = 0.0f;               ///< the free clock's
    double lastStep = -1.0;           ///< the grid step SYNC was in
    std::uint32_t seed = 1;
    unsigned int startedCount = 0;
    std::array<std::array<float, chunk>, 2> back{};   ///< the grains' last 64 frames, for FEEDBACK
    unsigned int backAt = 0;
    std::array<float, 2> dcIn{}, dcOut{};
    std::array<std::array<float, lookahead>, 2> ahead{};
    unsigned int aheadAt = 0;
    float gain = 1.0f;                ///< the limiter's, on its way to @ref hold
    float hold = 1.0f;                ///< the gain the loudest peak coming needs
    unsigned int held = 0;            ///< frames until that peak is out
    std::array<float, 4> smooth{};    ///< GAIN, FEEDBACK, LEVEL and MIX where the last block ended
    bool fresh = true;
};

}  // namespace grains
