/// @file main.cpp
/// @brief dexed: a DX7 on the POLY page. Dexed's engine (upstream/, msfa's Apache-2.0, the rest GPL-3.0), its three ways
///        to work out an operator, its low pass and its 1056 voices; the user's own cartridges from a folder (Cards.hpp).
///        A value left at -1 is as the loaded voice has it. See scripture/brain/cells/dexed.md.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <utility>

#include "runtime/Asleep.hpp"
#include "runtime/Cell.hpp"
#include "Describe.hpp"
#include "Synth.hpp"

namespace {

using namespace dx;

constexpr float quiet = 3e-5f;   ///< -90 dBFS

class DexedCell final : public cell::Processor {
public:
    DexedCell()
    {
        cell::Descriptor d{};
        describe(d);
        for (int i = 0; i < valueCount; ++i) v[i] = d.params[i].def;
        newCards();
        fresh = false;
        settle();
    }
    ~DexedCell() override { delete list; }
    void prepare(float sampleRate) override
    {
        if (sampleRate > 0.0f) rate = sampleRate;
        synth.prepare(rate);
        gain = wantedGain();
        still = 0.0f, resting = false, sounding = -1;
    }
    void reset() override
    {
        synth.reset();
        still = 0.0f, resting = false, sounding = -1;
    }
    void setParams(const float* values, int count) override
    {
        for (int i = 0; i < count && i < valueCount; ++i)
            if (std::isfinite(values[i])) v[i] = values[i];
        if (const int now = whole(vChannel); now != channel) {   // the ends of what is held would be another's
            if (channel >= 0) synth.allOff();
            channel = now;
        }
        settle();
    }
    void process(const cell::Io& io) override
    {
        const unsigned int n = std::min(io.frames, static_cast<unsigned int>(cell::maxFrames));
        if (newCards()) settle();
        hit();
        const auto starts = [&](const cell::MidiEvent& e) { return cell::Asleep::plays(e) && mine(e); };
        if (resting && !synth.anyDown() && !std::any_of(io.midi, io.midi + io.midiCount, starts)) {
            for (unsigned int i = 0; i < io.midiCount; ++i)
                if (mine(io.midi[i])) forward(io.midi[i]);   // the wheels and the pedal: they cost nothing
            for (std::size_t c = 0; c < 2; ++c) std::fill_n(io.out[c], n, 0.0f);
            return;
        }
        resting = false;
        unsigned int at = 0;
        for (unsigned int e = 0; e <= io.midiCount; ++e) {
            const unsigned int to = e < io.midiCount ? std::clamp(io.midi[e].frame, at, n) : n;
            if (to > at) synth.run(io.out[0] + at, io.out[1] + at, static_cast<int>(to - at));
            at = to;
            if (e < io.midiCount && mine(io.midi[e])) forward(io.midi[e]);
        }
        const float target = wantedGain(), step = 1.0f / (0.01f * rate);
        float loudest = 0.0f;
        for (unsigned int i = 0; i < n; ++i) {
            gain += (target - gain) * step;
            io.out[0][i] *= gain, io.out[1][i] *= gain;
            loudest = std::max({loudest, std::fabs(io.out[0][i]), std::fabs(io.out[1][i])});
        }
        m[mOut] = std::max(m[mOut], loudest);
        trace(io, n);
        still = !synth.anyDown() && loudest < quiet ? still + static_cast<float>(n) / rate : 0.0f;
        if (still > 0.3f && synth.sounding() == 0) resting = true;
    }
    void readMeters(float* to, int count) override
    {
        if (count < meterCount) return;
        std::array<float, 6> level;
        std::array<int, 6> step;
        const int key = resting ? -1 : synth.look(level, step);
        m[mHeat] = std::min(1.0f, 1.5f * m[mOut]);
        m[mKeys] = resting ? 0.0f : static_cast<float>(synth.sounding()) / static_cast<float>(Synth::count);
        m[mNote] = static_cast<float>(key + 1) / 128.0f;
        for (std::size_t op = 0; op < 6; ++op) m[mOp + op] = resting ? 0.0f : level[op], m[mStep + op] = resting ? 1.0f : static_cast<float>(step[op]) / 4.0f;
        std::copy(m.begin(), m.end(), to);
        m.fill(0.0f);
    }
    float stands(int index, float value) const override
    {
        if (value >= 0.0f || index < voiceFirst || index >= vOn) return value;
        return static_cast<float>(loaded[order()[static_cast<std::size_t>(index - voiceFirst)]]);
    }
    bool changed() override { return std::exchange(fresh, false); }
    bool idle() override
    {
        if (newCards()) settle();
        return false;
    }
    void paramText(int index, float value, char* to, std::size_t size) const override
    {
        const double x = static_cast<double>(value);
        const auto say = [&](const char* format, auto... a) { std::snprintf(to, size, format, a...); };
        if (index >= voiceFirst && index < vOn) return voiceText(index, value, to, size);
        if (index >= vName && index < vCard) {
            const auto* card = cardAt(whole(vBank));
            return say("%s", card ? nameOf(card + (index - vName) * packedBytes + 118).c_str() : "");
        }
        if (index >= vCard && index < valueCount) {
            const auto& card = (*list)[static_cast<std::size_t>(index - vCard)];
            return say("%s", card ? card->name.c_str() : "");
        }
        if (index >= vHands && index < vChannel && (index - vHands) % 4 == 0) return say("%.0f", x);
        switch (index) {
        case vLevel: return say("%+.1f DB", x);
        case vBright: case vAttack: case vDecay: case vRelease: return std::fabs(x) < 0.005 ? say("AS IT IS") : say("%+.0f%%", 100.0 * x);
        case vCutoff: {
            if (value >= 1.0f) return say("OPEN");
            const double hz = 60.0 + (std::exp(x * std::log(20.0)) - 1.0) / 19.0 * (19000.0 - 60.0);
            return hz < 1000.0 ? say("%.0f HZ", hz) : say("%.1f KHZ", hz / 1000.0);
        }
        case vReso: case vWidth: case vModWheel: return say("%.0f%%", 100.0 * x);
        case vDetune: return say("%.1f CENT", 50.0 * x * x);
        case vPitchWheel: return say("%+.0f%%", 100.0 * x);
        case vGlide: return whole(value) == 0 ? say("OFF") : say("%.0f", x);
        case vBank: return say("%s", cardName(whole(value)).c_str());
        case vProgram: {
            const auto* card = cardAt(whole(value) / cardVoices);
            return say("%s", card ? nameOf(card + whole(value) % cardVoices * packedBytes + 118).c_str() : "NOT HERE");
        }
        case vTune: return say("%+.0f CENT", x);
        case vBendRange: return say("%.0f SEMI", x);
        case vChannel: return whole(value) == 0 ? say("ALL") : say("%.0f", x);
        case vNote: return say("%s", keyName(whole(value)).c_str());
        case vVoices: case vVelocity: return say("%.0f", x);
        default: cell::Processor::paramText(index, value, to, size);
        }
    }

    /// @brief The voice as it sounds: the program's, with what was turned, and what is for all operators together.
    Voice voice() const
    {
        Voice p = loaded;
        for (int i = 0; i < voiceValues; ++i)
            if (const float set = v[voiceFirst + i]; set > -0.5f) {
                const int byte = order()[static_cast<std::size_t>(i)];
                p[static_cast<std::size_t>(byte)] = static_cast<std::uint8_t>(std::clamp(whole(set), 0, mostOf(byte)));
            }
        const int algorithm = p[commonAt + cAlgorithm];
        p[switchesAt] = 0;
        for (int op = 0; op < 6; ++op) {
            std::uint8_t* o = p.data() + opAt(op);
            const auto move = [&](int field, float by) { o[field] = static_cast<std::uint8_t>(std::clamp(whole(static_cast<float>(o[field]) + by), 0, 99)); };
            if (!Routes::heard(algorithm, 5 - op) && o[fLevel] > 0) move(fLevel, 40.0f * v[vBright]);
            move(fR1, -70.0f * v[vAttack]);
            move(fR2, -50.0f * v[vDecay]), move(fR3, -50.0f * v[vDecay]);
            move(fR4, -50.0f * v[vRelease]);
            if (v[vOn + op] > 0.5f) p[switchesAt] = static_cast<std::uint8_t>(p[switchesAt] | 1 << (5 - op));
        }
        return p;
    }
    bool rests() const { return resting; }
    const std::uint8_t* cardAt(int card) const
    {
        if (card < ownCards) return dexed_voices + std::max(card, 0) * cardBytes;
        if (card >= cards) return nullptr;
        const auto& own = (*list)[static_cast<std::size_t>(card - ownCards)];
        return own ? own->voices.data() : nullptr;
    }
    Synth synth;

private:
    static int whole(float x) { return static_cast<int>(std::lround(x)); }
    int whole(int i) const { return whole(v[i]); }
    float wantedGain() const { return 0.7f * std::pow(10.0f, v[vLevel] / 20.0f); }
    std::string cardName(int card) const
    {
        if (card == 0) return "DEXED";
        if (card < ownCards) return "SYNPREZ " + std::to_string(card);
        if (card >= cards) return "";
        const auto& own = (*list)[static_cast<std::size_t>(card - ownCards)];
        return own ? own->name : "NOT HERE";
    }
    void voiceText(int index, float value, char* to, std::size_t size) const
    {
        const auto say = [&](const char* format, auto... a) { std::snprintf(to, size, format, a...); };
        const int byte = order()[static_cast<std::size_t>(index - voiceFirst)], x = whole(stands(index, value));
        if (byte < commonAt) {
            const int op = byte / 21 * 21;
            const auto other = [&](int field) {   // the same operator's
                const int at = place()[static_cast<std::size_t>(op + field)];
                return whole(stands(at, v[at]));
            };
            static constexpr const char* curves[] = {"DOWN, LINE", "DOWN, CURVE", "UP, CURVE", "UP, LINE"};
            switch (byte % 21) {
            case fBreak: return say("%s", keyName(x + 21).c_str());
            case fLeftCurve: case fRightCurve: return say("%s", curves[std::min(x, 3)]);
            case fDetune: return say(x == 7 ? "0" : "%+d", x - 7);
            case fFixed: return say(x ? "FIXED" : "RATIO");
            case fCoarse: case fFine: {
                const int coarse = byte % 21 == fCoarse ? x : other(fCoarse), fine = byte % 21 == fFine ? x : other(fFine);
                if (other(fFixed)) {
                    const double hz = std::pow(10.0, coarse % 4 + fine / 100.0);
                    return hz < 100.0 ? say("%.2f HZ", hz) : say("%.0f HZ", hz);
                }
                return say("X %.2f", (coarse == 0 ? 0.5 : coarse) * (1.0 + fine / 100.0));
            }
            default: return say("%d", x);
            }
        }
        static constexpr const char* waves[] = {"TRIANGLE", "SAW DOWN", "SAW UP", "SQUARE", "SINE", "RANDOM"};
        switch (byte - commonAt) {
        case cPl1: case cPl2: case cPl3: case cPl4: return say(x == 50 ? "0" : "%+d", x - 50);
        case cAlgorithm: return say("%d", x + 1);
        case cKeySync: case cLfoSync: return say(x ? "ON" : "OFF");
        case cWave: return say("%s", waves[std::min(x, 5)]);
        case cTranspose: return say(x == 24 ? "0" : "%+d", x - 24);
        default: return say("%d", x);
        }
    }
    /// @brief Where each byte of the voice is among the values.
    static const std::array<int, nameAt>& place()
    {
        static const std::array<int, nameAt> at = [] {
            std::array<int, nameAt> p{};
            for (int i = 0; i < voiceValues; ++i) p[order()[static_cast<std::size_t>(i)]] = voiceFirst + i;
            return p;
        }();
        return at;
    }
    /// @brief Takes the shelf's new list, if there is one.
    bool newCards()
    {
        CardList* next = librarian.take();
        if (!next) return false;
        if (list) librarian.giveBack(list);
        list = next;
        fresh = true;
        return true;
    }
    void settle()
    {
        const int program = std::clamp(whole(vProgram), 0, programs - 1);
        const auto* card = cardAt(program / cardVoices);
        const Voice was = loaded;
        loaded = card ? unpack(card, program % cardVoices) : plain();
        synth.setPatch(voice(), loaded != was);
        Setting s;
        s.engine = whole(vEngine), s.voices = whole(vVoices), s.unison = whole(vUnison) + 1, s.mono = whole(vMode) == 1;
        s.detune = v[vDetune], s.width = v[vWidth], s.cutoff = std::clamp(v[vCutoff], 0.0f, 1.0f), s.reso = std::clamp(v[vReso], 0.0f, 1.0f);
        s.glide = std::clamp(whole(vGlide), 0, 99), s.steps = whole(vSteps) == 1;
        s.bend = (std::clamp(bend + v[vPitchWheel], -1.0f, 1.0f) * std::round(v[vBendRange]) + v[vTune] / 100.0f) / 12.0f;
        const auto hand = [&](int i) {
            const int at = vHands + 4 * i;
            FmMod f;
            f.range = whole(at), f.pitch = whole(at + 1) == 1, f.amp = whole(at + 2) == 1, f.eg = whole(at + 3) == 1;
            return f;
        };
        s.wheel = hand(0), s.touch = hand(1), s.breath = hand(2), s.foot = hand(3);
        s.wheelAt = std::max(wheel, whole(127.0f * v[vModWheel])), s.touchAt = touch, s.breathAt = breath, s.footAt = foot;
        synth.set(s);
    }
    bool mine(const cell::MidiEvent& e) const { return channel <= 0 || e.addressed() || (e.bytes[0] & 0x0F) == channel - 1; }
    void forward(const cell::MidiEvent& e)
    {
        const int kind = e.bytes[0] & 0xF0, a = e.bytes[1] & 127, b = e.bytes[2] & 127;
        if (kind == 0x90 && b > 0) synth.key(a, b);
        else if (kind == 0x80 || kind == 0x90) synth.release(a);
        else if (kind == 0xE0) bend = static_cast<float>((b << 7 | a) - 8192) / 8192.0f, settle();
        else if (kind == 0xD0) touch = a, settle();
        else if (kind == 0xB0 && a == 1) wheel = b, settle();
        else if (kind == 0xB0 && a == 2) breath = b, settle();
        else if (kind == 0xB0 && a == 4) foot = b, settle();
        else if (kind == 0xB0 && a == 64) synth.sustain(b >= 64);
        else if (kind == 0xB0 && a >= 120) synth.allOff();
    }
    void hit()   // the value HIT, held as a key
    {
        const bool down = v[vHit] > 0.5f;
        if (down == (sounding >= 0)) return;
        if (down) synth.key(sounding = std::clamp(whole(vNote), 0, 127), std::clamp(whole(vVelocity), 1, 127)), resting = false;
        else synth.release(sounding), sounding = -1;
    }
    /// @brief The sound as the panel draws it: from where it rises through nothing, some 21 ms.
    void trace(const cell::Io& io, unsigned int n)
    {
        for (unsigned int i = 0; i < n; ++i) {
            const float x = 0.5f * (io.out[0][i] + io.out[1][i]);
            ++since;
            if (drawn < 0 && ((before <= 0.0f && x > 0.0f && since > 1600) || since > 3200)) drawn = 0, since = 0;
            before = x;
            if (drawn < 0) continue;
            if (since % 4 == 0) line[static_cast<std::size_t>(drawn++)] = x;
            if (drawn == static_cast<int>(line.size())) {
                if (io.traces) io.traces[0].write(line.data(), drawn);
                drawn = -1;
            }
        }
    }

    Librarian librarian;
    CardList* list = nullptr;
    Voice loaded = plain();
    std::array<float, meterCount> m{};
    std::array<float, 256> line{};
    float rate = 48000.0f, still = 0.0f, bend = 0.0f, gain = 0.0f, before = 0.0f;
    int wheel = 0, touch = 0, breath = 0, foot = 0, sounding = -1, channel = -1, drawn = -1, since = 0;
    bool resting = false, fresh = false;
    float v[valueCount] = {};
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<DexedCell>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
