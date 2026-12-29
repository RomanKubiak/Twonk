#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

/// @file Asrc.hpp
/// @brief Asynchronous sample rate conversion between two devices that each run on a clock of
///        their own: a ring written by one and read, at a steered ratio, by the other.

/// @brief A multichannel stream from one clock to another.
///
/// The producer (one device's thread) pushes interleaved frames as they come. The consumer (the
/// other's) pulls as many as its block takes: each is interpolated by a 48-tap windowed sinc at
/// a fractional place in the ring, which moves on by the two rates' ratio per frame. How full
/// the ring is says how the clocks really run, and a slow PI loop trims the ratio to it - so
/// nothing is ever dropped or repeated, only resampled by a little more or less.
///
/// @ref push and @ref pull are each for one thread; neither allocates nor waits.
template <int Channels>
class AsrcStream {
public:
    /// @brief Input frames each output frame is made of; so many must be in the ring before any is.
    static constexpr int taps = 48;
    /// @brief Places between two input frames the filter is worked out for; read between two of them.
    static constexpr int phases = 128;
    static constexpr std::size_t capacity = 1u << 13;   ///< frames, a power of two

    /// @param cutoff the filter's -6 dB point, in cycles per input frame: 0.5 going up, the
    ///        lower rate's half over the input's going down.
    explicit AsrcStream(double cutoff)
        : data((capacity + taps) * Channels, 0.0f), table(static_cast<std::size_t>(phases + 1) * taps, 0.0f)
    {
        constexpr double pi = 3.14159265358979323846, beta = 7.0;
        const auto bessel = [](double x) {
            double sum = 1.0, term = 1.0;
            for (int k = 1; k < 30; ++k) {
                term *= (x / (2.0 * k)) * (x / (2.0 * k));
                sum += term;
            }
            return sum;
        };
        for (int p = 0; p <= phases; ++p) {
            double sum = 0.0;
            for (int t = 0; t < taps; ++t) {
                // where tap t sits from the wanted point, which is phase p past the middle tap
                const double x = static_cast<double>(t - (taps / 2 - 1)) - static_cast<double>(p) / phases;
                const double a = 2.0 * pi * cutoff * x;
                const double sinc = std::fabs(x) < 1e-9 ? 2.0 * cutoff : 2.0 * cutoff * std::sin(a) / a;
                const double w = x / (taps / 2.0);
                const double window = std::fabs(w) >= 1.0 ? 0.0 : bessel(beta * std::sqrt(1.0 - w * w)) / bessel(beta);
                const double v = sinc * window;
                table[index(p, t)] = static_cast<float>(v);
                sum += v;
            }
            for (int t = 0; t < taps; ++t) table[index(p, t)] /= static_cast<float>(sum);   // unity at DC
        }
    }

    /// @brief Producer: @p frames interleaved frames more. What does not fit is dropped.
    void push(const float* in, unsigned int frames)
    {
        std::uint64_t w = written.load(std::memory_order_relaxed);
        const std::uint64_t r = read.load(std::memory_order_acquire);
        burst.store(frames, std::memory_order_relaxed);
        for (unsigned int i = 0; i < frames && w - r < capacity; ++i, ++w) {
            const std::size_t at = static_cast<std::size_t>(w & (capacity - 1));
            std::copy_n(in + static_cast<std::size_t>(i) * Channels, Channels, &data[at * Channels]);
            if (at < taps)   // the start again past the end, so a filter's reach is always in one piece
                std::copy_n(in + static_cast<std::size_t>(i) * Channels, Channels, &data[(capacity + at) * Channels]);
        }
        written.store(w, std::memory_order_release);
    }

    /// @brief Consumer: fill @p out with @p frames frames, @p ratio input frames to each of them
    ///        as the two nominal rates have it. Silence until enough has come.
    /// @param seconds how long this block lasts.
    /// @return whether it is playing.
    /// @param out where the block goes (interleaved, overwritten).
    /// @param frames how many frames to fill.
    /// @param ratio input frames consumed per output frame, from the nominal rates.
    bool pull(float* out, unsigned int frames, double ratio, double seconds)
    {
        const std::uint64_t w = written.load(std::memory_order_acquire);
        std::uint64_t r = read.load(std::memory_order_relaxed);
        if (restartWanted.exchange(false, std::memory_order_acq_rel)) {
            primed = false;
            margin.store(firstMargin, std::memory_order_relaxed);   // running dry as the device went was no shortage
        }
        const double need = static_cast<double>(frames) * ratio;
        const double target = need + static_cast<double>(burst.load(std::memory_order_relaxed)) + margin.load(std::memory_order_relaxed);
        double fill = static_cast<double>(w - r) - taps;
        if (primed && fill > target + 2048.0) {   // the consumer stood still for a while: catch up
            over.fetch_add(1, std::memory_order_relaxed);
            primed = false;
        }
        if (!primed) {
            if (fill < target) {
                std::fill_n(out, static_cast<std::size_t>(frames) * Channels, 0.0f);
                return false;
            }
            r = w - static_cast<std::uint64_t>(target) - taps;
            fill = target;
            phase = 0.0;
            smooth = average = target;
            primed = true;
        }
        // the fill jumps by a block as each side takes its turn: smoothed twice, so the ratio -
        // the pitch - does not shake with it. The first seconds it follows quicker, to learn the
        // two clocks' drift before the margin is used up.
        settled += seconds;
        const double quick = settled < 8.0 ? 8.0 : 1.0;
        const double a = std::min(1.0, seconds / tau);
        smooth += (fill - phase - smooth) * a;
        average += (smooth - average) * a;
        const double error = average - target;
        integral = std::clamp(integral + error * ki * quick * quick * seconds, -limit, limit);
        const double step = ratio * (1.0 + std::clamp(error * kp * quick + integral, -limit, limit));
        rate.store(static_cast<float>(step), std::memory_order_relaxed);
        level.store(static_cast<float>(fill), std::memory_order_relaxed);

        for (unsigned int i = 0; i < frames; ++i) {
            if (w - r < taps) {   // ran dry: silence, and start again with more in hand
                std::fill_n(out + static_cast<std::size_t>(i) * Channels, static_cast<std::size_t>(frames - i) * Channels, 0.0f);
                dry.fetch_add(1, std::memory_order_relaxed);
                margin.store(std::min(1024u, margin.load(std::memory_order_relaxed) + 64u), std::memory_order_relaxed);
                primed = false;
                break;
            }
            const double at = phase * phases;
            const int p = std::min(phases - 1, static_cast<int>(at));
            const float f = static_cast<float>(at - p);
            const float* t0 = &table[index(p, 0)];
            const float* t1 = &table[index(p + 1, 0)];
            const float* x = &data[static_cast<std::size_t>(r & (capacity - 1)) * Channels];
            float sum[Channels] = {};
            for (int t = 0; t < taps; ++t) {
                const float c = t0[t] + f * (t1[t] - t0[t]);
                for (int ch = 0; ch < Channels; ++ch) sum[ch] += c * x[t * Channels + ch];
            }
            std::copy_n(sum, Channels, out + static_cast<std::size_t>(i) * Channels);
            phase += step;
            const auto whole = static_cast<std::uint64_t>(phase);
            phase -= static_cast<double>(whole);
            r = std::min(w, r + whole);
        }
        read.store(r, std::memory_order_release);
        return true;
    }

    void restart() { restartWanted.store(true, std::memory_order_release); }   ///< @brief Prime again (a device reopened). Any thread.

    // what it does, for the log and CONFIG
    std::atomic<unsigned> dry{0}, over{0};         ///< times it ran dry, or had to catch up
    std::atomic<float> rate{0.0f}, level{0.0f};    ///< input frames per output frame now; frames in hand

private:
    static constexpr unsigned firstMargin = 128;   ///< frames in hand past the two blocks; more each time it runs dry
    static constexpr double kp = 2.0e-6;     ///< of the ratio, per frame of error
    static constexpr double ki = 5.0e-8;     ///< per frame of error, per second
    static constexpr double tau = 0.5;       ///< seconds, smoothing of the fill
    static constexpr double limit = 0.005;   ///< the ratio stays this near the nominal one

    static constexpr std::size_t index(int p, int t) { return static_cast<std::size_t>(p) * taps + static_cast<std::size_t>(t); }

    std::vector<float> data, table;
    std::atomic<std::uint64_t> written{0}, read{0};
    std::atomic<unsigned> burst{0}, margin{firstMargin};
    std::atomic<bool> restartWanted{false};
    bool primed = false;          // the consumer's from here
    double phase = 0.0, smooth = 0.0, average = 0.0, settled = 0.0;
    double integral = 0.0;        ///< the drift learned: kept when it primes again
};
