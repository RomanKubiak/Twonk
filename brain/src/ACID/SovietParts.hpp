#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

/// @file SovietParts.hpp
/// @brief The circuits the PIF and the Laika share, from the pifpaf reproduction's netlist
///        (../pifpaf: KT315 / KT3107 / KT503, its resistors and capacitors).
///
/// The figures were fitted to ngspice runs of that netlist, with transistor cards made from the
/// data sheets' limits (no published SPICE card was found, and no part was measured).
namespace soviet {

constexpr float pi = 3.14159265f;   ///< (single precision)

/// @brief tanh, near enough (exact at 0, 1 from +-3).
inline float softTanh(float x)
{
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

/// @brief The band-limited step's residual (polyBLEP) at phase @p t of increment @p dt, for a
///        step of +2.
inline float blep(float t, float dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}

/// @brief The two-transistor astable (KT315 x2, 1k8 collectors, base timing resistors to the rail,
///        cross-coupling capacitors): the pifpaf's oscillator. Its waveform is followed exactly - the
///        off base charging through Rt, the off collector through its load - and it flips when
///        the base reaches the transistor's threshold; the collector's fall is band-limited.
///
/// The PIF does not run it: Pif.hpp's oscillator was measured from the instrument. The tests do.
struct Multivibrator {
    static constexpr float rail = 6.2f;       ///< the KS162A's rail
    static constexpr float load = 1850.0f;    ///< a collector's 1k8 and the base it charges into
    static constexpr float low = 0.045f;      ///< a saturated KT315's collector
    static constexpr float rtMin = 3000.0f;   ///< below this both transistors stay on: no oscillation
    static constexpr float rtMax = 45000.0f;  ///< the darkest vactrol with its 47k across it

    /// @brief The base voltage it flips at: the KT315's, a little higher the harder it is driven.
    static float threshold(float rt)
    {
        const float u = std::log(10000.0f / rt);
        return 0.613f + (u > 0.0f ? 0.076f : 0.050f) * u;
    }
    /// @brief Its frequency with @p rt and @p c on the @p vcc rail.
    static float hzAt(float rt, float c, float vcc = rail)
    {
        // a half period and where the collector gets to in it, each by the other
        const float vth = threshold(rt);
        float half = 0.7f * rt * c;
        for (int k = 0; k < 24; ++k) {
            const float top = vcc - (vcc - low) * std::exp(-half / (load * c));
            const float start = vth + 0.20f - (top - low);
            half = 0.5f * (half + rt * c * std::log((vcc - start) / (vcc - vth)));
        }
        return 0.5f / half;
    }
    /// @brief The timing resistor that plays @p hz with @p c (within rtMin .. rtMax).
    static float resistorFor(float hz, float c)
    {
        float lo = rtMin, hi = rtMax;
        for (int k = 0; k < 26; ++k) {
            const float mid = std::sqrt(lo * hi);
            (hzAt(mid, c) > hz ? lo : hi) = mid;
        }
        return std::sqrt(lo * hi);
    }

    /// The timing resistor (ohms), the capacitor (farads), the rail (volts).
    float rt = 10000.0f, c = 47e-9f, vcc = rail;
    /// The off transistor's, in volts.
    float base = -5.0f, collector = low;
    bool firstOn = true;                   ///< the first transistor is the one conducting
    bool fell = false;                     ///< its collector fell in the last step
    float pending = 0.0f;   ///< the last step's output, kept a step for the band-limiting

    /// @brief As switched on; the parts keep their values.
    void reset() { base = -5.0f; collector = low; firstOn = true; pending = 0.0f; fell = false; }

    /// @brief @p dt on. @return the first collector, in volts (a step late, for the band-limiting).
    ///        @p keyed: its base resistors are connected; unkeyed both transistors turn off.
    float step(float dt, bool keyed)
    {
        fell = false;
        const float tauB = rt * c, tauC = load * c;
        float now, residual = 0.0f;
        if (!keyed) {   // no base current: both collectors go up to the rail
            collector = vcc - (vcc - collector) * std::exp(-dt / tauC);
            if (firstOn) {   // the conducting one lets go: its collector starts up from the bottom
                firstOn = false;
                collector = low;
            }
            base = -0.1f;
            now = collector;
            const float out = pending;
            pending = now;
            return out;
        }
        base = vcc - (vcc - base) * std::exp(-dt / tauB);
        collector = vcc - (vcc - collector) * std::exp(-dt / tauC);
        const float vth = threshold(rt);
        if (base >= vth) {
            const float past = std::clamp(tauB * std::log((vcc - vth) / std::max(0.1f, vcc - base)), 0.0f, dt);
            const float top = vcc - (vcc - collector) * std::exp(past / tauC);   // the collector at the flip
            firstOn = !firstOn;
            base = vth + 0.20f - (top - low);
            base = vcc - (vcc - base) * std::exp(-past / tauB);
            collector = vcc - (vcc - low) * std::exp(-past / tauC);
            if (firstOn) {   // its collector falls, all at once
                fell = true;
                // polyBLEP of a fall of 2h, t of a step after it: the step before comes down early,
                // the one after is still a little up
                const float t = past / dt, h = 0.5f * (top - low);
                pending -= h * t * t;
                residual = h * (1.0f - t) * (1.0f - t);
            }
        }
        now = (firstOn ? low : collector) + residual;
        const float out = pending;
        pending = now;
        return out;
    }
};

/// @brief The power amplifier (KT315 -> KT503 / KT3107, the pifpaf's board B): gain 3.3, its middle
///        able to go 3.1 V up and 4.1 V down before it clips (ngspice, 8 ohm load).
inline float powerAmp(float volts)
{
    const float v = volts * 3.3f;
    return v > 0.0f ? 3.1f * softTanh(v / 3.1f) : 4.1f * softTanh(v / 4.1f);
}

/// @brief A biquad, transposed direct form II.
struct Biquad {
    /// The coefficients (a0 is 1) and the state.
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    /// @brief One sample.
    float run(float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void clear() { z1 = z2 = 0.0f; }   ///< the state only
    /// @brief A 12 dB an octave low-pass at @p fc Hz (at most 0.45 of @p fs), run at @p fs Hz.
    static Biquad lowpass(float fc, float q, float fs)
    {
        const float w = 2.0f * pi * std::min(fc, 0.45f * fs) / fs, cw = std::cos(w), alpha = std::sin(w) / (2.0f * q), a0 = 1.0f + alpha;
        Biquad b;
        b.b0 = (1.0f - cw) * 0.5f / a0;
        b.b1 = (1.0f - cw) / a0;
        b.b2 = b.b0;
        b.a1 = -2.0f * cw / a0;
        b.a2 = (1.0f - alpha) / a0;
        return b;
    }
    /// @brief The high-pass; @p fc is not limited.
    static Biquad highpass(float fc, float q, float fs)
    {
        const float w = 2.0f * pi * fc / fs, cw = std::cos(w), alpha = std::sin(w) / (2.0f * q), a0 = 1.0f + alpha;
        Biquad b;
        b.b0 = (1.0f + cw) * 0.5f / a0;
        b.b1 = -(1.0f + cw) / a0;
        b.b2 = b.b0;
        b.a1 = -2.0f * cw / a0;
        b.a2 = (1.0f - alpha) / a0;
        return b;
    }
};

/// @brief Takes an oversampled signal down: a fourth-order Butterworth at 0.45 of the output rate.
struct Decimator {
    std::array<Biquad, 2> s;   ///< in series
    /// @brief For an output at @p rate Hz, its input @p over times that.
    void prepare(float rate, int over)
    {
        const float fs = rate * static_cast<float>(over);
        s = {Biquad::lowpass(0.45f * rate, 0.5411961f, fs), Biquad::lowpass(0.45f * rate, 1.3065630f, fs)};
    }
    /// @brief Every oversampled sample goes in; the last of each @c over is the output.
    float run(float x) { return s[1].run(s[0].run(x)); }
};

/// @brief What the set makes with nothing played: the mains adapter's ripple (100 Hz and its
///        harmonics, a little 50), and the amplifier's hiss. About 1 rms; fades in and out.
struct SetNoise {
    /// The mains' cycle (0..1), the fade (0..1), the hiss after its filter.
    float phase = 0.0f, level = 0.0f, hiss = 0.0f;
    std::uint32_t seed = 0x5051u;   ///< the hiss's
    bool silent() const { return level < 1e-4f; }   ///< faded out
    /// @brief One sample at @p rate Hz, fading toward @p on.
    float run(bool on, float rate)
    {
        level += ((on ? 1.0f : 0.0f) - level) * (60.0f / rate);
        phase += 50.0f / rate;
        if (phase >= 1.0f) phase -= 1.0f;
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        hiss += (static_cast<float>(static_cast<std::int32_t>(seed)) * (1.0f / 2147483648.0f) - hiss) * std::min(1.0f, 30000.0f / rate);
        const float half = phase < 0.5f ? 2.0f * phase : 2.0f * phase - 1.0f;
        // the reservoir capacitor: charged quickly, run down slowly
        const float ripple = half < 0.15f ? half / 0.15f * 2.0f - 1.0f : 1.0f - 2.0f * (half - 0.15f) / 0.85f;
        return level * (1.0f * ripple + 0.5f * std::sin(2.0f * pi * phase) + 1.1f * hiss);
    }
};

/// @brief The keys, from the thread that plays them to the audio thread (one producer).
struct KeyQueue {
    /// @brief A key down (@c on 1) or up (0), and its MIDI note.
    struct Event { std::uint8_t on, note; };
    std::array<Event, 64> events{};   ///< a ring
    /// Events taken and put since the start; the place in the ring is the remainder.
    std::atomic<unsigned> head{0}, tail{0};
    /// @brief Put a key; dropped when the queue is full. The producer's thread.
    void push(bool on, int note)
    {
        const unsigned t = tail.load(std::memory_order_relaxed);
        if (t - head.load(std::memory_order_acquire) >= events.size()) return;
        events[t % events.size()] = {static_cast<std::uint8_t>(on), static_cast<std::uint8_t>(std::clamp(note, 0, 127))};
        tail.store(t + 1, std::memory_order_release);
    }
    /// @brief Every key waiting, left where it is (the audio thread).
    template <class F> void peek(F&& f) const
    {
        for (unsigned h = head.load(std::memory_order_relaxed); h != tail.load(std::memory_order_acquire); ++h) f(events[h % events.size()]);
    }
    /// @brief Take the oldest into @p e. Audio thread. @return false when there is none.
    bool pop(Event& e)
    {
        const unsigned h = head.load(std::memory_order_relaxed);
        if (h == tail.load(std::memory_order_acquire)) return false;
        e = events[h % events.size()];
        head.store(h + 1, std::memory_order_release);
        return true;
    }
};

}  // namespace soviet
