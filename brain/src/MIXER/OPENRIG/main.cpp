// SPDX-License-Identifier: GPL-3.0-or-later
/// @file main.cpp
/// @brief openrig: the OPENRIG inserts - OpenRig's three distortion pedals (Pedals.hpp) on one
///        board, GREEN into DRIVE into BLACK, as a cell. Its panel: panel.lua.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>

#include "runtime/Cell.hpp"
#include "Pedals.hpp"

#if defined(__SSE2__)
#include <xmmintrin.h>
#endif

namespace {

enum ParamId {
    pGreenOn, pGreenDrive, pGreenTone, pGreenTight, pGreenLevel, pGreenVoicing,
    pDriveOn, pDriveMode, pDriveDrive, pDriveTone, pDriveBass, pDriveLevel,
    pBlackOn, pBlackDist, pBlackTone, pBlackLevel, pBlackDiodes,
    pInput, pMix, paramCount
};
enum MeterId { mIn, mOut, meterCount };

/// @brief TIGHT's corner: 5 to 700 Hz, by octaves, over 0..100.
float tightHz(float v) { return 5.0f * std::pow(140.0f, std::clamp(v, 0.0f, 100.0f) * 0.01f); }

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "openrig");
    d.instances = 1;
    cell::setCategory(d, "distortion");
    cell::setAudio(d, 2, 2, 1, 1);
    cell::addOption(d, "green.on", "GREEN", "GREEN", {}, 0, cell::toggle);
    cell::addParam(d, "green.drive", "DRIVE", "GREEN", 0.0f, 100.0f, 50.0f);
    cell::addParam(d, "green.tone", "TONE", "GREEN", 0.0f, 100.0f, 50.0f);
    cell::addParam(d, "green.tight", "TIGHT", "GREEN", 0.0f, 100.0f, 0.0f);
    cell::addParam(d, "green.level", "LEVEL", "GREEN", -24.0f, 12.0f, 0.0f);
    cell::addOption(d, "green.voicing", "VOICING", "GREEN", {"CLASSIC", "FAT", "ASYM"}, 0, cell::radio);
    cell::addOption(d, "drive.on", "DRIVE", "DRIVE", {}, 0, cell::toggle);
    cell::addOption(d, "drive.mode", "MODE", "DRIVE", {"BOOST", "OVERDRIVE", "DISTORTION", "FUZZ"}, 1, cell::radio);
    cell::addParam(d, "drive.drive", "DRIVE", "DRIVE", 0.0f, 100.0f, 50.0f);
    cell::addParam(d, "drive.tone", "TONE", "DRIVE", 0.0f, 100.0f, 50.0f);
    cell::addParam(d, "drive.bass", "BASS", "DRIVE", -12.0f, 12.0f, 0.0f);
    cell::addParam(d, "drive.level", "LEVEL", "DRIVE", -24.0f, 12.0f, 0.0f);
    cell::addOption(d, "black.on", "BLACK", "BLACK", {}, 1, cell::toggle);
    cell::addParam(d, "black.dist", "DISTORTION", "BLACK", 0.0f, 100.0f, 50.0f);
    cell::addParam(d, "black.tone", "TONE", "BLACK", 0.0f, 100.0f, 50.0f);
    cell::addParam(d, "black.level", "LEVEL", "BLACK", -24.0f, 12.0f, 0.0f);
    cell::addOption(d, "black.diodes", "DIODES", "BLACK", {"SILICON", "LED", "NONE"}, 0, cell::radio);
    cell::addParam(d, "input", "INPUT", "BOARD", -24.0f, 24.0f, 0.0f);
    cell::addParam(d, "mix", "MIX", "BOARD", 0.0f, 100.0f, 100.0f);
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
}

/// @brief Denormals count as zero while it lives: the circuits' capacitors empty slowly.
class FlushDenormals {
public:
#if defined(__SSE2__)
    FlushDenormals() : was(_mm_getcsr()) { _mm_setcsr(was | 0x8040u); }
    ~FlushDenormals() { _mm_setcsr(was); }

private:
    unsigned int was;
#elif defined(__aarch64__)
    FlushDenormals()
    {
        __asm__ volatile("mrs %0, fpcr" : "=r"(was));
        const unsigned long long to = was | (1ull << 24);
        __asm__ volatile("msr fpcr, %0" : : "r"(to));
    }
    ~FlushDenormals() { __asm__ volatile("msr fpcr, %0" : : "r"(was)); }

private:
    unsigned long long was = 0;
#endif
public:
    FlushDenormals(const FlushDenormals&) = delete;
    FlushDenormals& operator=(const FlushDenormals&) = delete;
};

/// @brief A pedal on the board: one unit a channel, and its footswitch, a 10 ms crossfade. Off, it
///        is not worked out at all, and it starts from rest when it is stepped on.
template <class Pedal>
class Stage {
public:
    void prepare(float rate)
    {
        for (Pedal& p : unit) p.prepare(static_cast<double>(rate));
        step = 1.0f / (0.010f * rate);
        reset();
    }
    void reset()
    {
        amount = 0.0f;
        asleep = true;
    }
    /// @brief The right channel goes on from where the left one is.
    void split() { unit[1] = unit[0]; }
    void run(float* const* x, unsigned int channels, unsigned int frames, bool on, const typename Pedal::Settings& s)
    {
        if (!on && amount <= 0.0f) {
            asleep = true;
            return;
        }
        if (asleep)
            for (Pedal& p : unit) p.reset();
        asleep = false;
        const float to = on ? 1.0f : 0.0f, by = on ? step : -step, from = amount;
        for (unsigned int c = 0; c < channels; ++c) {
            unit[c].set(s);
            amount = from;
            for (unsigned int i = 0; i < frames; ++i) {
                const float wet = unit[c].process(x[c][i]);
                if (amount != to) amount = std::clamp(amount + by, 0.0f, 1.0f);
                x[c][i] = amount >= 1.0f ? wet : x[c][i] + (wet - x[c][i]) * amount;
            }
        }
    }

private:
    Pedal unit[2];
    float amount = 0.0f, step = 1.0f;
    bool asleep = true;
};

class Board final : public cell::Processor {
public:
    void prepare(float sampleRate) override
    {
        rate = sampleRate;
        green.prepare(rate);
        drive.prepare(rate);
        black.prepare(rate);
        input.prepare(20.0f, rate);
        mix.prepare(20.0f, rate);
        reset();
    }
    void reset() override
    {
        green.reset();
        drive.reset();
        black.reset();
        fresh = true;
        stereo = false;
        alike = quiet = 0;
    }
    void setParams(const float* values, int count) override
    {
        for (int i = 0; i < count && i < paramCount; ++i) v[i] = values[i];
    }
    void process(const cell::Io& io) override
    {
        const FlushDenormals flush;
        const unsigned int n = io.frames;
        const auto second = static_cast<unsigned int>(rate);
        const float peakIn = peak(io.in, n);
        m[mIn] = std::max(m[mIn], peakIn);
        if (fresh) {
            input.reset(v[pInput]);
            mix.reset(v[pMix]);
            fresh = false;
        }
        input.to(v[pInput]);
        mix.to(v[pMix]);
        // silence in and out for a second: nothing to work out until something comes
        if (peakIn > 1e-7f) quiet = 0;
        if (quiet > second) {
            for (unsigned int c = 0; c < 2; ++c) std::fill(io.out[c], io.out[c] + n, 0.0f);
            return;
        }
        // one channel's work when both carry the same; the right one joins when they part, and
        // leaves again after a second of being the same
        if (std::memcmp(io.in[0], io.in[1], n * sizeof(float)) == 0) {
            alike = std::min(alike + n, 2 * second);
            if (alike > second) stereo = false;
        } else {
            alike = 0;
            if (!stereo) {
                green.split();
                drive.split();
                black.split();
            }
            stereo = true;
        }
        const unsigned int channels = stereo ? 2 : 1;
        for (unsigned int i = 0; i < n; ++i) {
            // INPUT drives the pedals harder and is taken out again after them
            if (!input.settled() || i == 0) gain = orx::dbToGain(input.next());
            trim[i] = gain;
            for (unsigned int c = 0; c < channels; ++c) io.out[c][i] = io.in[c][i] * gain;
        }
        orx::GreenDrive::Settings g;
        g.drive = v[pGreenDrive], g.tone = v[pGreenTone], g.tight = tightHz(v[pGreenTight]), g.level = v[pGreenLevel], g.voicing = option(pGreenVoicing);
        green.run(io.out, channels, n, v[pGreenOn] > 0.5f, g);
        orx::Drive::Settings d;
        d.mode = option(pDriveMode), d.drive = v[pDriveDrive], d.tone = v[pDriveTone], d.bass = v[pDriveBass], d.level = v[pDriveLevel];
        drive.run(io.out, channels, n, v[pDriveOn] > 0.5f, d);
        orx::BlackDist::Settings b;
        b.distortion = v[pBlackDist], b.tone = v[pBlackTone], b.level = v[pBlackLevel], b.diodes = option(pBlackDiodes);
        black.run(io.out, channels, n, v[pBlackOn] > 0.5f, b);
        for (unsigned int i = 0; i < n; ++i) {
            const float w = 0.01f * mix.next();
            for (unsigned int c = 0; c < channels; ++c) {
                const float wet = io.out[c][i] / trim[i];
                io.out[c][i] = w >= 1.0f ? wet : io.in[c][i] + (wet - io.in[c][i]) * w;
            }
        }
        if (!stereo) std::copy(io.out[0], io.out[0] + n, io.out[1]);
        const float peakOut = peak(io.out, n);
        m[mOut] = std::max(m[mOut], peakOut);
        quiet = peakIn <= 1e-7f && peakOut <= 1e-7f ? quiet + n : 0;
    }
    void readMeters(float* to, int count) override
    {
        if (count < meterCount) return;
        std::copy(m, m + meterCount, to);
        std::fill(m, m + meterCount, 0.0f);
    }
    void paramText(int index, float value, char* out, std::size_t size) const override
    {
        const double x = static_cast<double>(value);
        switch (index) {
        case pGreenLevel:
        case pDriveBass:
        case pDriveLevel:
        case pBlackLevel:
        case pInput: std::snprintf(out, size, std::fabs(x) < 0.05 ? "0 dB" : "%+.1f dB", x); return;
        case pGreenTight: {
            const double hz = static_cast<double>(tightHz(value));
            std::snprintf(out, size, hz < 10.0 ? "%.1f Hz" : "%.0f Hz", hz);
            return;
        }
        case pGreenOn:
        case pGreenVoicing:
        case pDriveOn:
        case pDriveMode:
        case pBlackOn:
        case pBlackDiodes: cell::Processor::paramText(index, value, out, size); return;
        default: std::snprintf(out, size, "%.0f%%", x); return;
        }
    }

private:
    int option(int p) const { return static_cast<int>(std::lround(v[p])); }
    template <class Channels>
    static float peak(const Channels& x, unsigned int n)
    {
        float most = 0.0f;
        for (unsigned int c = 0; c < 2; ++c)
            for (unsigned int i = 0; i < n; ++i) most = std::max(most, std::fabs(x[c][i]));
        return most;
    }

    float rate = 48000.0f;
    Stage<orx::GreenDrive> green;
    Stage<orx::Drive> drive;
    Stage<orx::BlackDist> black;
    orx::Smoother input, mix;
    float gain = 1.0f;
    float trim[cell::maxFrames] = {};
    bool fresh = true, stereo = false;
    unsigned int alike = 0, quiet = 0;   ///< frames the channels were the same; frames of silence
    float v[paramCount] = {0, 50, 50, 0, 0, 0, 0, 1, 50, 50, 0, 0, 1, 50, 50, 0, 0, 0, 100};
    float m[meterCount] = {};
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Board>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
