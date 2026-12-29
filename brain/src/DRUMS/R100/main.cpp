/// @file main.cpp
/// @brief r100: the Kawai R-100's sound board, as a cell. lemus's model of it (upstream/, AGPL-3.0) - its chips'
///        sample format, level and pan, its DAC and the filters after it - plays Kawai's own samples (rom/, not
///        in the repository): twenty-four sounds on eight voices, each voice on an INDIVIDUAL output of its own,
///        and the STEREO pair for the sounds that are sent there.
///
/// The unit's processor is left out, for the steps are Twonk's: a note starts its voice at once with what the
/// firmware would have written to the chip - its pages, its pitch, its pan, and the level it makes of LEVEL, SENS
/// and the velocity. By MIDI the unit itself is some 5 ms late.
///
/// The voices are the chip's (upstream pcm.cpp), with an envelope and a filter for a step's own settings (Hit.hpp).
#include "runtime/BoardPlayer.hpp"
#include "Describe.hpp"
#include "r100/core/analog.h"
#include "r100/core/resampler.h"

extern "C" const unsigned char r100_sound[];   // U24: 256 K words, the low byte first

namespace {

using namespace kr;

constexpr float outputGain = 5.0f;   ///< BD 1 at velocity 100 peaks at about -7 dBFS.
constexpr float pairGain = 0.5f;     ///< The STEREO pair runs hotter than the INDIVIDUALs: here a sound is as loud in the middle of it.

/// @brief The level register the firmware makes of a hit (docs/firmware.md of lemus's r100): 127 less two for each
///        step of LEVEL under 15 and what SENS makes of the velocity; near the top it is the top.
inline int levelOf(int level, int sens, int velocity)
{
    if (level <= 0) return 0;
    const int soft = 127 - std::clamp(velocity, 1, 127);
    int off = 0;
    for (int bit = 0; bit < 4; ++bit)
        if (sens & (8 >> bit)) off += soft >> bit;
    const int x = 127 - 2 * (15 - level) - off / 2;
    return x >= 0x6f ? 0x7f : std::max(x, 6);
}

class R100 {
public:
    static constexpr int outputs = channels, steps = r100::kAnalogOversample;
    enum Out { individual, stereo, both };
    struct Set {   ///< A sound's.
        int level = 12, tune = 0, pan = 8, out = individual;
    };
    std::array<Set, sounds> set;
    int sens = 12;

    R100()
    {
        analog.setRightPlugged(true);   // each side of the pair by itself
        for (std::size_t w = 0; w < decoded.size(); ++w) decoded[w] = r100::Pcm::decode(static_cast<std::uint16_t>(w));
    }
    static double rate() { return r100::Analog::kRate; }
    static int soundOf(int note)
    {
        for (int s = 0; s < sounds; ++s)
            if (soundList[s].note == note) return s;
        return -1;
    }
    bool hit(int note, int velocity, const hit::Shape& shape)
    {
        const int which = soundOf(note);
        if (which < 0) return false;
        const Set& s = set[static_cast<std::size_t>(which)];
        Voice& v = voices[static_cast<std::size_t>(which % pads)];
        v.pos = static_cast<std::uint32_t>(soundList[which].first) << 22;
        v.end = static_cast<std::uint32_t>(soundList[which].end) << 22;
        v.step = static_cast<std::uint32_t>(std::lround(4096.0 * std::exp2((s.tune + static_cast<double>(shape.pitch)) / 12.0)));
        v.gain = (32768 * levelOf(s.level, sens, velocity) + 63) / 127;
        v.left = static_cast<std::int32_t>((static_cast<std::int64_t>(v.gain) * pans.panL[static_cast<std::size_t>(s.pan)]) >> 15);
        v.right = static_cast<std::int32_t>((static_cast<std::int64_t>(v.gain) * pans.panR[static_cast<std::size_t>(s.pan)]) >> 15);
        v.out = s.out;
        v.active = true;
        v.shape.start(shape, static_cast<float>(r100::kFrameRate));
        return true;
    }
    void frame(float to[steps][outputs])
    {
        std::int32_t codes[r100::Pcm::kOutputs] = {};
        std::int64_t l = 0, r = 0;
        for (int n = 0; n < pads; ++n) {
            Voice& v = voices[static_cast<std::size_t>(n)];
            if (!v.active) continue;
            const std::uint32_t at = (v.pos >> 12) & 0x3FFFF;
            std::int64_t x = decoded[static_cast<std::size_t>(r100_sound[2 * at] | r100_sound[2 * at + 1] << 8) & 0xFFF];
            if (v.shape.active()) x = std::llround(std::clamp(v.shape.process(static_cast<float>(x)), -1.0e6f, 1.0e6f));
            if (v.out != stereo) codes[r100::Pcm::kInd1 + n] = code(x * v.gain);
            if (v.out != individual) {
                l += x * v.left;
                r += x * v.right;
            }
            v.pos += v.step;
            v.active = v.pos < v.end;
        }
        codes[r100::Pcm::kL] = code(l);
        codes[r100::Pcm::kR] = code(r);
        float volts[steps][r100::Analog::kMix + r100::Analog::kIndividual];
        analog.frame(codes, volts, true);
        for (int s = 0; s < steps; ++s) {
            for (int k = 0; k < pads; ++k) to[s][k] = volts[s][r100::Analog::kMix + k] * 0.1f;   // 10 V is full scale
            to[s][pads] = volts[s][0] * 0.1f * pairGain;
            to[s][pads + 1] = volts[s][1] * 0.1f * pairGain;
        }
    }
    bool busy() const
    {
        return std::any_of(voices.begin(), voices.end(), [](const Voice& v) { return v.active; });
    }
    bool settled() const { return analog.steady(1e-6); }
    void rest()
    {
        voices = {};
        analog.reset();
    }

private:
    struct Voice {
        bool active = false;
        std::uint32_t pos = 0, end = 0, step = 4096;   ///< Words, the last twelve bits a fraction.
        std::int32_t gain = 0, left = 0, right = 0;    ///< In 32768ths.
        int out = individual;
        hit::Voice shape;
    };
    /// @brief The top twelve bits, as the DAC gets them: eight voices at full level just fit.
    static std::int32_t code(std::int64_t x)
    {
        return static_cast<std::int32_t>(std::clamp<std::int64_t>(x >> 23, -r100::Pcm::kFullScale, r100::Pcm::kFullScale - 1));
    }

    std::array<std::int32_t, 4096> decoded{};
    std::array<Voice, pads> voices{};
    const r100::Pcm::Params pans = r100::Pcm::defaults();
    r100::Analog analog;
};

class Cell final : public cell::Processor {
public:
    void prepare(float sampleRate) override { player.prepare(static_cast<double>(sampleRate)); }
    void reset() override { player.reset(); }
    void setParams(const float* values, int count) override
    {
        if (count < paramCount) return;
        const auto at = [&](int i, float min, float max) { return std::isfinite(values[i]) ? static_cast<int>(std::lround(std::clamp(values[i], min, max))) : 0; };
        player.unit.sens = at(pSens, 0, 15);
        for (int k = 0; k < sounds; ++k) player.unit.set[static_cast<std::size_t>(k)] = {at(pLevel + k, 0, 15), at(pTune + k, -8, 7), at(pPan + k, -7, 7) + 8, at(pOut + k, 0, 2)};
        if (std::isfinite(values[pTrim])) player.setGain(outputGain * std::pow(10.0f, std::clamp(values[pTrim], -24.0f, 12.0f) / 20.0f));
    }
    void process(const cell::Io& io) override
    {
        player.process(io, [this](int note, int velocity) {
            const int s = R100::soundOf(note);
            const std::size_t p = static_cast<std::size_t>(s % pads);
            meters[p] = std::max(meters[p], static_cast<float>(velocity) / 127.0f);
            meters[pads + p] = static_cast<float>(s / pads + 1) / 3.0f;
        });
    }
    void readMeters(float* values, int count) override
    {
        for (int m = 0; m < 2 * pads && m < count; ++m) values[m] = meters[static_cast<std::size_t>(m)];
        meters.fill(0.0f);
    }
    void paramText(int index, float value, char* to, std::size_t size) const override
    {
        const int v = static_cast<int>(std::lround(value));
        if (index == pTrim) std::snprintf(to, size, "%+.1f dB", static_cast<double>(value));
        else if (index < pTune) std::snprintf(to, size, "%d", v);
        else if (index < pPan) std::snprintf(to, size, "%+d", v);
        else if (index < pOut) std::snprintf(to, size, v < 0 ? "L%d" : v > 0 ? "R%d" : "C", std::abs(v));
        else std::snprintf(to, size, "%s", v == 0 ? "INDIV" : v == 1 ? "STEREO" : "BOTH");
    }

private:
    board::Player<R100, r100::Resampler> player;
    std::array<float, 2 * pads> meters{};
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Cell>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
