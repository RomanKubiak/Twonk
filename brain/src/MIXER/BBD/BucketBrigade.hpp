#pragma once

#include <cstdint>
#include <vector>

/// @file BucketBrigade.hpp
/// @brief The BBD cell's chip: a bucket-brigade delay, as src/MIXER/BBD/main.cpp runs it.
namespace bbd {

/// @brief The panel, in this order: STAGES the option's index (@c stagesOf), the rest 0..1.
enum Param { pTime, pStages, pRate, pDepth, pFeedback, pMix, pSpread, pTone, pAge, pDrive, paramCount };
constexpr int stageCount = 5;   ///< 256 .. 4096
inline int stagesOf(int index) { return 256 << (index < 0 ? 0 : index >= stageCount ? stageCount - 1 : index); }
float timeSeconds(float value);     ///< 0.5 ms .. 1 s
float rateHz(float value);          ///< 0.02 .. 20 Hz
float toneHz(float value);          ///< 1.5 .. 15 kHz
float feedbackAmount(float value);  ///< -0.95 .. +0.95

/// @brief A bucket-brigade delay: chorus, flanger and the short dark echo of the MN3005 family.
///
/// Modelled as the chip works, not as a delay line with a filter on it. The signal is sampled
/// into a chain of STAGES buckets by a clock, and each clock tick moves every charge on by one,
/// so the delay is stages / clock. A longer time is a slower clock, and that is the whole
/// character: the anti-alias and reconstruction filters (4-pole, as the pedals' are) are held
/// below half the clock, so a long delay on few stages loses its highs; what the filters let
/// through above that folds back as aliasing; the clock itself whines through once it falls
/// into the audio band; and every charge leaks for as long as it is held, so a long delay is
/// quieter and noisier. A compander (the NE570 the pedals use) squeezes the signal into the
/// chain and back out, and the input clips softly as the chips do. Modulating the time moves
/// the clock, so the pitch bends the way a BBD's does. After Raffel & Smith (DAFx 2010) and
/// Holters & Parker (DAFx 2018) in what it keeps; simpler in how it filters.
class Unit {
public:
    static constexpr int maxStages = 4096;
    void prepare(float rate);   ///< @brief Allocate the chains (not on the audio thread).
    void reset();               ///< @brief Empty them. Audio thread.
    /// @brief Process a stereo block in place with @p values (@ref Param; STAGES the option's
    ///        index, the rest 0..1). @p time (or null: values[pTime]) is TIME sample by sample.
    void process(float* left, float* right, unsigned int frames, const float* values, const float* time);

private:
    /// @brief A 2-pole low-pass (RBJ), one channel, its cutoff moved often.
    struct Lp2 {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f, z1 = 0.0f, z2 = 0.0f;
        void set(float hz, float q, float rate);
        float run(float x)
        {
            const float y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };
    struct Chain {
        std::vector<float> buckets;
        int pos = 0;
        double clock = 0.0;              ///< ticks owed, 0..1 of the next one
        float before = 0.0f;             ///< the filtered input at the last sample, to sample between
        float held = 0.0f;               ///< what the output holds since the last tick
        float bleed = 1.0f;              ///< the clock's sign, flipping each tick
        Lp2 aa[2], rec[2];               ///< anti-alias and reconstruction, 2 x 2 poles each
        float cut = -1.0f;               ///< the cutoff they are set to
        float last = 0.0f;               ///< the output, for FEEDBACK
        float compEnv = 0.0f, expEnv = 0.0f;
        float dcIn = 0.0f, dcOut = 0.0f;
        std::uint32_t seed = 1;
    };
    Chain chains[2];
    float fs = 48000.0f;
    double lfo = 0.0;                    ///< its LFO's phase, 0..1
    int held = 0;                        ///< the stages the chains hold now (a change empties them)
};

}  // namespace bbd
