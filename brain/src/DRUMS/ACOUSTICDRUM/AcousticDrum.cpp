#include "AcousticDrum.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace {

constexpr double twoPi = 6.283185307179586;
constexpr double toMinus60 = 6.907755;   // ln 1000

float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

/// @brief A level control's gain: 0 silent, half way 1, full four times.
float around(float v) { return 4.0f * v * v; }

float fromDb(float db) { return std::pow(10.0f, db / 20.0f); }

/// @brief A number in 0 .. 1 that belongs to mode @p k: the same every time.
float ownOf(int k)
{
    const float v = 0.61803399f * static_cast<float>(k + 1);
    return v - std::floor(v);
}

}  // namespace

AcousticDrum::AcousticDrum()
{
    std::copy(std::begin(defaults), std::end(defaults), c);
    std::uint32_t s = 0x9E3779B9u;
    for (Bits& group : seeds)
        for (int l = 0; l < 4; ++l) group[l] = s = s * 1664525u + 1013904223u;
}

void AcousticDrum::prepare(unsigned int sampleRate)
{
    rate = std::max(8000u, sampleRate);
    silence();
}

void AcousticDrum::set(int index, float value)
{
    if (index >= 0 && index < controlCount && std::isfinite(value)) c[index] = value;
}

void AcousticDrum::silence()
{
    for (int g = 0; g < modeGroups; ++g) x[g] = y[g] = Four{}, still[g] = true;
    for (int g = 0; g < bandGroups; ++g) ax[g] = ay[g] = bx[g] = by[g] = Four{};
    std::fill(std::begin(quickPower), std::end(quickPower), 0.0f);
    std::fill(std::begin(slowPower), std::end(slowPower), 0.0f);
    std::fill(std::begin(bandLevel), std::end(bandLevel), 0.0f);
    moving = 0.0f;
    fall = 0.0;
    struck = -1;
    quiet = 0;
    ringing = false;
}

float AcousticDrum::dice()
{
    seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
    return static_cast<float>(seed) / 2147483648.0f - 1.0f;
}

void AcousticDrum::turnModes(double factor)
{
    for (int k = 0; k < acoustic::modeCount; ++k) {
        const double f = frequency[k] * factor;
        const int g = k / 4, l = k % 4;
        if (f > 0.46 * rate) {   // past the band: let die at once
            turnCos[g][l] = turnSin[g][l] = 0.0f;
            continue;
        }
        const float angle = static_cast<float>(twoPi * f / rate);
        turnCos[g][l] = shrink[k] * std::cos(angle);
        turnSin[g][l] = shrink[k] * std::sin(angle);
    }
}

void AcousticDrum::hit(const cell::DrumHit& h)
{
    const int which = std::clamp(static_cast<int>(std::lround(c[drum])), 0, acoustic::drumCount - 1);
    const acoustic::Drum& d = acoustic::drums[which];
    const bool metal = which >= acoustic::firstCymbal;
    const float loose = clamp01(c[human]);

    // how hard: between which two of the measured strengths
    const float strength = clamp01(h.level);
    if (strength <= 0.0f) return;
    const float force = std::clamp((strength + 0.08f * loose * dice() - 0.3f) / 0.35f, 0.0f, 1.9999f);
    const int softer = static_cast<int>(force);
    const float harder = force - static_cast<float>(softer);
    const auto between = [&](const float (&v)[acoustic::layerCount]) {
        const float a = std::max(v[softer], 1e-7f), b = std::max(v[softer + 1], 1e-7f);
        return a * std::pow(b / a, harder);
    };
    // the peak of the output follows the step's level; the table's hits all peak near 1
    const float gain = strength * std::sqrt(strength) * fromDb(1.0f * loose * dice());

    const float hard = std::clamp(c[hardness] + 0.5f * h.cutoff + 0.12f * loose * dice(), 0.0f, 1.0f) - 0.5f;
    const float where = std::clamp(c[position] + 0.5f * h.reso + 0.15f * loose * dice(), 0.0f, 1.0f) - 0.5f;
    const auto brightness = [hard](float f) {   // a soft beater rests on the head too long for the high modes
        return fromDb(9.0f * hard * std::clamp(std::log2(f / 300.0f), -0.5f, 5.0f));
    };
    const float larger = std::exp2(2.0f * (clamp01(c[size]) - 0.5f));    // how many times as large
    const float pitch = std::exp2((c[tune] + h.pitch) / 12.0f) / larger;
    const float ring = std::exp2(4.0f * (clamp01(c[decay]) - 0.5f) + 2.0f * h.decay) * std::sqrt(larger);
    const float cloth = clamp01(c[damp]);

    // a drum struck while it rings: the stick stops some of that; another drum: the first is gone
    if (which != struck) silence();
    const float left = metal ? 0.85f : 0.5f;
    for (int g = 0; g < modeGroups; ++g) x[g] *= left, y[g] *= left, still[g] = false;
    struck = which;

    // the mode a stroke at the centre sounds most: the strongest of the low ones
    int lowest = 0;
    for (int k = 0; k < acoustic::modeCount && d.modes[k].f < 260.0f; ++k)
        if (d.modes[k].level[1] > d.modes[lowest].level[1]) lowest = k;

    const float modesGain = gain * around(clamp01(c[shell]));
    const float spread = clamp01(c[width]);
    float group = 0.0f, own = 0.0f, chance = 0.0f;   // modes close together are changed together: they lean on each other
    for (int k = 0; k < acoustic::modeCount; ++k) {
        const acoustic::Mode& m = d.modes[k];
        const int g = k / 4, l = k % 4;
        if (m.f > 1.06f * group) group = m.f, own = ownOf(k), chance = dice();
        const float f = m.f * pitch * (1.0f + 0.002f * loose * chance);
        const float muffle = 1.0f + cloth * (2.0f + 6.0f * std::clamp(m.f / 600.0f, 0.0f, 3.0f));
        const float t60 = std::max(0.004f, m.t60 * ring / muffle);
        frequency[k] = f;
        shrink[k] = static_cast<float>(std::exp(-toMinus60 / (t60 * rate)));
        const float rim = where * (std::fabs(m.f / d.modes[lowest].f - 1.0f) < 0.06f ? -12.0f : 6.0f + 12.0f * own);   // dB
        const float a = between(m.level) * modesGain * brightness(m.f) * fromDb(rim + 3.0f * loose * chance);
        if (f < 0.46 * rate) {
            x[g][l] += a * std::cos(m.phase);
            y[g][l] += a * std::sin(m.phase);
        }
        const float side = spread * std::clamp((f - 120.0f) / 300.0f, 0.0f, 1.0f) * (2.0f * own - 1.0f);
        modeLeft[g][l] = 1.0f - side;
        modeRight[g][l] = 1.0f + side;
    }
    double bends = d.bend[softer] + (d.bend[softer + 1] - d.bend[softer]) * harder;
    fall = 2.0 * clamp01(c[bend]) * bends;
    fallBy = std::exp(-stretch / (std::max(0.005f, d.bendTime) * rate));
    turnModes(1.0 + fall);

    // the noise: a cymbal's moves with its size and pitch, a drum's (its wires, the stick) hardly
    const float noisePitch = metal ? pitch : 1.0f / std::sqrt(larger);
    const float noiseRing = std::exp2(4.0f * (clamp01(c[wiresDecay]) - 0.5f) + 2.0f * h.decay) / (1.0f + 3.0f * cloth);
    const float strokeGain = gain * around(clamp01(c[stroke])), wiresGain = gain * around(clamp01(c[wires]));
    const float buzz = clamp01(c[rattle]);
    for (int k = 0; k < acoustic::bandCount; ++k) {
        const acoustic::Band& b = d.bands[k];
        const int g = k / 4, l = k % 4;
        const double f = std::clamp(static_cast<double>(b.f * noisePitch), 20.0, 0.42 * rate);
        const double r = std::exp(-0.5 * twoPi * 0.30 * f / rate), angle = twoPi * f / rate;
        bandCos[g][l] = static_cast<float>(r * std::cos(angle));
        bandSin[g][l] = static_cast<float>(r * std::sin(angle));
        const double q = r * r;   // two stages' impulse response, (n + 1) r^n: its power, for noise of variance 1/3
        bandGain[k] = static_cast<float>(std::sqrt(6.0 * (1.0 - q) * (1.0 - q) * (1.0 - q) / (1.0 + q)));
        const float bright = brightness(b.f);
        const float quick = between(b.stroke) * strokeGain * bright, slow = between(b.wash) * wiresGain * std::sqrt(bright);
        quickPower[k] = 0.25f * quickPower[k] + quick * quick;
        slowPower[k] = (metal ? 0.7f : 0.25f) * slowPower[k] + slow * slow;
        // powers, so twice the amplitude's exponent
        quickFall[k] = static_cast<float>(std::exp(-2.0 * toMinus60 * stretch / (std::max(0.004f, b.quick * std::min(1.0f, noiseRing)) * rate)));
        slowFall[k] = static_cast<float>(std::exp(-2.0 * toMinus60 * stretch / (std::max(0.004f, b.slow * noiseRing) * rate)));
        rattles[k] = b.f < 900.0f ? 0.0f : 0.45f * buzz * std::exp(-0.5f * std::pow(std::log2(b.f / 4500.0f) / 1.1f, 2.0f));
        bandLevel[k] = std::sqrt(quickPower[k] + slowPower[k]);
    }
    quiet = 0;
    ringing = true;
}

bool AcousticDrum::render(float* left, float* right, unsigned int frames)
{
    if (!ringing) return false;
    const float gainOut = std::pow(clamp01(c[level]), 1.5f) * 0.9f;
    const float heat = 1.0f + 7.0f * clamp01(c[drive]);
    const float heatNorm = 1.0f / std::tanh(heat);
    const bool hot = c[drive] > 0.001f;
    // a band's two quadratures are strangers to each other: shared out differently, left and right
    const float lean = clamp01(c[width]) * 0.7854f;
    const float straight = std::cos(lean), across = std::sin(lean);
    float peak = 0.0f;
    for (unsigned int done = 0; done < frames;) {
        const int n = static_cast<int>(std::min<unsigned int>(stretch, frames - done));
        Four sumLeft[stretch] = {}, sumRight[stretch] = {};
        // the modes, four and four
        for (int g = 0; g < modeGroups; ++g) {
            if (still[g]) continue;
            Four px = x[g], py = y[g];
            const Four tc = turnCos[g], ts = turnSin[g], gl = modeLeft[g], gr = modeRight[g];
            for (int i = 0; i < n; ++i) {
                sumLeft[i] += gl * px;
                sumRight[i] += gr * px;
                const Four next = tc * px - ts * py;
                py = ts * px + tc * py;
                px = next;
            }
            x[g] = px, y[g] = py;
            float most = 0.0f;
            for (int l = 0; l < 4; ++l) most = std::max(most, std::fabs(px[l]) + std::fabs(py[l]));
            if (most < 1e-7f) x[g] = y[g] = Four{}, still[g] = true;   // before it is too small a number to be quick
        }
        float power = 0.0f;
        for (int i = 0; i < n; ++i) {
            const float s = sumLeft[i][0] + sumLeft[i][1] + sumLeft[i][2] + sumLeft[i][3];
            power += s * s;
        }
        power = std::sqrt(power / static_cast<float>(n));
        moving = std::max(power, moving + (power - moving) * 0.1f);
        // the noise, its levels sliding from what they were to where they fall in this stretch
        const float share = static_cast<float>(n) / stretch;
        for (int g = 0; g < bandGroups; ++g) {
            Four at, step;
            bool heard = false;
            for (int l = 0; l < 4; ++l) {
                const int k = g * 4 + l;
                quickPower[k] *= n == stretch ? quickFall[k] : std::pow(quickFall[k], share);
                slowPower[k] *= n == stretch ? slowFall[k] : std::pow(slowFall[k], share);
                if (quickPower[k] < 1e-14f) quickPower[k] = 0.0f;
                if (slowPower[k] < 1e-14f) slowPower[k] = 0.0f;
                const float buzz = rattles[k] * moving;
                const float to = std::sqrt(quickPower[k] + slowPower[k] + buzz * buzz);
                heard = heard || to > 1e-6f || bandLevel[k] > 1e-6f;
                at[l] = bandLevel[k] * bandGain[k];
                step[l] = (to - bandLevel[k]) * bandGain[k] / static_cast<float>(n);
                bandLevel[k] = to;
            }
            if (!heard) continue;
            Four a = ax[g], b = ay[g], p = bx[g], q = by[g];
            Bits s = seeds[g];
            const Four tc = bandCos[g], ts = bandSin[g];
            for (int i = 0; i < n; ++i) {
                s ^= s << 13, s ^= s >> 17, s ^= s << 5;
                const Four white = __builtin_convertvector(reinterpret_cast<Ints>(s), Four) * (1.0f / 2147483648.0f);
                const Four na = tc * a - ts * b + white;
                b = ts * a + tc * b;
                a = na;
                const Four np = tc * p - ts * q + a;
                q = ts * p + tc * q + b;
                p = np;
                at += step;
                sumLeft[i] += at * (straight * p + across * q);
                sumRight[i] += at * (straight * p - across * q);
            }
            ax[g] = a, ay[g] = b, bx[g] = p, by[g] = q;
            seeds[g] = s;
        }
        for (int i = 0; i < n; ++i) {
            float l = sumLeft[i][0] + sumLeft[i][1] + sumLeft[i][2] + sumLeft[i][3];
            float r = sumRight[i][0] + sumRight[i][1] + sumRight[i][2] + sumRight[i][3];
            if (hot) l = std::tanh(heat * l) * heatNorm, r = std::tanh(heat * r) * heatNorm;
            l = std::clamp(l * gainOut, -4.0f, 4.0f), r = std::clamp(r * gainOut, -4.0f, 4.0f);
            left[done + static_cast<unsigned int>(i)] = l;
            right[done + static_cast<unsigned int>(i)] = r;
            peak = std::max(peak, std::max(std::fabs(l), std::fabs(r)));
        }
        if (fall > 1e-4) {   // the head's tension, falling
            fall *= n == stretch ? fallBy : std::pow(fallBy, static_cast<double>(share));
            if (fall <= 1e-4) fall = 0.0;
            turnModes(1.0 + fall);
        }
        done += static_cast<unsigned int>(n);
    }
    // rung out: a twentieth of a second below -100 dB
    if (peak < 1e-5f) {
        quiet += frames;
        if (quiet > static_cast<unsigned int>(0.05 * rate)) silence();
    } else {
        quiet = 0;
    }
    return true;
}
