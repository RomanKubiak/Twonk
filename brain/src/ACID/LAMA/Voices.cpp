#include "Voices.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

/// @file Voices.cpp
/// @brief The recorded singers' data and the throat that sings with it (Voices.hpp).

// the voice files, carried in the program. Their recordings: voices/README.md
// carries: voices/*.voice
#define TWONK_VOICE(name)                                                                                                                                   \
    asm(".pushsection .rodata\n.balign 8\n.globl twonk_voice_" #name "\n.hidden twonk_voice_" #name "\ntwonk_voice_" #name ":\n.incbin \"ACID/LAMA/voices/" #name ".voice\"\n.popsection\n"); \
    extern "C" __attribute__((visibility("hidden"))) const unsigned char twonk_voice_##name[];
TWONK_VOICE(soprano)
TWONK_VOICE(alto)
TWONK_VOICE(tenor)
TWONK_VOICE(bass)
TWONK_VOICE(growler)
TWONK_VOICE(screamer)

namespace lama {
namespace {
constexpr float pi = 3.14159265f, tau = 6.28318531f;
constexpr float dbToLog = 0.11512925f;   // ln(10) / 20
constexpr float loud = 0.155f, loudRough = 0.13f;   // a voice's rms: beside the monk's to the ear

Voice unpack(const unsigned char* p)
{
    Voice v;
    std::uint32_t head[5];
    std::memcpy(head, p + 4, sizeof head);
    if (std::memcmp(p, "TWV1", 4) != 0 || head[0] != Voice::bands || head[1] != Voice::zones || head[2] != Voice::vowels || head[3] != Voice::frames) return v;
    p += 4 + sizeof head;
    std::memcpy(v.centre.data(), p, sizeof v.centre);
    p += sizeof v.centre;
    const auto words = [&p](float* to, std::size_t n, float by) {
        for (std::size_t k = 0; k < n; ++k, p += 2) {
            std::int16_t w;
            std::memcpy(&w, p, 2);
            to[k] = static_cast<float>(w) * by;
        }
    };
    const auto bytes = [&p](float* to, std::size_t n, float by) {
        for (std::size_t k = 0; k < n; ++k) to[k] = static_cast<float>(static_cast<std::int8_t>(*p++)) * by;
    };
    for (auto* table : {&v.tone, &v.air})
        for (auto& zone : *table)
            for (auto& vowel : zone) words(vowel.data(), vowel.size(), 0.01f);
    for (auto& f : v.shimmer) bytes(f.data(), f.size(), 1.0f / 20.0f);
    bytes(v.cents.data(), v.cents.size(), 1.0f / 3.0f);
    bytes(v.level.data(), v.level.size(), 1.0f / 20.0f);
    v.texture.resize(head[4]);
    words(v.texture.data(), v.texture.size(), 1.0f / 2900.0f);
    return v;
}
float erb(float hz) { return 21.4f * std::log10(1.0f + 0.00437f * hz); }
float smooth(float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }
}  // namespace

const Voice& Voice::of(int singer)
{
    static const std::array<Voice, count> all = {unpack(twonk_voice_soprano), unpack(twonk_voice_alto), unpack(twonk_voice_tenor),
                                                 unpack(twonk_voice_bass), unpack(twonk_voice_growler), unpack(twonk_voice_screamer)};
    return all[static_cast<std::size_t>(std::clamp(singer, 0, count - 1))];
}

float shutAt(Say say, float t)
{
    switch (say) {
    case Say::la: return 1.0f - smooth((t - 0.070f) / 0.045f);
    case Say::ba: return 1.0f - smooth((t - 0.050f) / 0.028f);
    case Say::ma: return 1.0f - smooth((t - 0.085f) / 0.035f);
    default: return 0.0f;
    }
}

float shutDb(Say say, float hz)
{
    // each a few corners over log frequency
    const auto along = [hz](std::initializer_list<std::pair<float, float>> corners) {
        const std::pair<float, float>* was = corners.begin();
        if (hz <= was->first) return was->second;
        for (const auto& c : corners) {
            if (hz < c.first) return was->second + (c.second - was->second) * std::log(hz / was->first) / std::log(c.first / was->first);
            was = &c;
        }
        return was->second;
    };
    switch (say) {
    case Say::la: return along({{380, -8}, {700, -17}, {1200, -13}, {1900, -20}, {2800, -16}, {4000, -26}});      // the tongue up: a side way out
    case Say::ba: return along({{160, -9}, {300, -20}, {600, -46}, {2000, -60}});                                  // the lips shut: a hum in the cheeks
    case Say::ma: return along({{280, -5}, {420, -10}, {600, -22}, {1000, -20}, {2200, -28}, {4000, -40}});                    // through the nose
    default: return 0.0f;
    }
}

void Throat::prepare(float sampleRate)
{
    rate = sampleRate;
    turns.resize(size / 2);
    for (int k = 0; k < size / 2; ++k) turns[static_cast<std::size_t>(k)] = std::polar(1.0f, -tau * static_cast<float>(k) / size);
    swaps.assign(size, 0);
    for (unsigned k = 1, r = 0; k < size; ++k) {
        unsigned bit = size >> 1;
        for (; r & bit; bit >>= 1) r ^= bit;
        r |= bit;
        swaps[k] = r;
    }
    work.assign(size, {});
    window.resize(size);
    for (int k = 0; k < size; ++k) window[static_cast<std::size_t>(k)] = std::sin(pi * (static_cast<float>(k) + 0.5f) / size);
    impulse.assign(size + 2, 0.0f);
    outL.assign(size, 0.0f);
    outR = outL;
    gains.assign(size / 2 + 1, 0.0f);
    airs = gains;
    binHz.resize(gains.size());
    for (std::size_t k = 0; k < binHz.size(); ++k) binHz[k] = static_cast<float>(k) * rate / size;
    clock = 0.0f;
    (void)Voice::of(0);   // unpacked here, not in the audio thread
}

void Throat::begin(std::uint32_t dice)
{
    for (std::size_t v = 0; v < reading.size(); ++v) reading[v] = static_cast<double>((dice + 0x9E3779B9u * (static_cast<std::uint32_t>(v) + 1u)) >> 8);
}

void Throat::transform(std::vector<Complex>& x, bool back) const
{
    for (unsigned k = 1; k < size; ++k)
        if (k < swaps[k]) std::swap(x[k], x[swaps[k]]);
    float* const d = reinterpret_cast<float*>(x.data());
    const float sign = back ? -1.0f : 1.0f;
    for (int half = 1; half < size; half *= 2) {
        const int stride = size / 2 / half;
        for (int at = 0; at < size; at += 2 * half)
            for (int k = 0; k < half; ++k) {
                const Complex w = turns[static_cast<std::size_t>(k * stride)];
                const float wr = w.real(), wi = sign * w.imag();
                float *const a = d + 2 * (at + k), *const b = a + 2 * half;
                const float re = b[0] * wr - b[1] * wi, im = b[0] * wi + b[1] * wr;
                b[0] = a[0] - re, b[1] = a[1] - im;
                a[0] += re, a[1] += im;
            }
    }
}

void Throat::next(const Voice& voice, const Mouth& m)
{
    // how it wavers, each singer elsewhere in it
    clock += static_cast<float>(hop) / rate * 100.0f;
    if (clock >= Voice::frames) clock -= Voice::frames;
    const auto frameAt = [this](float ahead, float& x) {
        const float p = std::fmod(clock + ahead, static_cast<float>(Voice::frames));
        const int k = std::min(static_cast<int>(p), Voice::frames - 1);
        x = p - static_cast<float>(k);
        return static_cast<std::size_t>(k);
    };
    for (std::size_t v = 0; v < waverCents.size(); ++v) {
        float x;
        const std::size_t k = frameAt(37.0f * static_cast<float>(v), x), l = (k + 1) % Voice::frames;
        waverCents[v] = voice.cents[k] + (voice.cents[l] - voice.cents[k]) * x;
    }
    float wx;
    const std::size_t w0 = frameAt(0.0f, wx), w1 = (w0 + 1) % Voice::frames;

    // the envelope of this moment over the bands
    int zone = m.note >= voice.centre[1] ? 1 : 0;
    const std::size_t z0 = static_cast<std::size_t>(zone), z1 = z0 + 1;
    const float zx = std::clamp((m.note - voice.centre[z0]) / std::max(1.0f, voice.centre[z1] - voice.centre[z0]), 0.0f, 1.0f);
    const float vp = std::clamp(m.vowel, 0.0f, 1.0f) * static_cast<float>(Voice::vowels - 1);
    const std::size_t v0 = static_cast<std::size_t>(std::min(static_cast<int>(vp), Voice::vowels - 2)), v1 = v0 + 1;
    const float vx = vp - static_cast<float>(v0);
    Voice::Bands tone, air;
    for (std::size_t b = 0; b < tone.size(); ++b) {
        const auto of = [&](const auto& t) {
            const float low = t[z0][v0][b] + (t[z0][v1][b] - t[z0][v0][b]) * vx, high = t[z1][v0][b] + (t[z1][v1][b] - t[z1][v0][b]) * vx;
            return low + (high - low) * zx;
        };
        tone[b] = of(voice.tone) + voice.shimmer[w0][b] + (voice.shimmer[w1][b] - voice.shimmer[w0][b]) * wx;
        air[b] = of(voice.air);
    }
    const bool rough = voice.rough();
    const float shut = shutAt(m.say, m.since), tilt = (m.throat - 0.55f) * 9.0f;
    const float bandOf = static_cast<float>(Voice::bands - 1) / (erb(20000.0f) - erb(60.0f)), first = erb(60.0f);
    constexpr std::size_t half = size / 2;
    // on to the transform's bins; first without the consonant, for the loudness is the vowel's
    float sum = 0.0f;
    const float harmonic = m.hz / binHz[1];
    for (std::size_t k = 0; k <= half; ++k) {
        const float hz = binHz[k] / m.head, p = std::clamp((erb(hz) - first) * bandOf, 0.0f, static_cast<float>(Voice::bands) - 1.001f);
        const std::size_t b = static_cast<std::size_t>(p);
        const float x = p - static_cast<float>(b);
        float press = hz > 500.0f ? tilt * std::min(4.0f, std::log2(hz / 500.0f)) : 0.0f;
        if (hz > 20000.0f || binHz[k] > rate * 0.45f) press -= 60.0f;
        if (hz < 60.0f) press -= (60.0f - hz) * 0.5f;
        gains[k] = (tone[b] + (tone[b + 1] - tone[b]) * x + press) * dbToLog;
        airs[k] = (air[b] + (air[b + 1] - air[b]) * x + 0.5f * press) * dbToLog;
        if (rough) sum += std::exp(2.0f * gains[k]);
    }
    if (rough) sum *= 1.0f / static_cast<float>(half);   // white in, its mean square is the loudness
    else
        for (float at = harmonic; at < static_cast<float>(half); at += harmonic) {
            const std::size_t k = static_cast<std::size_t>(at);
            sum += 0.5f * std::exp(2.0f * (gains[k] + (gains[k + 1] - gains[k]) * (at - static_cast<float>(k))));
        }
    const float even = std::log(rough ? loudRough : loud) - 0.5f * std::log(std::max(1e-12f, sum)) + dbToLog * (voice.level[w0] + (voice.level[w1] - voice.level[w0]) * wx);
    const float pop = m.say == Say::ba && m.since > 0.045f && m.since < 0.060f ? 14.0f * dbToLog : 0.0f;   // the lips let go
    for (std::size_t k = 0; k <= half; ++k) {
        const float less = shut > 0.0f ? shut * shutDb(m.say, std::max(60.0f, binHz[k])) * dbToLog : 0.0f;
        gains[k] += even + less;
        airs[k] += even + less + pop;
    }

    if (!rough) {   // the burst: minimum phase, by way of the cepstrum
        for (std::size_t k = 0; k <= half; ++k) work[k] = gains[k];
        for (std::size_t k = 1; k < half; ++k) work[size - k] = work[k];
        transform(work, true);
        work[0] *= 1.0f / size, work[half] *= 1.0f / size;
        for (std::size_t k = 1; k < half; ++k) work[k] = work[k].real() * (2.0f / size), work[k + half] = 0.0f;
        work[0].imag(0.0f), work[half].imag(0.0f);
        transform(work, false);
        for (std::size_t k = 0; k < size; ++k) {
            const float a = std::exp(work[k].real());
            work[k] = Complex(a * std::cos(work[k].imag()), a * std::sin(work[k].imag()));
        }
        transform(work, true);
        const float by = 0.5f * rate / m.hz / size;   // a partial is 2 |H| hz / rate
        impulse[0] = 0.0f;
        constexpr int fade = size / 4;
        for (int k = 0; k < size; ++k) {
            const float down = k < size - fade ? 1.0f : 0.5f + 0.5f * std::cos(pi * static_cast<float>(k - size + fade) / fade);
            impulse[static_cast<std::size_t>(k) + 1] = work[static_cast<std::size_t>(k)].real() * by * down;
        }
        impulse[size + 1] = 0.0f;
    }

    // the breath or the texture: a frame of it, left and right as one, through the envelope
    std::copy(outL.begin() + hop, outL.end(), outL.begin()), std::fill(outL.end() - hop, outL.end(), 0.0f);
    std::copy(outR.begin() + hop, outR.end(), outR.begin()), std::fill(outR.end() - hop, outR.end(), 0.0f);
    const auto dice = [this] {
        seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
        return static_cast<float>(static_cast<std::int32_t>(seed)) * (1.7320508f / 2147483648.0f);   // of rms 1
    };
    if (rough) {
        const float breath = m.breath * m.breath * 1.2f;
        for (Complex& c : work) c = Complex(breath * dice(), breath * dice());
        const std::size_t length = voice.texture.size();
        for (int v = 0; v < m.voices; ++v) {
            const std::size_t i = static_cast<std::size_t>(v);
            const double step = static_cast<double>(std::clamp(std::exp2((m.note + m.detune[i] - 60.0f) / 12.0f), 0.2f, 4.0f) * 48000.0f / rate);
            double at = std::fmod(reading[i], static_cast<double>(length));
            reading[i] = at + step * hop;
            for (Complex& c : work) {
                const std::size_t a = static_cast<std::size_t>(at), b = a + 1 < length ? a + 1 : 0;
                const float x = static_cast<float>(at - static_cast<double>(a)), y = voice.texture[a] + (voice.texture[b] - voice.texture[a]) * x;
                c += Complex(y * m.left[i], y * m.right[i]);
                if ((at += step) >= static_cast<double>(length)) at -= static_cast<double>(length);
            }
        }
    } else {
        if (m.breath <= 0.001f && pop == 0.0f) return;
        // a quarter of BREATH is the person's own
        const float own = std::pow(std::max(m.breath, pop > 0.0f ? 0.25f : 0.0f) * 4.0f, 1.5f) * std::sqrt(0.5f * rate);
        for (Complex& c : work) c = Complex(own * dice(), own * dice());
    }
    for (std::size_t k = 0; k < size; ++k) work[k] *= window[k];
    transform(work, false);
    const std::vector<float>& g = rough ? gains : airs;
    for (std::size_t k = 0; k <= half; ++k) {
        const float a = std::exp(g[k]) * (0.5f / size);   // the windows of four frames add up to 2
        work[k] *= a;
        if (k > 0 && k < half) work[size - k] *= a;
    }
    transform(work, true);
    for (std::size_t k = 0; k < size; ++k) outL[k] += work[k].real() * window[k], outR[k] += work[k].imag() * window[k];
}

void Throat::burst(float* ring, unsigned mask, unsigned from, float late, float ratio) const
{
    const int count = std::min(size, static_cast<int>((static_cast<float>(size) - late) / ratio));
    float at = late * ratio;
    for (int n = 0; n < count; ++n, at += ratio) {
        const int k = static_cast<int>(at);
        const float x = at - static_cast<float>(k);
        const float *const h = impulse.data() + k;
        ring[(from + static_cast<unsigned>(n)) & mask] += ratio * (h[0] + (h[1] - h[0]) * x);
    }
}
}  // namespace lama
