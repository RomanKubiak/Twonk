#pragma once

#include "dsp/Types.h"
#include "dsp/design/MatchedDesign.h"
#include "dsp/util/Fft.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <vector>

/// @file Picture.hpp
/// @brief What OPENFILTER's panel draws: the curve as the filters really are, and the spectrum before and after them.
///        Worked out between two blocks, a piece at a time, and only while somebody looks.

namespace openfilter {

constexpr int bands = 16;
constexpr int points = 512;                          ///< of a curve, evenly over 20 Hz to 20 kHz by octaves
inline double hzOf(double share) { return 20.0 * std::pow(1000.0, share); }

/// @brief The curve of a set of bands, in dB. A band is worked out again only when it has changed.
class Response {
public:
    using Row = std::array<float, points>;

    void prepare(double sampleRate)
    {
        rate = sampleRate;
        for (int over = 1, k = 0; k < 2; ++k, over = 4)
            for (int i = 0; i < points; ++i) {
                const double w = 3.14159265358979324 * std::min(hzOf(i / (points - 1.0)) / (rate * over), 0.5), up = std::sin(w) * std::sin(w);
                basis[static_cast<std::size_t>(k)][static_cast<std::size_t>(i)] = {1.0 - up, up, 4.0 * up * (1.0 - up)};
            }
        for (Kept& k : kept) k.any = false;
        moved = true;
    }
    /// @brief The bands as they are now, their gains with what the dynamics add; @p quality as Engine's phaseMode.
    ///        Works out @p some of those that changed; true while there are more.
    bool follow(const std::array<of::BandParams, of::kMaxBands>& set, const std::array<float, bands>& dynamic, double scale, int quality, int some)
    {
        for (int b = 0; b < bands; ++b) {
            of::BandParams p = set[static_cast<std::size_t>(b)];
            Kept& k = kept[static_cast<std::size_t>(b)];
            const bool on = p.used && p.on;
            p.dyn = {};
            if (of::hasGain(p.shape)) p.gainDb = std::clamp(p.gainDb * scale + static_cast<double>(dynamic[static_cast<std::size_t>(b)]), -60.0, 60.0);
            if (k.any && k.on == on && (!on || (k.band == p && k.quality == quality))) continue;
            if (some-- <= 0) return true;
            if (on) draw(p, quality, k.dB);
            k.on = on, k.band = p, k.quality = quality, k.any = moved = true;
        }
        return false;
    }
    bool changed() { return std::exchange(moved, false); }   ///< @brief Whether a curve is other than the last time this was asked.
    /// @brief What a channel gets: every stereo band, and those of @p only.
    void sum(of::Placement only, Row& to) const
    {
        to.fill(0.0f);
        for (const Kept& k : kept)
            if (k.any && k.on && (k.band.place == of::Placement::Stereo || k.band.place == only))
                for (std::size_t i = 0; i < points; ++i) to[i] += k.dB[i];
    }
    /// @brief One band's own curve, straight from its settings.
    void draw(const of::BandParams& p, int quality, Row& to) const
    {
        if (quality >= 2) {   // LINEAR has the analog curve itself
            const of::Prototype analog = of::makePrototype(p);
            for (int i = 0; i < points; ++i) to[static_cast<std::size_t>(i)] = static_cast<float>(analog.magnitudeDb(hzOf(i / (points - 1.0))));
            return;
        }
        const of::DigitalDesign d = of::designBand(p, quality == 1 ? 4.0 * rate : rate);
        const auto& at = basis[quality == 1 ? 1 : 0];
        std::array<double, points> square;
        square.fill(1.0);
        for (int s = 0; s < d.count; ++s) {
            const of::Biquad& q = d.biquads[static_cast<std::size_t>(s)];
            const auto sq = [](double x) { return x * x; };
            const double n0 = sq(q.b0 + q.b1 + q.b2), n1 = sq(q.b0 - q.b1 + q.b2), n2 = -4.0 * q.b0 * q.b2;
            const double d0 = sq(1.0 + q.a1 + q.a2), d1 = sq(1.0 - q.a1 + q.a2), d2 = -4.0 * q.a2;
            for (std::size_t i = 0; i < points; ++i)
                square[i] *= std::max(0.0, n0 * at[i][0] + n1 * at[i][1] + n2 * at[i][2]) / std::max(1e-300, d0 * at[i][0] + d1 * at[i][1] + d2 * at[i][2]);
        }
        for (std::size_t i = 0; i < points; ++i) to[i] = 10.0f * std::log10(static_cast<float>(std::clamp(square[i], 1e-20, 1e20)));
    }

private:
    struct Kept {
        bool any = false, on = false;
        int quality = 0;
        of::BandParams band;
        Row dB{};
    };
    std::array<Kept, bands> kept;
    std::array<std::array<std::array<double, 3>, points>, 2> basis{};
    double rate = 48000.0;
    bool moved = true;
};

/// @brief Two spectra, before and after, in one transform: a column holds the strongest of its bins, in dB, tilted by
///        3 dB an octave round 1 kHz, so that music stands about level. Up at once, down slowly; left and right in
///        turns, which that makes one picture.
class Spectrum {
public:
    static constexpr int size = 4096, columns = 256;
    using Row = std::array<float, 2 * columns>;   ///< before, then after

    Spectrum() : work(size), window(size) { fft.prepare(size); }

    void prepare(double sampleRate)
    {
        for (int i = 0; i < size; ++i) window[static_cast<std::size_t>(i)] = 0.5 - 0.5 * std::cos(6.28318530717958648 * i / size);
        for (int c = 0; c <= columns; ++c) edge[static_cast<std::size_t>(c)] = hzOf((c - 0.5) / (columns - 1.0)) * size / sampleRate;
        clear();
    }
    void clear()
    {
        for (auto& side : heard)
            for (auto& x : side) x.fill(0.0f);
        shown.fill(floor);
    }
    void take(const float* l, const float* r, bool out, int n)   ///< @brief A block's sound; before first, then after (@p out).
    {
        auto& to = heard[out ? 1 : 0];
        for (int i = 0; i < n; ++i) {
            const auto k = static_cast<std::size_t>((at + i) & (size - 1));
            to[0][k] = l[i], to[1][k] = r[i];
        }
        if (out) at = (at + n) & (size - 1);
    }
    /// @brief The next picture, @p seconds after the last.
    const Row& make(double seconds)
    {
        side ^= 1u;
        for (int i = 0; i < size; ++i) {
            const auto k = static_cast<std::size_t>((at + i) & (size - 1));
            const double w = window[static_cast<std::size_t>(i)];
            work[static_cast<std::size_t>(i)] = {w * static_cast<double>(heard[0][side][k]), w * static_cast<double>(heard[1][side][k])};
        }
        fft.transform(work.data(), size, false);
        const float fall = static_cast<float>(seconds) * 36.0f;
        for (int c = 0; c < columns; ++c) {
            const auto C = static_cast<std::size_t>(c);
            const double from = edge[C], upto = edge[C + 1];
            double most[2] = {0.0, 0.0};
            if (upto - from < 1.0) {   // several columns to a bin, down there: between two of them
                const double x = 0.5 * (from + upto);
                const int k = std::clamp(static_cast<int>(x), 1, size / 2 - 2);
                const auto a = powers(k), b = powers(k + 1);
                const double t = std::clamp(x - k, 0.0, 1.0);
                for (std::size_t w = 0; w < 2; ++w) most[w] = a[w] + (b[w] - a[w]) * t;
            } else
                for (int k = std::max(1, static_cast<int>(std::ceil(from))); k < std::min(size / 2, static_cast<int>(std::ceil(upto))); ++k) {
                    const auto a = powers(k);
                    for (std::size_t w = 0; w < 2; ++w) most[w] = std::max(most[w], a[w]);
                }
            const float tilt = 3.0f * std::log2(static_cast<float>(hzOf(c / (columns - 1.0)) / 1000.0));
            for (std::size_t w = 0; w < 2; ++w) {
                float& was = shown[w * columns + C];
                was = std::max(was - fall, std::max(floor, 10.0f * std::log10(static_cast<float>(most[w]) + 1e-12f) + tilt));
            }
        }
        return shown;
    }
    static constexpr float floor = -100.0f;

private:
    /// A bin's power in each: they went in as the real and the imaginary part. A full sine is 0 dB.
    std::array<double, 2> powers(int k) const
    {
        const auto a = work[static_cast<std::size_t>(k)], b = std::conj(work[static_cast<std::size_t>(size - k)]);
        constexpr double scale = 4.0 / (static_cast<double>(size) * size);
        return {std::norm(a + b) * scale, std::norm(a - b) * scale};
    }
    of::Fft fft;
    std::vector<of::Fft::Complex> work;
    std::vector<double> window;
    std::array<std::array<std::array<float, size>, 2>, 2> heard{};   ///< [after][right]
    std::size_t side = 0;
    std::array<double, columns + 1> edge{};
    Row shown{};
    int at = 0;
};

}  // namespace openfilter
