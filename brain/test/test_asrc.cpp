// AsrcStream: a sine from a 44.1 kHz clock to a 48 kHz one (and back), the clocks a little off
// and the two sides in blocks of their own sizes: no gaps, the pitch right, and clean.
// g++ -std=c++20 -O2 -Iinclude test/test_asrc.cpp -o /tmp/test_asrc && /tmp/test_asrc
#include "AUDIO/Asrc.hpp"

#include <cstdio>
#include <memory>

namespace {
int fails = 0;
void ck(const char* what, bool ok)
{
    std::printf("%-70s %s\n", what, ok ? "ok" : "FAIL");
    if (!ok) ++fails;
}

/// The error left in @p x after the sine at @p w radians a frame that fits it best, in dB below it.
/// The frequency is searched around @p w: the converter follows the clocks, it does not know them.
double residual(const std::vector<float>& x, double w, double& best)
{
    double worst = 0.0;
    const auto at = [&](double v) {
        double ss = 0, sc = 0, cc = 0, xs = 0, xc = 0, xx = 0;
        for (std::size_t i = 0; i < x.size(); ++i) {
            const double s = std::sin(v * i), c = std::cos(v * i);
            ss += s * s, sc += s * c, cc += c * c, xs += x[i] * s, xc += x[i] * c, xx += static_cast<double>(x[i]) * x[i];
        }
        const double det = ss * cc - sc * sc, a = (xs * cc - xc * sc) / det, b = (xc * ss - xs * sc) / det;
        return std::max(1e-15, (xx - a * xs - b * xc) / xx);
    };
    best = w;
    double step = w * 2e-5, e = at(w);
    while (step > w * 1e-10) {
        const double up = at(best + step), down = at(best - step);
        if (up < e) best += step, e = up;
        else if (down < e) best -= step, e = down;
        else step *= 0.5;
    }
    worst = e;
    return 10.0 * std::log10(worst);
}

void run(const char* what, double inRate, double outRate, double inTrue, double outTrue, double cutoff, double hz, unsigned inBlock, unsigned outBlock)
{
    constexpr int ch = 16;
    auto s = std::make_unique<AsrcStream<ch>>(cutoff);
    const double pi = 3.14159265358979323846;
    std::vector<float> in(inBlock * ch), out(outBlock * ch), got, other;
    double tIn = 0.0, tOut = 0.0;
    std::uint64_t n = 0;
    const double seconds = 60.0;
    bool silentOther = true;
    while (tOut < seconds) {
        if (tIn <= tOut) {
            for (unsigned i = 0; i < inBlock; ++i, ++n)
                for (int c = 0; c < ch; ++c) in[i * ch + c] = c == 3 ? static_cast<float>(0.5 * std::sin(2 * pi * hz / inTrue * static_cast<double>(n))) : 0.0f;
            s->push(in.data(), inBlock);
            tIn += inBlock / inTrue;
        } else {
            s->pull(out.data(), outBlock, inRate / outRate, outBlock / outRate);
            if (tOut > seconds - 1.0)
                for (unsigned i = 0; i < outBlock; ++i) {
                    got.push_back(out[i * ch + 3]);
                    silentOther = silentOther && out[i * ch + 2] == 0.0f && out[i * ch + 4] == 0.0f;
                }
            tOut += outBlock / outTrue;
        }
    }
    double w = 0.0;
    const double db = residual(got, 2 * pi * hz / outTrue, w);
    const double cents = 1200.0 * std::log2(w * outTrue / (2 * pi) / hz);
    std::printf("%s: %.0f Hz  error %.1f dB  off %.3f cents  dry %u over %u  in hand %.0f\n", what, hz, db, cents, s->dry.load(), s->over.load(),
                static_cast<double>(s->level.load()));
    ck("...no gaps", s->dry.load() == 0 && s->over.load() == 0);
    ck("...in tune (0.1 cent)", std::fabs(cents) < 0.1);
    // the slow trim of the ratio is a jitter: its error grows with the frequency
    ck("...clean (-65 dB at 1 kHz)", db < -65.0 + std::max(0.0, 20.0 * std::log10(hz / 1000.0)));
    ck("...and only on its own channel", silentOther);
}
}  // namespace

int main()
{
    run("44.1 -> 48, as the units run", 44100, 48000, 44101, 48009, 0.48, 1000, 128, 256);
    run("44.1 -> 48, 200 ppm out", 44100, 48000, 44109, 48000, 0.48, 1000, 128, 256);
    run("44.1 -> 48, high", 44100, 48000, 44101, 48009, 0.48, 12000, 128, 256);
    run("48 -> 44.1", 48000, 44100, 48009, 44101, 0.4594, 1000, 256, 128);
    run("48 -> 44.1, long blocks", 48000, 44100, 48009, 44101, 0.4594, 440, 512, 128);
    std::printf(fails ? "%d FAILED\n" : "all ok\n", fails);
    return fails != 0;
}
