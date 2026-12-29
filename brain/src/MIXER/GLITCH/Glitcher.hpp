#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "MIXER/ALIENATOR/Alienator.hpp"
#include "MIXER/BBD/BucketBrigade.hpp"
#include "Drive.hpp"
#include "MIXER/DROP/DropShifter.hpp"
#include "MIXER/SPRING/Spring.hpp"
#include "MIXER/DRIVE/ToneBender.hpp"

/// @file Glitcher.hpp
/// @brief The GLITCH insert: a pattern of steps on the transport, each passing the sound or
///        breaking it one of thirteen ways.

/// @brief A step sequencer of glitch effects, after the idea of Illformed's Glitch.
namespace glitch {

/// @brief What a step does. Patterns keep these by number, so the order is for good.
enum Effect : int { through, tapeStop, ring, retrigger, shuffle, reverse, crush, gate, echo, stretch, overdrive, bucket, splash, dive, random, effectCount };
constexpr int cut = effectCount;        ///< Added to a step's effect: a new block starts here, even after the same effect.
constexpr int codes = 2 * effectCount;  ///< Codes a step has.

constexpr int patterns = 4, steps = 32;
constexpr int stepsPerValue = 4;        ///< Steps packed in one value, base @ref codes, the first the lowest.
constexpr int valuesPerPattern = steps / stepsPerValue;
constexpr float valueTop = static_cast<float>(codes * codes * codes * codes - 1);   ///< Under a million: a session keeps six digits.

/// @brief The values, in the cell's order.
enum Param : int {
    pRun, pPattern, pLength, pStep, pAmount, pSeed, pSmooth, pShape, pMix, pLevel, pHold,
    pStop, pSpin,                    // tapeStop
    pFreq, pSweep,                   // ring
    pRepeat, pPitch, pDecay,         // retrigger
    pSlice, pReach,                  // shuffle
    pBack, pSpeed,                   // reverse
    pRate, pBits, pMode,             // crush
    pGate, pWidth,                   // gate
    pTime, pFeedback,                // echo
    pStretch, pGrain,                // stretch
    pModel, pDrive, pTone,           // overdrive
    pClock, pDepth, pRegen,          // bucket
    pCoil, pTail, pSplash,           // splash
    pDrop, pGlide,                   // dive
    pSteps, paramCount = pSteps + patterns * valuesPerPattern
};

constexpr int sizes = 8;             ///< Choices of a slice's length.
double sizeSteps(int index);         ///< @brief A slice's length in steps: 4, 2, 1, 1/2, 1/3, 1/4, 1/6, 1/8.
double stepBeats(int index);         ///< @brief STEP's length in beats: 1/32, 1/16, 1/8T, 1/8.
float ringHz(float value);           ///< @brief FREQ: 20 Hz to 5 kHz.

/// @brief Four steps written as characters: '.' through, '1'..'9' and 'J'..'M' the effects, 'R' random;
///        'a'..'m' and 'r' the same, starting a new block.
constexpr float packed(const char* four)
{
    int value = 0;
    for (int i = stepsPerValue - 1; i >= 0; --i) {
        const char c = four[i];
        int code = 0;
        if (c >= '1' && c <= '9') code = c - '0';
        else if (c == 'R') code = random;
        else if (c >= 'J' && c <= 'M') code = c - 'A' + 1;
        else if (c >= 'a' && c <= 'm') code = c - 'a' + 1 + cut;
        else if (c == 'r') code = random + cut;
        value = value * codes + code;
    }
    return static_cast<float>(value);
}
void unpack(float value, int* four);                  ///< @brief The four codes in a value.
void written(float value, char* text);                ///< @brief The same, as @ref packed reads them; five characters.

/// @brief The values a fresh cell has. Pattern A breaks the ends of its bars, B never rests, C is
///        random all along, D is empty.
constexpr std::array<float, paramCount> defaults = {
    1.0f, 0.0f, 32.0f, 1.0f, 1.0f, 1.0f, 0.25f, 0.0f, 1.0f, 0.0f, 0.0f,
    0.6f, 0.0f,
    0.45f, 0.0f,
    3.0f, 0.0f, 0.2f,
    2.0f, 8.0f,
    1.0f, 1.0f,
    0.6f, 6.0f, 0.0f,
    3.0f, 0.5f,
    3.0f, 0.6f,
    3.0f, 60.0f,
    3.0f, 0.6f, 0.5f,
    0.4f, 0.5f, 0.7f,
    0.4f, 0.5f, 0.8f,
    -12.0f, 0.5f,
    packed("...."), packed("..33"), packed("...."), packed("5566"), packed("...."), packed("..44"), packed("..77"), packed("3311"),
    packed("7777"), packed("33cc"), packed("JJJJ"), packed("5555"), packed("KKKK"), packed("8888"), packed("LLMM"), packed("6611"),
    packed("RRrR"), packed("rRrR"), packed("rRrR"), packed("rRrR"), packed("rRrR"), packed("rRrR"), packed("rRrR"), packed("rRrR"),
};

/// @brief The sequencer and its effects, stereo. Only the effect that sounds costs anything, and
///        the spring while it rings on after its block. Adds no delay. No allocation after prepare.
class Glitcher {
public:
    void prepare(float sampleRate);   ///< @brief Size the history and clear it. Allocates.
    void reset();                     ///< @brief Clear the history; the next block starts afresh.
    /// @brief Process a stereo block in place; @p v holds @c paramCount values, @p beat the transport's
    ///        at the first frame and @p beatsPerFrame its pace.
    void process(float* left, float* right, unsigned int frames, const float* v, double beat, double beatsPerFrame);
    int effect() const { return voices[current].effect; }   ///< @brief What sounds now (RANDOM: what it drew).
    int step() const { return at; }                          ///< @brief The pattern's step now, 0..31.

private:
    static constexpr unsigned int chunk = 128;   ///< Frames rendered at once.
    static constexpr int taps = 12;              ///< Echoes heard at most.

    /// @brief A place the history is read from; a jump leaves the old place in a short crossfade.
    struct Head {
        double pos = 0, oldPos = 0;
        double speed = 1, oldSpeed = 1;
        float gain = 1, oldGain = 1;
        int fade = 0, fadeLength = 1;
    };
    /// @brief One block of the pattern, sounding or being faded out of.
    struct Voice {
        int effect = through;
        std::int64_t block = -1;      ///< the step it began at
        double start = 0;             ///< the frame it began at
        std::int64_t age = 0;         ///< frames since
        double length = 1, stepFrames = 1;
        std::uint32_t dice = 1;
        Head head;
        double next = 0;              ///< the age of the next slice
        int count = 0;                ///< slices so far
        double slice = 1;
        double phase = 0;             ///< the ring modulator's
        float gate = 1;
        std::array<float, taps> echoes{};
        int echoCount = 0;
        float echoScale = 1;
        std::array<double, 2> grain{};   ///< the stretcher's two grains: where each starts
        double hop = 1;
        alien::Unit crusher;
        std::array<odyssey::Drive, 2> drives;
        std::array<ToneBender, 2> benders;
        bbd::Unit chips;
        drop::Shifter shifter;
    };

    std::array<float, 2> read(double pos) const;
    std::array<float, 2> play(Head& h) const;
    static void jump(Head& h, double pos, double speed, float gain, int length);
    double edge(const float* v) const;
    void change(int effect, std::int64_t block, double frames, double stepFrames, std::uint32_t dice, const float* v);
    void onStep(const float* v, std::int64_t absolute, double stepFrames);
    void render(Voice& voice, const float* inL, const float* inR, float* outL, float* outR, unsigned int frames, const float* v);

    void splashOver(float* left, float* right, unsigned int frames, unsigned int done, float mixStep, float levelStep, const float* v);

    std::vector<float> past;          ///< the history, left and right in turn
    std::uint64_t mask = 0, write = 0;
    float rate = 48000.0f;
    std::array<Voice, 2> voices;
    std::size_t current = 0;
    spring::Tank tank;                ///< SPRING's, one for all blocks: it rings on after them
    float send = 0.0f;                ///< how much of the input goes into it
    int ringing = 0;                  ///< frames of near silence before it stops, 0 stopped
    int fade = 0, fadeLength = 1;     ///< frames left of the crossfade from the other voice
    std::int64_t lastStep = INT64_MIN;
    int at = 0;
    int held = 0;                     ///< the pad held, 0 none
    bool running = true;
    float mix = 1.0f, level = 1.0f;   ///< where the last block ended
    bool fresh = true;
};

}  // namespace glitch
