#pragma once

#include "Rack.hpp"
#include "fv1/Programs.hpp"

/// @file Spin.hpp
/// @brief FV-1 EFFECTS: a Spin FV-1, the reverb chip of many pedals, emulated (fv1/upstream), with a panel laid out like
///        Doepfer's A-187-1: an effect chosen by two buttons, bypass, four parameters each with a knob, a CV and its amount.
///        Three are the chip's pots, the fourth is its clock.
///
/// The chip runs at a sample rate of its own, 32.768 kHz unless CLOCK says otherwise. What goes in and comes out is
/// resampled by a windowed sine that follows the clock, as its converters' filters do.
namespace rack {

/// @brief A signal kept for a moment, to be read between its samples.
class Between {
public:
    static constexpr int lobes = 8;                    ///< Half as many samples as each value is made of, at no stretch.
    void clear() { kept.fill(0.0f), at = 0; }
    void push(float x) { kept[at++ & mask] = x; }
    /// @brief The value @p ago samples before the last one pushed, with nothing above 0.45 / @p stretch of its rate.
    ///        @p ago has to be @ref lobes * @p stretch at least.
    float read(double ago, double stretch) const
    {
        const int reach = static_cast<int>(lobes * stretch);
        const double first = std::ceil(ago - reach);
        double x = (first - ago) / stretch;            // where in the window that sample is
        const double step = 1.0 / stretch;
        const std::uint32_t newest = at - 1;
        float sum = 0.0f;
        for (std::uint32_t back = static_cast<std::uint32_t>(std::max(first, 0.0)); x < lobes; ++back, x += step) sum += kept[(newest - back) & mask] * weight(x);
        return static_cast<float>(sum * step);
    }

private:
    static constexpr std::uint32_t size = 512, mask = size - 1;
    static constexpr int fine = 128;
    static float weight(double x)
    {
        const double p = std::fabs(x) * fine;
        const int i = static_cast<int>(p);
        if (i >= lobes * fine) return 0.0f;
        const auto& t = table();
        const float f = static_cast<float>(p - i);
        return t[static_cast<std::size_t>(i)] + f * (t[static_cast<std::size_t>(i) + 1] - t[static_cast<std::size_t>(i)]);
    }
    static const std::array<float, lobes * fine + 2>& table()
    {
        static const auto made = [] {
            std::array<float, lobes * fine + 2> t{};
            const auto bessel = [](double x) { double s = 1.0, a = 1.0; for (int k = 1; k < 30; ++k) a *= (x / (2 * k)) * (x / (2 * k)), s += a; return s; };
            for (std::size_t i = 0; i < t.size() - 2; ++i) {
                const double x = static_cast<double>(i) / fine, c = 0.88 * 3.14159265358979 * x, w = x / lobes;
                t[i] = static_cast<float>(0.88 * (i == 0 ? 1.0 : std::sin(c) / c) * bessel(6.5 * std::sqrt(1.0 - w * w)) / bessel(6.5));
            }
            return t;
        }();
        return made;
    }
    std::array<float, size> kept{};
    std::uint32_t at = 0;
};

inline Panel spinPanel()
{
    return {"fv",
            {{"p1", "POT 1", 0, 1, 0.5f}, {"p2", "POT 2", 0, 1, 0.5f}, {"p3", "POT 3", 0, 1, 0.3f}, {"clock", "CLOCK", -24, 12, 0},
             {"a1", "CV 1", 0, 1, 1}, {"a2", "CV 2", 0, 1, 1}, {"a3", "CV 3", 0, 1, 1}, {"a4", "CV 4", 0, 1, 1}, {"mix", "MIX", 0, 1, 0.5f}},
            {{"prog", "EFFECT", 0, spin::places - 1, 0}, {"bypass", "BYPASS", 0, 1, 0}},
            {{"cv1", "CV 1"}, {"cv2", "CV 2"}, {"cv3", "CV 3"}, {"cv4", "CV 4"}, {"in1", "IN 1"}, {"in2", "IN 2"}},
            {{"out1", "OUT 1"}, {"out2", "OUT 2"}}};
}

class Spin final : public Module {
public:
    static constexpr double full = 8.0;                ///< The chip's full scale, V: a 5 V wave has 4 dB to spare.
    static constexpr double crystal = 32768.0;
    explicit Spin(spin::Shelf& s) : shelf(s), chip(fv1_create(nullptr)) {}
    void prepare(double r) override { rate = r, clear(); }
    void clear() override
    {
        out = {};
        fv1_reset(chip.get(), 1);
        for (Between* b : {&heard[0], &heard[1], &made[0], &made[1]}) b->clear();
        phase = 0.0, coupled = {}, dry = {};
        for (std::size_t i = 0; i < knob.size(); ++i) now[i] = knob[i];
    }
    void set(const float* k, const float* s) override
    {
        for (std::size_t i = 0; i < knob.size(); ++i) knob[i] = static_cast<double>(k[i]);
        program = static_cast<int>(std::lround(s[0])), bypassed = s[1] > 0.5f;
    }
    void begin(const cell::Io&) override
    {
        // another program, or this one changed: down in 4 ms, then it is put in
        std::uint32_t r = revision;
        if (pending || !shelf.fetch(program, r, next)) return;
        if (program != playing || r != revision) pending = true, revision = r, playing = program;
    }
    void sample(int) override
    {
        const double ease = 200.0 / rate;
        for (std::size_t i = 0; i < knob.size(); ++i) now[i] += (knob[i] - now[i]) * std::min(1.0, ease);
        const double coupling = 6.2831853 * 4.0 / rate;   // its capacitors
        for (std::size_t c = 0; c < 2; ++c) {
            const double x = c == 1 && !has(5) ? in[4] : in[4 + c];
            coupled[c] += (x - coupled[c]) * coupling;
            dry[c] = x, heard[c].push(static_cast<float>((x - coupled[c]) / full));
        }
        gate += (pending || bypassed ? -1.0 : 1.0) * 250.0 / rate;
        gate = std::clamp(gate, 0.0, 1.0);
        if (pending && gate <= 0.0) {
            loaded = revision != 0 && fv1_load_words(chip.get(), next.data(), next.size()) == FV1_OK;
            for (Between& b : made) b.clear();
            pending = false;
        }
        std::array<double, 2> wet{};
        if (loaded) {
            const double hz = crystal * std::exp2(std::clamp(now[3] / 12.0 + now[7] * in[3], -2.0, 1.0));
            const double step = hz / rate, inStretch = std::max(1.0, 1.0 / step), outStretch = std::max(1.0, step);
            phase += step;
            while (phase >= 1.0) {
                phase -= 1.0;
                const double ago = phase / step + Between::lobes * inStretch;   // when it fell, within this sample
                float l = 0.0f, r = 0.0f;
                fv1_set_pots(chip.get(), pot(0), pot(1), pot(2));
                fv1_process_sample(chip.get(), heard[0].read(ago, inStretch), heard[1].read(ago, inStretch), &l, &r);
                made[0].push(l), made[1].push(r);
            }
            for (std::size_t c = 0; c < 2; ++c) wet[c] = full * static_cast<double>(made[c].read(Between::lobes * outStretch + 1.0 - phase, outStretch));   // (the last one is that long gone)
        }
        const double w = now[8] * gate, d = bypassed ? 1.0 - now[8] * gate : 1.0 - now[8];
        for (std::size_t c = 0; c < 2; ++c) out[c] = std::clamp(dry[c] * d + wet[c] * w, -12.0, 12.0);
    }
    bool text(bool k, int i, float v, char* to, std::size_t size) const override
    {
        const double x = static_cast<double>(v);
        if (k && i < 3) {   // "45 % FEEDBACK": the display takes it apart
            const auto name = shelf.tell(program).pots[static_cast<std::size_t>(i)];
            if (name[0]) std::snprintf(to, size, "%.0f %% %s", 100.0 * x, name.data());
            else std::snprintf(to, size, "%.0f %% POT %d", 100.0 * x, i);
        } else if (k && i == 3) std::snprintf(to, size, "%.1f kHz", crystal * 0.001 * std::exp2(x / 12.0));
        else if (k) std::snprintf(to, size, "%.0f %%", 100.0 * x);
        else if (i == 0) {
            const auto name = shelf.tell(static_cast<int>(std::lround(v))).name;
            std::snprintf(to, size, "%s", name[0] ? name.data() : "NOT HERE");
        } else {   // what is wrong with the program, or RUNS (an empty text would become the core's own)
            const auto p = shelf.tell(program);
            std::snprintf(to, size, "%s", !p.name[0] ? "NO SUCH PROGRAM" : p.error[0] ? p.error.data() : "RUNS");
        }
        return true;
    }

private:
    float pot(std::size_t i) const { return static_cast<float>(std::clamp(now[i] + now[4 + i] * in[i] * 0.2, 0.0, 1.0)); }   // 5 V: the knob's whole way
    struct Gone { void operator()(fv1_engine* e) const { fv1_destroy(e); } };
    spin::Shelf& shelf;
    std::unique_ptr<fv1_engine, Gone> chip;
    spin::Image next{};
    std::uint32_t revision = 0;
    int program = 0, playing = -1;
    bool pending = false, loaded = false, bypassed = false;
    std::array<Between, 2> heard, made;
    std::array<double, 9> knob{}, now{};
    std::array<double, 2> coupled{}, dry{};
    double rate = 48000.0, phase = 0.0, gate = 0.0;
};

}  // namespace rack
