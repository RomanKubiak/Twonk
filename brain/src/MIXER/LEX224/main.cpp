/// @file main.cpp
/// @brief lex224: Lexicon's 224 and 224XL digital reverberators, as a cell. Cineol-X's engine (upstream/,
///        a submodule: its code is not ours to copy) plays the units' 28 programs from what their own
///        firmware made of them at build time (bank.sh, rom/).
///
/// A fader at -1 is as the program has it. Added for an insert: MIX with the dry sound straight through,
/// LEVEL, SPILLOVER (the last program's tail rings on beside the next), and resting on silence.
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <future>
#include <memory>
#include <utility>

#include "runtime/Cell.hpp"
#include "Describe.hpp"
#include "native-hall/core/control_scales.hpp"
#include "native-hall/desktop/engine22448.hpp"
#include "native-hall/desktop/runtime.hpp"
#include "native-hall/desktop/space_clock.hpp"

extern "C" const unsigned char lex224_bank[], lex224_xl_bank[];

namespace {

using namespace lex;
namespace xl = cineol::xl;
using Quad = std::array<float, 4>;
using Cells = std::array<std::uint8_t, 48>;

static_assert(native_hall::program_count == originals && xl::graphs.size() == programCount - originals);
static_assert(paramCount <= cell::maxParams && pFader + faderCount <= 64);   // the mod matrix reaches the first 64

constexpr float quiet = 1e-6f;                  ///< -120 dBFS: nothing comes in
constexpr float settled = 2.0e-4f;              ///< -74 dBFS: a tail below it is the converters' own noise
constexpr double restAfter = 1.5;               ///< seconds of that, and the cell rests
constexpr float cutStep = 1.0f / 480.0f;        ///< a program changed without spillover: 10 ms
constexpr unsigned late = native_hall::DesktopEngine48::latency_samples - xl::Runtime::latency_samples;

const native_hall::ProgramBank& bank() { return *reinterpret_cast<const native_hall::ProgramBank*>(lex224_bank + sizeof(native_hall::BankHeader)); }
const xl::Bank& xlBank() { return *reinterpret_cast<const xl::Bank*>(lex224_xl_bank + sizeof(xl::BankHeader)); }
template <class Header> bool sound(const unsigned char* at)
{
    Header h, expected;
    std::memcpy(&h, at, sizeof h);
    return !std::memcmp(h.magic, expected.magic, sizeof h.magic) && h.version == expected.version && h.size == expected.size;
}

constexpr bool isXl(int program) { return program >= originals; }
const xl::ProgramData& dataOf(int program) { return xlBank().programs[static_cast<std::size_t>(program - originals)]; }

/// @brief The original's controls where nobody has moved them, on the faders' 0..255.
int originalStands(int cell)
{
    switch (cell) {
    case 0: return 17 * 8;
    case 1: return 14 * 8;
    case 2: return 5 * 8;
    case 3: return 23 * 8;
    case 4: return 75;   // 21 of 71
    case 10: return 4;
    default: return 0;
    }
}
int depthOf(int raw) { return raw * 72 / 256; }
/// @brief The outputs a program is heard on: A and C, the splits' two halves on A and B, the echoes' on C and A.
int outputOf(int program, int side)
{
    if (program >= 23) return side;
    if (program == 20) return side ? 0 : 2;
    return side ? 2 : 0;
}

/// @brief One player: both engines (made with all their filters: Lex224's constructor), and the clock SPACE slows them by.
struct Player {
    native_hall::DesktopEngine48 original;
    xl::Runtime extended;
    cineol::SpaceClock clock;
    std::array<Quad, late> align{};
    unsigned alignAt = 0;
    int program = -1;
    float ratioTo = 1.0f, dirt = 0.0f, dirtTo = 0.0f, factor = 1.0f;
    bool follow = false;
    unsigned tick = 0;
    std::array<std::size_t, 2> routes{0, 2};

    void select(int to, float ratio, float dirty, bool filtersFollow)
    {
        program = to;
        if (isXl(to)) extended.select(xlBank(), static_cast<unsigned>(to - originals));
        else original.activate(bank(), static_cast<unsigned>(to));
        align.fill({});
        alignAt = 0;
        ratioTo = ratio;
        clock.reset(ratio);
        dirt = dirtTo = dirty;
        follow = filtersFollow;
        factor = follow ? 1.0f : 1.0f / ratio;
        tick = 0;
    }
    Quad process(float l, float r) noexcept
    {
        dirt += 0.002f * (dirtTo - dirt);
        if (std::fabs(dirt - dirtTo) < 1e-5f) dirt = dirtTo;
        const float want = follow ? 1.0f : 1.0f / clock.ratio();
        factor += 0.002f * (want - factor);
        if (std::fabs(want - factor) < 1e-5f) factor = want;
        const bool extendedOne = isXl(program);
        if ((tick++ & 31u) == 0) {
            if (extendedOne) {
                extended.set_dirt(dirt);
                extended.set_clock_factor(factor);
            } else {
                original.set_dirt(dirt);
                original.set_clock_factor(factor);
            }
        }
        return clock.process(l, r, ratioTo, [&](float left, float right) noexcept {
            Quad four;
            float a, b;
            if (!extendedOne) {
                original.process(left, right, a, b, true, &four);
                return four;
            }
            extended.process(left, right, a, b, true, &four);
            std::swap(four, align[alignAt]);
            alignAt = (alignAt + 1) % late;
            return four;
        });
    }
};

class Lex224 final : public cell::Processor {
public:
    Lex224()
    {
        cell::Descriptor d{};
        describe(d);
        for (int i = 0; i < paramCount; ++i) v[static_cast<std::size_t>(i)] = d.params[i].def;
        if (!sound<native_hall::BankHeader>(lex224_bank) || !sound<xl::BankHeader>(lex224_xl_bank)) {
            std::fprintf(stderr, "cell lex224: the programs built in are not what this engine reads\n");
            return;
        }
        // a player works out all its programs' filters, some two seconds on the brain: the core is told so while the first
        // is made, and the second, for the tails of programs left, comes when the cell plays already
        const auto make = [] {
            auto p = std::make_unique<Player>();
            p->original.prepare_audio();
            p->clock.prepare();
            return p;
        };
        auto first = std::async(std::launch::async, make);
        while (first.wait_for(std::chrono::milliseconds(300)) != std::future_status::ready) cell::alive();
        players[0] = first.get();
        making = std::async(std::launch::async, [this, make] {
            players[1] = make();
            both.store(true, std::memory_order_release);
        });
    }
    /// @brief Wait for the second player (the tests).
    void settle() { making.wait(); }
    void prepare(float sampleRate) override
    {
        rate = sampleRate > 0.0f ? sampleRate : 48000.0;
        smooth = static_cast<float>(1.0 - std::exp(-1.0 / (0.005 * rate)));
        reset();
    }
    void reset() override
    {
        if (!players[0]) return;
        now().program = -1;   // selected again, which clears it
        tail = 0.0f;
        resting = false;
        still = 0;
        gate = 1.0f;
        mix = v[pMix];
        gain = gainOf();
        dirty = true;
    }
    void setParams(const float* values, int count) override
    {
        for (std::size_t i = 0; i < std::min<std::size_t>(static_cast<std::size_t>(std::max(count, 0)), paramCount); ++i)
            if (std::isfinite(values[i]) && values[i] != v[i]) {
                v[i] = values[i];
                dirty = true;
            }
    }
    void process(const cell::Io& io) override
    {
        const unsigned int n = std::min(io.frames, static_cast<unsigned int>(cell::maxFrames));
        float peak = 0.0f;
        for (unsigned int i = 0; i < n; ++i)
            for (std::size_t c = 0; c < 2; ++c) {
                const float x = std::isfinite(io.in[c][i]) ? io.in[c][i] : 0.0f;
                dry[c][i] = x;
                peak = std::max(peak, std::fabs(x));
            }
        m[mIn] = std::max(m[mIn], peak);
        if (!players[0]) {
            for (std::size_t c = 0; c < 2; ++c) std::copy(dry[c].begin(), dry[c].begin() + n, io.out[c]);
            return;
        }
        const bool silent = peak < quiet;
        if (resting && silent && program() == now().program) {
            if (dirty) apply();
            for (std::size_t c = 0; c < 2; ++c) std::fill(io.out[c], io.out[c] + n, 0.0f);
            return;
        }
        if (!silent || program() != now().program) {
            resting = false;
            still = 0;
        }
        change();
        if (dirty) apply();
        const float toMix = std::clamp(v[pMix], 0.0f, 1.0f), toGain = gainOf();
        const float gateStep = still > static_cast<unsigned>(restAfter * rate) ? -1.0f / 1024.0f : 1.0f / 64.0f;
        std::array<float, 4> top{};
        for (unsigned int i = 0; i < n; ++i) {
            mix = std::fabs(toMix - mix) < 1e-5f ? toMix : mix + (toMix - mix) * smooth;
            gain = std::fabs(toGain - gain) < 1e-5f ? toGain : gain + (toGain - gain) * smooth;
            gate = std::clamp(gate + gateStep, 0.0f, 1.0f);
            const Quad four = now().process(dry[0][i], dry[1][i]);
            for (std::size_t k = 0; k < 4; ++k) top[k] = std::max(top[k], std::fabs(four[k]));
            float wet[2] = {four[now().routes[0]], four[now().routes[1]]};
            if (tail > 0.0f) {
                const Quad old = last().process(0.0f, 0.0f);
                const float fade = tail * tail * (3.0f - 2.0f * tail);
                for (std::size_t c = 0; c < 2; ++c) wet[c] += old[last().routes[c]] * fade;
                tail = std::max(0.0f, tail - tailStep);
            }
            for (std::size_t c = 0; c < 2; ++c) {
                io.out[c][i] = (dry[c][i] * (1.0f - mix) + wet[c] * gate * mix) * gain;
                m[mOut] = std::max(m[mOut], std::fabs(io.out[c][i]));
            }
        }
        for (std::size_t k = 0; k < 4; ++k) m[mA + k] = std::max(m[mA + k], top[k]);
        // a tail that has come down to the converters' noise, and stays there, is over
        if (silent && tail <= 0.0f && *std::max_element(top.begin(), top.end()) < settled) still += n;
        else still = 0;
        resting = still > 0 && gate <= 0.0f;
    }
    void readMeters(float* to, int count) override
    {
        if (count < meterCount) return;
        std::copy(m.begin(), m.end(), to);
        m.fill(0.0f);
    }
    float stands(int index, float value) const override
    {
        if (value >= 0.0f) return value;
        if (index >= pFader && index < pFader + faderCount) {
            const int cell = faders[index - pFader].cell;
            return static_cast<float>(isXl(program()) ? dataOf(program()).controls.factory[static_cast<std::size_t>(cell)] : originalStands(cell));
        }
        if (index == pLeft || index == pRight) return static_cast<float>(outputOf(program(), index - pLeft));
        return value;
    }
    bool changed() override { return std::exchange(fresh, false); }
    void paramText(int index, float value, char* out, std::size_t size) const override
    {
        const double x = static_cast<double>(value);
        if (index >= pFader && index < pFader + faderCount) return faderText(faders[index - pFader].cell, index, value, out, size);
        switch (index) {
        case pMix:
        case pDirt: std::snprintf(out, size, "%.0f%%", x * 100.0); return;
        case pInput:
        case pLevel: std::snprintf(out, size, "%+.1f dB", x); return;
        case pSpace: std::snprintf(out, size, "%.1f KHZ", words(program()) * (1.0 - 0.5 * x) / 1000.0); return;
        case pProgram: std::snprintf(out, size, "%s", programNames[std::clamp(static_cast<int>(std::lround(x)), 0, programCount - 1)]); return;
        case pSpillTime: std::snprintf(out, size, "%.1f S", x); return;
        case pLeft:
        case pRight: std::snprintf(out, size, "%c", 'A' + std::clamp(static_cast<int>(std::lround(stands(index, value))), 0, 3)); return;
        case pRate:
        case pStep:
        case pResponse: std::snprintf(out, size, "%.0f", x); return;
        default: Processor::paramText(index, value, out, size);
        }
    }

private:
    int program() const { return std::clamp(static_cast<int>(std::lround(v[pProgram])), 0, programCount - 1); }
    Player& now() { return *players[active]; }
    Player& last() { return *players[1 - active]; }
    float gainOf() const { return std::pow(10.0f, v[pLevel] / 20.0f); }
    float ratio() const { return 1.0f - 0.5f * std::clamp(v[pSpace], 0.0f, 1.0f); }
    /// @brief A program's words a second: the more steps it has, the fewer.
    static double words(int program)
    {
        return isXl(program) ? 30720000.0 / (9.0 * xl::graphs[static_cast<std::size_t>(program - originals)].rows) : 20480.0;
    }

    /// @brief Another program: the free player takes it, and the last one rings out, long or short.
    void change()
    {
        const int to = program();
        if (to == now().program) return;
        if (now().program >= 0 && both.load(std::memory_order_acquire)) {
            if (tail > 0.0f) {   // both are busy: the older tail is hurried away first
                tailStep = std::max(tailStep, cutStep);
                return;
            }
            active = 1 - active;
            tail = 1.0f;
            tailStep = v[pSpill] > 0.5f ? static_cast<float>(1.0 / (static_cast<double>(std::clamp(v[pSpillTime], 0.5f, 10.0f)) * rate)) : cutStep;
        }
        now().select(to, ratio(), std::clamp(v[pDirt], 0.0f, 1.0f), v[pFilters] > 0.5f);
        dirty = fresh = true;
    }
    /// @brief The faders as they stand, for the program loaded.
    Cells cells() const
    {
        Cells to{};
        if (isXl(program())) to = dataOf(program()).controls.factory;
        for (int i = 0; i < faderCount; ++i)
            to[static_cast<std::size_t>(faders[i].cell)] =
                static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(stands(pFader + i, v[static_cast<std::size_t>(pFader + i)]))), 0, 255));
        if (isXl(program())) dataOf(program()).resolve_controls(to);
        return to;
    }
    void apply()
    {
        Player& p = now();
        if (p.program != program()) return;   // still waiting for a free player: its values come with it
        dirty = false;
        p.ratioTo = ratio();
        p.dirtTo = std::clamp(v[pDirt], 0.0f, 1.0f);
        p.follow = v[pFilters] > 0.5f;
        for (std::size_t side = 0; side < 2; ++side) {
            const int index = pLeft + static_cast<int>(side);
            p.routes[side] = static_cast<std::size_t>(std::clamp(static_cast<int>(std::lround(stands(index, v[static_cast<std::size_t>(index)]))), 0, 3));
        }
        const float input = std::clamp(v[pInput], -36.0f, 12.0f);
        const bool motion = v[pMotion] > 0.5f, optimize = v[pOptimize] > 0.5f;
        const Cells raw = cells();
        if (isXl(p.program)) {
            p.extended.controls(raw, motion, input, 1.0f, 1.0f, 0, 2, optimize);
            p.extended.set_dark_stability(v[pDark] > 0.5f ? 1.0f : 0.0f);
            return;
        }
        native_hall::Parameters to;
        to.program = static_cast<unsigned>(p.program);
        to.input_db = input;
        to.hall.bass = std::max(1, raw[0] >> 3);
        to.hall.mid = raw[1] >> 3;
        to.hall.crossover = raw[2] >> 3;
        to.hall.treble = raw[3] >> 3;
        to.hall.depth = depthOf(raw[4]);
        to.hall.predelay_ms = native_hall::resolve_predelay(to.program, raw[5] + native_hall::predelay_minima[to.program]);
        to.hall.diffusion = std::max(1, raw[10] >> 2);
        to.hall.mode_enhancement = motion;
        to.hall.decay_optimization = optimize;
        const auto whole = [this](int index) { return std::clamp(static_cast<int>(std::lround(v[static_cast<std::size_t>(index)])), 1, 16); };
        to.hall.modulation_period = static_cast<std::uint8_t>(std::max(1, whole(pRate) - 1));
        to.hall.modulation_step = static_cast<std::uint8_t>(4 * whole(pStep));
        to.hall.optimization_response = static_cast<std::uint8_t>(whole(pResponse));
        p.original.set_parameters(to);
    }
    /// @brief A fader's value as the unit's display had it.
    void faderText(int cell, int index, float value, char* out, std::size_t size) const
    {
        const int raw = std::clamp(static_cast<int>(std::lround(stands(index, value))), 0, 255);
        if (isXl(program())) {
            const auto& data = dataOf(program());
            Cells all = cells();
            all[static_cast<std::size_t>(cell)] = static_cast<std::uint8_t>(raw);
            data.resolve_controls(all);
            for (unsigned page = 0; page < data.page_count; ++page)
                for (unsigned slot = 0; slot < 6; ++slot)
                    if (data.pages[page].cells[slot] == cell) {
                        std::snprintf(out, size, "%s", data.display_value(page, slot, all).data());
                        for (char* c = out; *c; ++c)
                            if (*c >= 'a' && *c <= 'z') *c = static_cast<char>(*c - 'a' + 'A');
                        return;
                    }
            std::snprintf(out, size, "--");
            return;
        }
        namespace scales = native_hall::scales;
        switch (cell) {
        case 0:
        case 1: std::snprintf(out, size, "%.1f S", static_cast<double>(scales::times[raw >> 3])); return;
        case 2:
        case 3: std::snprintf(out, size, "%d HZ", scales::frequencies[raw >> 3]); return;
        case 4: std::snprintf(out, size, "%d", depthOf(raw)); return;
        case 5: {
            const auto p = static_cast<unsigned>(program());
            std::snprintf(out, size, "%d MS", native_hall::resolve_predelay(p, raw + native_hall::predelay_minima[p]));
            return;
        }
        case 10: std::snprintf(out, size, "%d", std::max(1, raw >> 2)); return;
        default: std::snprintf(out, size, "--");
        }
    }

    std::array<std::unique_ptr<Player>, 2> players;
    std::atomic<bool> both{false};   ///< The second player is there
    std::size_t active = 0;
    std::array<float, paramCount> v{};
    std::array<float, meterCount> m{};
    std::array<std::array<float, cell::maxFrames>, 2> dry{};
    double rate = 48000.0;
    float smooth = 0.004f, mix = 0.35f, gain = 1.0f, gate = 1.0f, tail = 0.0f, tailStep = cutStep;
    unsigned still = 0;
    bool dirty = true, fresh = false, resting = false;
    std::future<void> making;        ///< Last: it is waited for before the rest goes
};

}  // namespace

int main(int argc, char** argv)
{
    cell::Spec spec{};
    spec.describe = describe;
    spec.make = [](int) -> std::unique_ptr<cell::Processor> { return std::make_unique<Lex224>(); };
    return cell::run(argc, argv, spec);
}
