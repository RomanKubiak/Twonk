/// @file main.cpp
/// @brief ry30: the Yamaha RY30's tone generator, as a cell. lemus's model of it (upstream/, AGPL-3.0) - sixteen
///        channels with their envelopes and filters, the DAC and what is after it - plays Yamaha's own waves (rom/,
///        not in the repository): the unit's 96 preset voices on twenty-four pads, to STEREO and INDIV 1 and 2.
///
/// The unit's processor is not here, for the steps are Twonk's. What its firmware tells the tone generator for
/// each voice at each velocity was written down as the cell was built (capture/capture.cpp, Voices.hpp): a hit
/// writes the same registers, all on its own sample, and then the voice's pitch envelope as the firmware does.
/// By MIDI the unit itself is some 3 ms late.
///
/// A pad's TUNE, PAN, DECAY, FILTER and BALANCE move those registers, much as the unit's wheel does; a step's own
/// settings (Hit.hpp) go over the voice, on Tg::insert.
#include "runtime/BoardPlayer.hpp"
#include "Describe.hpp"
#include "ry30/core/analog.h"
#include "ry30/core/resampler.h"
#include "ry30/core/tg.h"

#include <vector>

extern "C" const unsigned char ry30_wave[];     // XJ293A0, then XJ294B0: two megabytes
extern "C" const unsigned char ry30_voices[];   // a ry::Table and its Bends

namespace {

using namespace ry;

constexpr float outputGain = 2.4f;   ///< The kick at velocity 100 peaks at about -9 dBFS, the toms, its loudest, at -5.
constexpr float individualGain = 0.4585f;   ///< INDIV 1 and 2 have no pan before them: as loud as in the middle of STEREO.
constexpr double levelStep = 6.0206 / 16.0;   ///< dB, of the level registers.

inline const Table& table() { return *reinterpret_cast<const Table*>(ry30_voices); }
inline const Bend* bends() { return reinterpret_cast<const Bend*>(ry30_voices + sizeof(Table)); }

class Ry30 : private ry30::Tg::Insert {
public:
    static constexpr int outputs = channels, steps = ry30::kAnalogOversample;
    enum Out { stereo, first, second };
    struct Set {   ///< A pad's.
        int voice = 0, level = 0, pan = 0, decay = 0, filter = 0, balance = 0, out = stereo;   ///< level and balance in the registers' steps, the filter in semitones
        float tune = 0.0f;
    };
    std::array<Set, pads> set;

    Ry30() : wave(ry30_wave, ry30_wave + 0x200000), chip(&wave) { chip.insert = this; }
    Ry30(const Ry30&) = delete;
    Ry30& operator=(const Ry30&) = delete;
    static double rate() { return ry30::Analog::kRate; }
    static int padOf(int note)
    {
        for (int p = 0; p < pads; ++p)
            if (padList[p].note == note) return p;
        return -1;
    }
    bool hit(int note, int velocity, const hit::Shape& shape)
    {
        const int pad = padOf(note);
        if (pad < 0) return false;
        const Set& s = set[static_cast<std::size_t>(pad)];
        const Voice& v = table().voice[s.voice];
        const Wave* const waves = v.hits[std::clamp(velocity, 1, velocities) - 1];
        // POLY off: it cuts itself; a group's voices cut each other
        int cut = 0;
        for (int c = 0; c < ry30::Tg::kChannels; ++c) {
            const Channel& on = channel[static_cast<std::size_t>(c)];
            if (on.voice >= 0 && ((on.voice == s.voice && !v.poly) || (on.voice != s.voice && v.group != 0 && table().voice[on.voice].group == v.group))) cut |= 1 << c;
        }
        write(0x06, cut >> 8);
        write(0x07, cut);
        for (int c = 0; c < ry30::Tg::kChannels; ++c)
            if (cut >> c & 1) channel[static_cast<std::size_t>(c)].voice = -1;
        int keys = 0;
        ++hits;
        const float tune = std::exp2((s.tune + shape.pitch) / 12.0f);
        for (int w = 0; w < 2; ++w) {
            if (!waves[w].used) continue;
            const int c = freeChannel(keys);
            Channel& on = channel[static_cast<std::size_t>(c)];
            keys |= 1 << c;
            on.voice = s.voice;
            on.since = hits;
            on.frame = 0;
            on.next = v.firstBend;
            on.last = v.firstBend + v.bends;
            on.wave = w;
            on.pitch = static_cast<float>(waves[w].pitch[0] << 8 | waves[w].pitch[1]) * tune;
            const Wave& reference = v.hits[99][w];
            on.per = on.pitch / static_cast<float>(std::max(1, reference.pitch[0] << 8 | reference.pitch[1]));
            on.shape.start(shape, static_cast<float>(ry30::Tg::kRate));
            // which wave the firmware writes first is the voice's second: BALANCE down is that one
            const bool lone = !waves[0].used || !waves[1].used;
            set1(c, waves[w], s, lone ? 0 : w == 1 ? std::min(s.balance, 0) : -std::max(s.balance, 0), on.pitch);
        }
        write(0x02, keys >> 8);
        write(0x03, keys);
        return true;
    }
    void frame(float to[steps][outputs])
    {
        for (int c = 0; c < ry30::Tg::kChannels; ++c) bend(c);
        float out[ry30::Tg::kOutputs];
        chip.frame(out);
        analog.frame(out, to, ry30::Analog::kOutputs);
        const bool quiet = std::all_of(to[0], to[0] + outputs, [](float v) { return std::fabs(v) < 4e-5f; });
        hushed = quiet ? hushed + 1 : 0;
        for (int s = 0; s < steps; ++s) {
            to[s][2] *= individualGain;
            to[s][3] *= individualGain;
        }
    }
    bool busy() const
    {
        for (int c = 0; c < ry30::Tg::kChannels; ++c)
            if (!over(chip.channel(c))) return true;
        return hushed < 960;
    }
    bool settled() const { return hushed >= 960; }
    void rest()
    {
        chip.reset();
        analog.reset();
        channel = {};
        hits = 0;
        hushed = 0;
    }

private:
    struct Channel {
        int voice = -1;                 ///< Whose, -1: nobody's, or one that was cut.
        std::uint32_t since = 0;        ///< Which hit's.
        std::uint32_t frame = 0, next = 0, last = 0;   ///< Of its pitch envelope.
        int wave = 0;
        float pitch = 0.0f, per = 0.0f;   ///< Its pitch register; and per one at velocity 100, untuned.
        hit::Voice shape;
    };
    void write(int reg, int value) { chip.write(static_cast<std::uint8_t>(reg), static_cast<std::uint8_t>(value)); }
    void pitch(int c, float to)
    {
        const int p = std::clamp(static_cast<int>(std::lround(to)), 1, 0xffff);
        select(c);
        write(0x10, p >> 8);
        write(0x11, p);
    }
    void select(int c)
    {
        write(0x0e, 1 << c >> 8);
        write(0x0f, 1 << c);
    }
    /// @brief Whether a channel has played its wave: one-shots end going round in some words of nothing, or of a
    ///        constant (133 at most; the synth waves' own loops are 256 and more).
    static bool over(const ry30::Tg::Channel& c)
    {
        return c.egPhase == 0 || !c.playing || c.parked || (!c.reverse && c.loopEnd - c.loopStart < 200 && c.pos >= c.loopStart);
    }
    /// @brief One that is silent, or else the one that has played longest.
    int freeChannel(int taken) const
    {
        int best = -1;
        for (int c = 0; c < ry30::Tg::kChannels; ++c) {
            if (taken >> c & 1) continue;
            const ry30::Tg::Channel& now = chip.channel(c);
            if (over(now)) return c;
            if (best < 0 || channel[static_cast<std::size_t>(c)].since < channel[static_cast<std::size_t>(best)].since) best = c;
        }
        return best;
    }
    void set1(int c, const Wave& w, const Set& s, int down, float at)
    {
        pitch(c, at);
        for (int i = 0; i < 12; ++i) write(0x12 + i, w.wave[i]);
        write(0x20, w.page);
        for (int k = 0; k < 4; ++k) {
            write(0x21, k);
            write(0x22, w.mode[k]);
            write(0x23, w.control[k]);
        }
        const auto code = [&](int high, int low) { return std::clamp((high << 8 | low) + s.filter * 512 / 12, 0, 0x1fff); };   // 512 an octave
        const int cutoff = s.filter == 0 ? w.cutoff[0] << 8 | w.cutoff[1] : code(w.cutoff[0], w.cutoff[1]);
        const int target = s.filter == 0 ? w.target[0] << 8 | w.target[1] : code(w.target[0], w.target[1]);
        write(0x2a, cutoff >> 8);
        write(0x2b, cutoff);
        write(0x2c, target >> 8);
        write(0x2d, target);
        write(0x2f, w.rate);
        for (int i = 0; i < 8; ++i) write(0x30 + i, w.eg[i]);
        if (s.decay != 0) write(0x33, std::clamp((w.eg[3] & 0x3f) - s.decay, w.eg[3] & 0x3f ? 1 : 0, 63));   // 0 holds: only a voice that does may
        const bool on = s.out == stereo;
        write(0x38, 0xff);
        write(0x39, std::clamp(w.level[1] + s.level + down, 0, 255));
        int left = on ? w.level[2] : 0, right = on ? w.level[3] : 0;
        if (on && s.pan != 0) {   // the two sides are a sum that stays: its parts moved, and back to the registers
            const auto side = [](int r) { return r == 0 ? 0.0 : std::exp2((r - 255) / 16.0); };
            const auto reg = [](double x) { return x < 1.0 / 60000.0 ? 0 : std::clamp(255 + static_cast<int>(std::lround(16.0 * std::log2(x))), 1, 255); };
            const double l = side(left), sum = l + side(right), to = std::clamp((sum - l) / sum + s.pan / 30.0, 0.0, 1.0);
            left = reg(sum * (1.0 - to));
            right = reg(sum * to);
        }
        write(0x3a, left);
        write(0x3b, right);
        const int assign = s.out == first ? 0x20 : s.out == second ? 0x02 : 0;
        write(0x3c, assign);
        write(0x3d, assign);
    }
    void bend(int c)
    {
        Channel& on = channel[static_cast<std::size_t>(c)];
        if (on.voice < 0 || on.next >= on.last) return;
        for (; on.next < on.last && bends()[on.next].frame <= on.frame; ++on.next)
            if (const int p = bends()[on.next].pitch[on.wave]; p > 0) pitch(c, static_cast<float>(p) * on.per);
        ++on.frame;
    }
    float run(int c, float v) override
    {
        hit::Voice& shape = channel[static_cast<std::size_t>(c)].shape;
        return shape.active() ? shape.process(v) : v;
    }

    std::vector<std::uint8_t> wave;
    ry30::Tg chip;
    ry30::Analog analog;
    std::array<Channel, ry30::Tg::kChannels> channel{};
    std::uint32_t hits = 0;
    int hushed = 0;   ///< Frames in a row under -90 dB, at every output.
};

class Cell final : public cell::Processor {
public:
    void prepare(float sampleRate) override { player.prepare(static_cast<double>(sampleRate)); }
    void reset() override { player.reset(); }
    void setParams(const float* values, int count) override
    {
        if (count < paramCount) return;
        const auto at = [&](int i, float min, float max, float per = 1.0f) { return std::isfinite(values[i]) ? static_cast<int>(std::lround(std::clamp(values[i], min, max) * per)) : 0; };
        constexpr float perDb = static_cast<float>(1.0 / levelStep);
        for (int p = 0; p < pads; ++p)
            player.unit.set[static_cast<std::size_t>(p)] = {at(pVoice + p, 0, voices - 1), at(pLevel + p, -30, 0, perDb), at(pPan + p, -15, 15), at(pDecay + p, -32, 32),
                                                            at(pFilter + p, -72, 24), at(pBalance + p, -24, 24, perDb), at(pOut + p, 0, 2), static_cast<float>(at(pTune + p, -24, 24))};
        if (std::isfinite(values[pTrim])) player.setGain(outputGain * std::pow(10.0f, std::clamp(values[pTrim], -24.0f, 12.0f) / 20.0f));
    }
    void process(const cell::Io& io) override
    {
        player.process(io, [this](int note, int velocity) {
            const int p = Ry30::padOf(note);
            float& m = meters[static_cast<std::size_t>(p % bankPads)];
            m = std::max(m, (static_cast<float>(velocity) / 127.0f + static_cast<float>(p / bankPads)) * 0.5f);
        });
    }
    void readMeters(float* values, int count) override
    {
        for (int c = 0; c < bankPads && c < count; ++c) values[c] = meters[static_cast<std::size_t>(c)];
        meters.fill(0.0f);
    }
    void paramText(int index, float value, char* to, std::size_t size) const override
    {
        const int v = static_cast<int>(std::lround(value));
        if (index == pTrim) std::snprintf(to, size, "%+.1f dB", static_cast<double>(value));
        else if (index < pLevel) {
            const char* name = table().voice[std::clamp(v, 0, voices - 1)].name;
            int long_ = 8;
            while (long_ > 0 && name[long_ - 1] == ' ') --long_;
            std::snprintf(to, size, "%.*s", long_, name);
        } else if (index < pTune) std::snprintf(to, size, "%.0f dB", static_cast<double>(value));
        else if (index < pPan || index >= pDecay) {
            if (index >= pOut) std::snprintf(to, size, "%s", v == 0 ? "STEREO" : v == 1 ? "INDIV 1" : "INDIV 2");
            else if (index >= pBalance) std::snprintf(to, size, v < 0 ? "W2 +%d" : v > 0 ? "W1 +%d" : "=", std::abs(v));
            else std::snprintf(to, size, "%+d", v);
        } else std::snprintf(to, size, v < 0 ? "L%d" : v > 0 ? "R%d" : "C", std::abs(v));
    }

private:
    board::Player<Ry30, ry30::Resampler> player;
    std::array<float, bankPads> meters{};
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Cell>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
