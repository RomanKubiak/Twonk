// The Machinedrum-tuned drum models (cells/machina), without the machine: the figures below were read off its
// recordings (tools/mdref, where compare.py measures the whole sound against it).
#include "Machina.hpp"

#include <cstdio>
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

    std::printf(failures ? "machina: %d FAILED\n" : "machina: all passed\n", failures);
    return failures != 0;
}
