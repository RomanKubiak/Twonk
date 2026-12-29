/// @file main.cpp
/// @brief hr16b: the Alesis HR-16:B's sound board, as a cell. lemus's model of it (upstream/, AGPL-3.0) - the
///        DM3AG's sample format, levels and pans, its DAC and the filters after it - plays Alesis's own
///        samples (rom/, not in the repository): sixteen pads, to OUT 1 and OUT 2, each in stereo.
///
/// The unit's processor is left out, for the steps are Twonk's: a note is one of the pads', and starts its
/// voice at once with what the firmware would have sent the chip - the pad's sound, tune, level, pan and
/// output, and its velocity by the firmware's own curve. So any pad can play any of the 47 sounds.
///
/// The voices are the chip's (upstream dm3ag.cpp), with two things it has not, for a step's own settings
/// (Hit.hpp): a tune between its 32, and an envelope and a filter. Without them they are the same to the bit.
#include "runtime/BoardPlayer.hpp"
#include "Describe.hpp"
#include "hr16/core/analog.h"
#include "hr16/core/resampler.h"

extern "C" const unsigned char hr16b_sound[];   // U16, then U15: a megabyte

namespace {

using namespace hr;

constexpr float outputGain = 8.0f;   ///< The kick at velocity 100 peaks at -6 dBFS.

/// @brief What the firmware takes off a hit for its velocity, in eighths of a halving: 0 at 118 and over,
///        32 at 1 to 3 (read off its commands to the chip, which are the same for every pad).
constexpr int underAt(int velocity)
{
    return velocity >= 118 ? 0 : velocity >= 93 ? 5 - (velocity - 93) / 5 : velocity >= 49 ? 16 - (velocity - 49) / 4 : 32 - (std::max(velocity, 1) - 1) / 3;
}
static_assert(underAt(1) == 32 && underAt(48) == 17 && underAt(49) == 16 && underAt(92) == 6 && underAt(93) == 5 && underAt(100) == 4 && underAt(117) == 1);

class Hr16b {
public:
    static constexpr int outputs = channels, steps = hr16::kAnalogOversample;
    struct Set {   ///< A pad's.
        int start = 0, tune = 16, under = 0, pan = 3, out = 0;
    };
    std::array<Set, pads> set;

    Hr16b() { analog.setParams(hr16::Analog::hr16b()); }
    static double rate() { return hr16::Analog::kRate; }
    static int padOf(int note)
    {
        for (int p = 0; p < pads; ++p)
            if (padList[p].note == note) return p;
        return -1;
    }
    bool hit(int note, int velocity, const hit::Shape& shape)
    {
        const int p = padOf(note);
        if (p < 0) return false;
        const Set& s = set[static_cast<std::size_t>(p)];
        Voice& v = voices[static_cast<std::size_t>(padList[p].voice)];
        const int under = s.under + underAt(velocity), exponent = under >> 3;
        v.pos = static_cast<std::uint32_t>(s.start) << 4;
        v.shift = 8;
        v.phase = 0;
        const int own = (s.tune + 16) * fine;
        v.step = shape.pitch == 0.0f ? own : static_cast<int>(std::lround(own * std::exp2(static_cast<double>(shape.pitch) / 12.0)));
        v.mantissa = 15 - (under & 7);
        v.gain = {panLeft[s.pan], panRight[s.pan]};
        for (std::size_t k = 0; k < 2; ++k) v.down[k] = v.gain[k] == 0 ? off : std::min(off, 4 + exponent);
        v.bus = s.out;
        v.sample = static_cast<std::int8_t>(rom(v.pos)) * 256;
        v.active = true;
        v.shape.start(shape, static_cast<float>(hr16::kFrameRate));
        return true;
    }
    void frame(float to[steps][outputs])
    {
        std::int32_t sum[outputs] = {};
        for (Voice& v : voices) {
            if (!v.active) continue;
            std::int32_t scaled = v.sample * v.mantissa;
            if (v.shape.active()) scaled = static_cast<std::int32_t>(std::lround(std::clamp(v.shape.process(static_cast<float>(scaled)), -4.0e6f, 4.0e6f)));
            const std::int32_t size = std::abs(scaled);
            for (std::size_t k = 0; k < 2; ++k) {
                if (v.down[k] >= off) continue;
                const std::int32_t s = static_cast<std::int32_t>((static_cast<std::int64_t>(size) * v.gain[k]) >> 8) >> v.down[k];
                sum[static_cast<std::size_t>(v.bus) * 2 + k] += scaled < 0 ? -s : s;
            }
            for (v.phase += v.step; v.phase >= 32 * fine && v.active; v.phase -= 32 * fine) v.active = advance(v);
            if (!v.active) v.sample = 0;
        }
        for (std::int32_t& s : sum) s = std::clamp(s, -hr16::Dm3ag::kFullScale, hr16::Dm3ag::kFullScale - 1);
        analog.frame(sum, to);
        for (int s = 0; s < steps; ++s)
            for (int k = 0; k < outputs; ++k) to[s][k] *= 0.1f;   // 10 V is full scale
    }
    bool busy() const
    {
        return std::any_of(voices.begin(), voices.end(), [](const Voice& v) { return v.active; });
    }
    bool settled() const { return analog.steady(1e-7); }
    void rest()
    {
        voices = {};
        analog.reset();
    }

private:
    static constexpr int fine = 1024;   ///< Parts of the chip's step of the read pointer, a 32nd of a byte.
    static constexpr int off = 32;
    static constexpr int panLeft[7] = {0, 50, 114, 256, 256, 256, 256}, panRight[7] = {256, 256, 256, 256, 114, 50, 0};
    struct Voice {
        bool active = false;
        std::uint32_t pos = 0;
        int shift = 8, phase = 0, step = 32 * fine;
        std::int32_t sample = 0;
        int mantissa = 0;
        std::array<int, 2> gain{}, down{off, off};
        int bus = 0;
        hit::Voice shape;
    };
    static std::uint8_t rom(std::uint32_t a) { return hr16b_sound[a & 0xFFFFF]; }
    /// @brief To the next byte: a single 80h halves the scale, three end the sound.
    static bool advance(Voice& v)
    {
        std::uint8_t b = rom(++v.pos);
        if (b == 0x80) {
            std::uint32_t run = 1;
            while (run < 3 && rom(v.pos + run) == 0x80) ++run;
            if (run >= 3) return false;
            if (v.shift > 0) --v.shift;
            v.pos += run;
            b = rom(v.pos);
        }
        v.sample = static_cast<std::int8_t>(b) * (1 << v.shift);
        return true;
    }

    std::array<Voice, 16> voices{};
    hr16::Analog analog;
};

class Cell final : public cell::Processor {
public:
    void prepare(float sampleRate) override { player.prepare(static_cast<double>(sampleRate)); }
    void reset() override { player.reset(); }
    void setParams(const float* values, int count) override
    {
        if (count < paramCount) return;
        const auto at = [&](int i, float min, float max) { return std::isfinite(values[i]) ? static_cast<int>(std::lround(std::clamp(values[i], min, max))) : 0; };
        for (int p = 0; p < pads; ++p) {
            Hr16b::Set& s = player.unit.set[static_cast<std::size_t>(p)];
            s.start = soundList[at(pSound + p, 0, sounds - 1)].start;
            s.tune = at(pTune + p, -16, 15) + 16;
            s.under = std::isfinite(values[pLevel + p]) ? static_cast<int>(std::lround(std::clamp(values[pLevel + p], -30.0f, 0.0f) / -0.75f)) : 0;
            s.pan = 3 - at(pPan + p, -3, 3);
            s.out = at(pOut + p, 1, 2) - 1;
        }
        if (std::isfinite(values[pTrim])) player.setGain(outputGain * std::pow(10.0f, std::clamp(values[pTrim], -24.0f, 12.0f) / 20.0f));
    }
    void process(const cell::Io& io) override
    {
        player.process(io, [this](int note, int velocity) {
            float& m = meters[static_cast<std::size_t>(Hr16b::padOf(note))];
            m = std::max(m, static_cast<float>(velocity) / 127.0f);
        });
    }
    void readMeters(float* values, int count) override
    {
        for (int p = 0; p < pads && p < count; ++p) values[p] = meters[static_cast<std::size_t>(p)];
        meters.fill(0.0f);
    }
    void paramText(int index, float value, char* to, std::size_t size) const override
    {
        const int v = static_cast<int>(std::lround(value));
        if (index == pTrim) std::snprintf(to, size, "%+.1f dB", static_cast<double>(value));
        else if (index < pTune) std::snprintf(to, size, "%.0f dB", static_cast<double>(value));
        else if (index < pPan) std::snprintf(to, size, "%+d", v);
        else if (index < pSound) std::snprintf(to, size, v < 0 ? "<%d" : v > 0 ? "%d>" : "<>", std::abs(v));   // as its display says it
        else if (index < pOut) std::snprintf(to, size, "%s", soundList[std::clamp(v, 0, sounds - 1)].name);
        else std::snprintf(to, size, "OUT %d", v);
    }

private:
    board::Player<Hr16b, hr16::Resampler> player;
    std::array<float, pads> meters{};
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Cell>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
