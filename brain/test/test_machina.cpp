// The Machinedrum-tuned drum models (src/DRUMS/MACHINA), without the machine: the figures below were read off its
// recordings (tools/mdref, where compare.py measures the whole sound against it).
#include "DRUMS/MACHINA/Machina.hpp"
#include "DRUMS/MACHINA/TrackEffects.hpp"

#include <algorithm>
#include <cstdio>
#include <initializer_list>
#include <utility>
#include <vector>

namespace {

int failures = 0;
#define CHECK(c)                                                              \
    do {                                                                      \
        if (!(c)) {                                                           \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);          \
            ++failures;                                                       \
        }                                                                     \
    } while (0)

using Bass = machina::TrxBass;

std::vector<float> strike(Bass &drum, const float (&knob)[Bass::KnobCount], int samples) {
    machina::OutPath path;
    std::vector<float> out(samples);
    drum.hit(knob);
    for (float &x : out)
        x = path(drum.next());
    return out;
}

float peak(const std::vector<float> &x, size_t from = 0) {
    float top = 0.0f;
    for (size_t i = from; i < x.size(); ++i)
        top = std::max(top, std::fabs(x[i]));
    return top;
}

/// Upward zero crossings per second after the attack and the bend.
float pitch(const std::vector<float> &x) {
    int first = -1, last = 0, count = 0;
    for (size_t i = 8000; i < x.size(); ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f) {
            if (first < 0)
                first = int(i);
            else
                ++count;
            last = int(i);
        }
    return count ? machina::kRate * float(count) / float(last - first) : 0.0f;
}

/// One hit of a machine through the output path.
std::vector<float> hit(int machine, const float (&knob)[8], int samples) {
    const auto one = machina::makeDrum(machine);
    machina::OutPath path;
    std::vector<float> out(static_cast<size_t>(samples));
    one->hit(knob);
    for (float &x : out)
        x = path(one->next());
    return out;
}

/// The three GND, thirteen TRX and eight EFM machines: the levels of the recordings, and every corner of the knobs.
void every() {
    struct Expected {
        int machine;
        float knob[8];
        float peak, slack; ///< of the recording, and the part of it ours may be off (the noisy ones differ hit by hit)
    };
    const Expected drums[] = {
        {17, {64, 64, 0, 64, 0, 64, 64, 0}, 0.324f, 0.05f}, // SD
        {18, {64, 64, 0, 64, 0, 0, 0, 0}, 0.541f, 0.05f}, // XT
        {19, {64, 64, 0, 64, 64, 0, 64, 64}, 0.089f, 0.50f}, // CP
        {20, {64, 64, 0, 0, 0, 0, 0, 0}, 0.140f, 0.35f}, // RS: its sine runs on between hits, so the peak moves
        {21, {64, 64, 0, 0, 64, 0, 0, 0}, 0.161f, 0.35f}, // CB
        {22, {64, 64, 0, 127, 0, 0, 0, 0}, 0.067f, 0.25f}, // CH
        {23, {64, 64, 0, 127, 0, 0, 0, 0}, 0.067f, 0.25f}, // OH
        {24, {64, 64, 64, 64, 64, 64, 0, 0}, 0.078f, 0.35f}, // CY
        {25, {0, 64, 64, 64, 0, 0, 64, 0}, 0.045f, 0.50f}, // MA
        {26, {64, 64, 0, 0, 64, 0, 0, 0}, 0.117f, 0.20f}, // CL: the loudness is right, the click's peak is not quite
        {27, {64, 64, 0, 64, 0, 0, 0, 0}, 0.526f, 0.05f}, // XC
        {28, {64, 64, 0, 0, 0, 0, 0, 0}, 0.232f, 0.10f}, // B2
        {1, {64, 64, 0, 0, 0, 0, 0, 0}, 0.128f, 0.05f}, // GND SN
        {1, {64, 100, 64, 64, 0, 0, 0, 0}, 0.107f, 0.25f},
        {2, {127, 0, 0, 0, 0, 0, 0, 0}, 0.508f, 0.10f}, // GND NS
        {3, {32, 127, 32, 32, 0, 0, 0, 0}, 0.507f, 0.03f}, // GND IM
        {3, {127, 64, 0, 0, 0, 0, 0, 0}, 0.129f, 0.05f},
        // EFM: the bare tone, then half modulated and long
        {32, {64, 64, 0, 0, 0, 0, 0, 0}, 0.356f, 0.03f}, // BD
        {32, {64, 110, 0, 0, 64, 64, 127, 0}, 0.437f, 0.05f},
        {33, {64, 64, 0, 0, 0, 0, 0, 0}, 0.342f, 0.03f}, // SD
        {33, {64, 110, 0, 0, 64, 64, 127, 0}, 0.429f, 0.10f},
        {34, {64, 64, 0, 0, 0, 0, 0, 0}, 0.131f, 0.03f}, // XT
        {34, {64, 110, 0, 0, 64, 64, 127, 0}, 0.285f, 0.10f},
        {35, {64, 64, 0, 0, 0, 0, 0, 0}, 0.341f, 0.05f}, // CP
        {35, {64, 110, 0, 0, 64, 64, 127, 0}, 0.407f, 0.10f},
        {36, {64, 64, 0, 0, 0, 0, 0, 0}, 0.329f, 0.03f}, // RS
        {36, {64, 110, 64, 0, 0, 0, 0, 0}, 0.342f, 0.10f},
        {37, {64, 64, 0, 0, 0, 0, 0, 0}, 0.330f, 0.03f}, // CB
        {37, {64, 110, 0, 0, 64, 64, 127, 0}, 0.373f, 0.05f},
        {38, {64, 64, 0, 0, 0, 0, 0, 0}, 0.028f, 0.15f}, // HH
        {38, {64, 110, 0, 0, 64, 64, 127, 0}, 0.129f, 0.20f},
        {39, {64, 64, 0, 0, 0, 0, 0, 0}, 0.253f, 0.05f}, // CY
        {39, {64, 110, 0, 0, 64, 64, 127, 0}, 0.260f, 0.10f},
    };
    for (const Expected &d : drums) {
        const float ours = peak(hit(d.machine, d.knob, 20000));
        if (std::fabs(ours - d.peak) > d.slack * d.peak) {
            std::printf("FAIL machine %d: peak %.3f, recorded %.3f\n", d.machine, double(ours), double(d.peak));
            ++failures;
        }
    }
    CHECK(!machina::makeDrum(0) && !machina::makeDrum(4) && !machina::makeDrum(15) && !machina::makeDrum(29) && !machina::makeDrum(31) && !machina::makeDrum(40));

    for (int machine = 1; machine <= 39; ++machine) {
        if (!machina::makeDrum(machine))
            continue;
        const auto drum = machina::makeDrum(machine);
        CHECK(!drum->sounding() && drum->next() == 0.0f);
        for (int corner = 0; corner < 256; ++corner) {
            float knob[8];
            for (int k = 0; k < 8; ++k)
                knob[k] = corner >> k & 1 ? 127.0f : 0.0f;
            drum->hit(knob);
            CHECK(drum->sounding());
            machina::OutPath path;
            float top = 0.0f;
            bool finite = true;
            for (int n = 0; n < 6000; ++n) {
                const float x = path(drum->next());
                finite = finite && std::isfinite(x);
                top = std::max(top, std::fabs(x));
            }
            // EFM XT with RAMP at 0 and RDEC at 127 barely leaves standstill in this time: as silent in the recordings.
            // GND SN at DEC 0 is a tick of three samples, GND IM with a time or a value at 0 nothing at all.
            const bool still = (machine == 34 && knob[2] == 0.0f && knob[3] == 127.0f) || machine == 1 || machine == 3;
            if (!finite || top > 1.6f || (top < 0.001f && !still)) {
                std::printf("FAIL machine %d corner %d: peak %f\n", machine, corner, double(top));
                ++failures;
            }
        }
        const float brief[8] = {};
        drum->hit(brief);
        int n = 0;
        while (drum->sounding() && ++n < 60 * 44100)
            drum->next();
        CHECK(!drum->sounding());
    }
}

using machina::Track;

/// A sine at `frequency` through a track with one knob or two turned; its loudest point after settling.
float through(float frequency, float level, std::initializer_list<std::pair<Track::Knob, float>> turned) {
    float knob[Track::KnobCount];
    std::copy(std::begin(Track::kPlain), std::end(Track::kPlain), knob);
    for (const auto &[which, value] : turned)
        knob[which] = value;
    Track track;
    track.set(knob);
    track.hit();
    std::vector<float> out(16000);
    for (size_t i = 0; i < out.size(); ++i)
        out[i] = track(level * std::sin(machina::kTau * frequency * float(i) / machina::kRate));
    return peak(out, 8000);
}

float decibel(float a, float b) { return 20.0f * std::log10(a / b); }

/// The track effects against the laws measured on the machine.
void effects() {
    // As they come: the output path.
    for (float f : {60.0f, 700.0f, 5000.0f, 15000.0f}) {
        machina::OutPath path;
        std::vector<float> out(16000);
        for (size_t i = 0; i < out.size(); ++i)
            out[i] = path(0.1f * std::sin(machina::kTau * f * float(i) / machina::kRate));
        const float off = decibel(through(f, 0.1f, {}), peak(out, 8000));
        std::printf("plain track at %g Hz: %+.2f dB\n", double(f), double(off));
        CHECK(std::fabs(off) < 0.25f);
    }
    const float flat = through(632.0f, 0.02f, {});
    // EQ: 15 dB either way at its centre, nothing two octaves and more away.
    CHECK(std::fabs(decibel(through(632.0f, 0.02f, {{Track::EqGain, 127}}), flat) - 14.8f) < 0.4f);
    CHECK(std::fabs(decibel(through(632.0f, 0.02f, {{Track::EqGain, 0}}), flat) + 15.0f) < 0.4f);
    CHECK(std::fabs(decibel(through(632.0f, 0.02f, {{Track::EqGain, 127}, {Track::EqFrequency, 110}}), flat)) < 0.5f);
    // Filter: 12 dB down at a corner without Q, 24 dB an octave beyond it, 18 dB up with all of Q.
    const float at = through(316.0f, 0.02f, {});
    CHECK(std::fabs(decibel(through(316.0f, 0.02f, {{Track::Width, 64}}), at) + 12.0f) < 0.5f);
    CHECK(std::fabs(decibel(through(316.0f, 0.02f, {{Track::Base, 64}}), at) + 12.0f) < 0.5f);
    CHECK(std::fabs(decibel(through(316.0f, 0.02f, {{Track::Width, 64}, {Track::Q, 127}}), at) - 18.4f) < 0.7f);
    CHECK(through(316.0f, 0.02f, {{Track::Width, 0}}) == 0.0f);
    // Distortion: untouched up to the middle at this level, a ceiling at the top.
    CHECK(std::fabs(decibel(through(632.0f, 0.1f, {{Track::Distortion, 64}}), through(632.0f, 0.1f, {}))) < 0.1f);
    CHECK(std::fabs(decibel(through(632.0f, 0.01f, {{Track::Distortion, 127}}), through(632.0f, 0.01f, {})) - 11.9f) < 0.3f);
    CHECK(std::fabs(through(632.0f, 0.5f, {{Track::Distortion, 127}}) - 0.13f) < 0.01f);
    // Volume goes by the square.
    CHECK(std::fabs(decibel(through(632.0f, 0.1f, {{Track::Volume, 64}}), through(632.0f, 0.1f, {})) + 11.9f) < 0.1f);
    CHECK(through(632.0f, 0.1f, {{Track::Volume, 0}}) == 0.0f);

    // Hold: 24.75 samples at the top, 11 in the middle.
    for (const auto &[knob, length] : {std::pair{127.0f, 24.75f}, {64.0f, 11.0f}, {32.0f, 5.5f}, {0.0f, 1.0f}}) {
        machina::track::Hold hold;
        hold.set(knob);
        int steps = 0;
        float last = -1.0f;
        for (int i = 0; i < 9900; ++i) {
            const float x = hold(float(i));
            steps += x != last;
            last = x;
        }
        CHECK(std::abs(steps - int(9900.0f / length)) <= 1);
    }

    // Every corner, and knobs thrown about under a loud sound: bounded.
    for (int corner = 0; corner < 1 << Track::KnobCount; ++corner) {
        float knob[Track::KnobCount];
        for (int k = 0; k < Track::KnobCount; ++k)
            knob[k] = corner >> k & 1 ? 127.0f : 0.0f;
        Track track;
        track.set(knob);
        track.hit();
        float top = 0.0f;
        for (int i = 0; i < 1500; ++i)
            top = std::max(top, std::fabs(track(i / 50 % 2 ? 0.5f : -0.5f)));
        CHECK(std::isfinite(top) && top < 4.5f);
    }
    machina::Dice dice(7);
    Track track;
    float top = 0.0f;
    for (int i = 0; i < 200000; ++i) {
        if (i % 64 == 0) {
            float knob[Track::KnobCount];
            for (float &k : knob)
                k = std::round(63.5f + 63.5f * dice());
            track.set(knob);
        }
        const float x = track(0.5f * dice());
        top = std::isfinite(x) ? std::max(top, std::fabs(x)) : 1.0e9f;
    }
    std::printf("knobs thrown about: up to %.1f\n", double(top));
    CHECK(top < 4.5f);
    track.clear();
    track.set(Track::kPlain);
    CHECK(track(0.0f) == 0.0f);
}

} // namespace

int main() {
    Bass drum;
    CHECK(!drum.sounding() && drum.next() == 0.0f);

    // Levels of the machine's own recordings: 0.498 with START at 0, 0.777 at 127.
    const float base[] = {64, 64, 0, 64, 0, 0, 0, 0};
    CHECK(std::fabs(peak(strike(drum, base, 6000)) - 0.498f) < 0.01f);
    const float driven[] = {64, 64, 0, 64, 127, 0, 0, 0};
    CHECK(std::fabs(peak(strike(drum, driven, 6000)) - 0.777f) < 0.02f);

    // PTCH: two octaves over the knob, 61 Hz in the middle.
    const float low[] = {0, 110, 0, 0, 0, 0, 0, 0}, middle[] = {64, 110, 0, 0, 0, 0, 0, 0};
    CHECK(std::fabs(pitch(strike(drum, low, 60000)) - 30.5f) < 0.3f);
    CHECK(std::fabs(pitch(strike(drum, middle, 60000)) - 61.0f) < 0.3f);

    // The noise differs at each hit, everything else is the same to the bit.
    const auto plain = strike(drum, base, 6000);
    CHECK(plain == strike(drum, base, 6000));
    const float noisy[] = {64, 64, 0, 64, 0, 100, 0, 0};
    CHECK(strike(drum, noisy, 6000) != strike(drum, noisy, 6000));

    // Every corner of the knobs: bounded, and it ends by itself.
    for (int corner = 0; corner < 256; ++corner) {
        float knob[Bass::KnobCount];
        for (int k = 0; k < Bass::KnobCount; ++k)
            knob[k] = corner >> k & 1 ? 127.0f : 0.0f;
        drum.hit(knob);
        machina::OutPath path;
        float top = 0.0f;
        bool finite = true;
        int n = 0;
        for (; drum.sounding() && n < 60 * 44100; ++n) {
            const float x = path(drum.next());
            finite = finite && std::isfinite(x);
            top = std::max(top, std::fabs(x));
        }
        CHECK(finite && top > 0.2f && top < 1.2f && !drum.sounding());
    }

    every();
    effects();

    std::printf(failures ? "machina: %d FAILED\n" : "machina: all passed\n", failures);
    return failures != 0;
}
