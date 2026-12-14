#pragma once

#include <atomic>
#include <cstdint>

/// @file Alienator.hpp
/// @brief A decimator after the Frostwave Sonic Alienator pedal: a 12-bit converter run at a
///        reduced sample rate, its sample word mangled bit by bit, and a resonant low-pass before
///        or after it.
///
/// Read from the pedal's panel; how the original treats its bits is not published, so the modes
/// are this file's reading of their names, to be tuned against the pedal by ear:
///  - INPUT DRIVE into a converter that clips softly; SAMPLE RATE a sample-and-hold with no
///    anti-alias filter in front, so it aliases as the pedal does.
///  - The sample becomes a 12-bit word (offset binary, as a converter gives it), then:
///      MAGNITUDE  the low bits truncated: BITS 12 .. 1
///      BINARY     one bit plane taken out: BITS 12 the least significant .. 1 the most
///      FOLD I-IV  past a bit's weight the bits under it are mirrored, so the wave folds back:
///                 I at bit 10, IV at bit 7 (more folds); then BITS truncates
///      SWAP I     the word's two halves exchanged; SWAP II its bits in reverse order
///  - CUTOFF / RESO a 2-pole resonant low-pass that saturates, PRE or POST the converter.
///  - RHYTHM: as on the pedal, the selector's second click on a mode makes its LED blink and the
///    decimation rhythmic - on for the first half of each PERIOD, off (the plain signal, through
///    the filter) for the second, a few ms crossfaded, PERIOD a note value on the transport.
/// The word's bits that toggled over the last block are published (activity()); the cell (main.cpp)
/// makes them its bit meters, for the panel's ring.
namespace alien {

enum Param { drive, rate, mode, depth, cutoff, reso, orient, output, mix, rhythm, period, paramCount };
enum Mode { magnitude, binary, fold1, fold2, fold3, fold4, swap1, swap2, modeCount };
const char* modeName(int mode);

float driveDb(float v);     ///< 0 .. +30 dB
float rateHz(float v);      ///< 100 Hz .. 48 kHz
int depthBits(float v);     ///< 1 .. 12
float cutoffHz(float v);    ///< 40 Hz .. 18 kHz
float outputDb(float v);    ///< -24 .. +12 dB (0.667 is 0 dB)
constexpr int periodCount = 8;
const char* periodName(int index);   ///< "1/32" .. "2 BARS"
double periodBeats(int index);
/// @brief activity()'s bit for the rhythm's gate (on: decimating).
constexpr std::uint32_t gateBit = 1u << 16;

class Unit {
public:
    void prepare(float rate);
    void reset();
    /// @brief Process a stereo block in place with the slot's values (Param order).
    /// @p beat is the transport's beat at the block's first frame, @p beatsPerFrame its pace,
    /// @p running whether it plays (stopped, the rhythm keeps the tempo on its own).
    void process(float* left, float* right, unsigned int frames, const float* values, double beat, double beatsPerFrame,
                 bool running);
    /// @brief The 12-bit word's bits that changed in the last block (bit 11 the most significant).
    std::uint32_t activity() const { return toggled.load(std::memory_order_relaxed); }   ///< and gateBit

private:
    struct Channel {
        float held = 0.0f;                  ///< the converter's output, held between samples
        std::uint32_t last = 2048;          ///< the last word, for the toggles
        float ic1 = 0.0f, ic2 = 0.0f;       ///< the filter
        float dcX = 0.0f, dcY = 0.0f;
    };
    float filter(Channel& c, float x) const;
    float convert(Channel& c, float x, int mode, int bits, std::uint32_t& toggles) const;
    float fs = 48000.0f;
    double phase = 1.0;                     ///< the sample-and-hold's clock, a sample due at >= 1
    float a1 = 1.0f, a2 = 0.0f, a3 = 0.0f, k = 2.0f;   ///< the filter's coefficients this block
    double ownBeat = 0.0;                   ///< the rhythm's beat, carried between blocks
    double lastBlockBeat = -1.0;            ///< the transport's beat last seen
    float gate = 1.0f;                      ///< the decimation's share now, 0..1 (crossfaded)
    Channel ch[2];
    std::atomic<std::uint32_t> toggled{0};
};

}  // namespace alien
