#pragma once

#include <array>
#include <complex>
#include <cstdint>
#include <vector>

/// @file Voices.hpp
/// @brief The ACID LAMA's singers taken from recordings: what a voice file holds, and the throat that sings with it.

namespace lama {
/// @brief A voice file (voices/*.voice, made by brain/tools/voices.py), unpacked.
///
/// No recording is in it: for each vowel the envelope of the spectrum, at a low, a middle and a high part of the
/// person's range, and that of the breath; how the envelope, the pitch and the level waver over two seconds; and, of
/// one who growls or screams, a few seconds of the texture with the vowel taken out.
struct Voice {
    static constexpr int bands = 64, zones = 3, vowels = 5, frames = 200;   ///< frames: hundredths of a second
    using Bands = std::array<float, bands>;                                 ///< dB
    std::array<float, zones> centre{};                                      ///< each zone's middle, a MIDI note
    std::array<std::array<Bands, vowels>, zones> tone{}, air{};
    std::array<Bands, frames> shimmer{};
    std::array<float, frames> cents{}, level{};
    std::vector<float> texture;                                             ///< loops; empty: a voice that sings
    bool rough() const { return !texture.empty(); }
    static const Voice& of(int singer);   ///< @p singer from 0: soprano, alto, tenor, bass, growler, screamer
    static constexpr int count = 6;
};

/// @brief What a note begins with.
enum class Say : int { open, la, ba, ma, count };
/// @brief How far the mouth is shut @p seconds into a note that begins with @p say: 1 on the consonant, 0 the vowel.
float shutAt(Say say, float seconds);
/// @brief What a mouth shut for @p say takes off at @p hz, in dB (0 or less).
float shutDb(Say say, float hz);

/// @brief Sings with a Voice: keeps the burst a cycle of the throat makes, and the noise or texture beside it.
///
/// Every @c hop samples the envelope of this moment (vowel, pitch, head, throat, mouth) becomes a minimum-phase
/// impulse, which the LAMA's singers add into their rings once a cycle; the breath, or a rough voice's texture, is
/// filtered with the same envelope in overlapping frames.
class Throat {
public:
    static constexpr int size = 1024, hop = 256;
    /// @brief What it sings now.
    struct Mouth {
        float vowel = 0.5f, note = 60.0f, hz = 261.0f, head = 1.0f, breath = 0.25f, throat = 0.55f;
        Say say = Say::open;
        float since = 1.0f;   ///< seconds since the note began
        int voices = 1;
        std::array<float, 6> detune{}, left{}, right{};   ///< each singer's, in semitones, and gains
    };
    void prepare(float sampleRate);   ///< allocates
    void begin(std::uint32_t dice);   ///< a note: a rough voice starts elsewhere in its texture
    /// @brief Make what the next @c hop samples need. Audio thread.
    void next(const Voice& voice, const Mouth& mouth);
    /// @brief One cycle into @p ring (a power of two long) from @p from on; @p ratio is this singer's head beside the others'.
    void burst(float* ring, unsigned mask, unsigned from, float late, float ratio) const;
    float bedL(int i) const { return outL[static_cast<std::size_t>(i)]; }   ///< @p i of the hop's samples
    float bedR(int i) const { return outR[static_cast<std::size_t>(i)]; }
    float cents(int singer) const { return waverCents[static_cast<std::size_t>(singer)]; }   ///< how far off the pitch wavers
private:
    using Complex = std::complex<float>;
    void transform(std::vector<Complex>& x, bool back) const;
    float rate = 48000.0f;
    std::vector<Complex> turns, work;
    std::vector<unsigned> swaps;
    std::vector<float> window, impulse, outL, outR;
    std::vector<float> gains, airs;
    std::vector<float> binHz;
    std::array<double, 6> reading{};
    std::array<float, 6> waverCents{};
    float clock = 0.0f;
    std::uint32_t seed = 0x51A3u;
};
}  // namespace lama
