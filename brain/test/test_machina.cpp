// The Machinedrum-tuned drum models (cells/machina), without the machine: the figures below were read off its
// recordings (tools/mdref, where compare.py measures the whole sound against it).
#include "TrxBass.hpp"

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

    std::printf(failures ? "machina: %d FAILED\n" : "machina: all passed\n", failures);
    return failures != 0;
}
