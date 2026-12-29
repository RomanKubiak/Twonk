/// @file main.cpp
/// @brief pro600: six voices of the Pro-One's board (p1::Board, the ACID page's) laid out as Sequential's six-voice
///        Prophet-600: POLY-MOD and LFO-MOD, one MIXER knob, UNISON, the chord, the arpeggiator.
///        See scripture/brain/cells/pro600.md.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>

#include "runtime/Asleep.hpp"
#include "runtime/Cell.hpp"
#include "Describe.hpp"
#include "Player.hpp"
#include "Voices.hpp"

namespace {

using namespace p6;

class Pro600Cell final : public cell::Processor {
public:
    Pro600Cell()
    {
        cell::Descriptor d{};
        describe(d);
        for (int i = 0; i < valueCount; ++i) v[i] = d.params[i].def;
        std::copy(std::begin(v), std::end(v), std::begin(base));
        settle();
    }
    void prepare(float sampleRate) override
    {
        if (sampleRate > 0.0f) rate = sampleRate;
        player.allOff();
        voices.prepare(rate);
        still = 0.0f, resting = false, sounding = -1;
    }
    void reset() override
    {
        player.allOff();
        voices.reset();
        still = 0.0f, resting = false, sounding = -1;
    }
    void setBase(const float* values, int count) override
    {
        if (count < valueCount) return;
        std::copy_n(values, valueCount, base);
        based = true;
    }
    void setParams(const float* values, int count) override
    {
        for (int i = 0; i < count && i < valueCount; ++i)
            if (std::isfinite(values[i])) v[i] = values[i];
        if (!based) std::copy(std::begin(v), std::end(v), std::begin(base));
        based = false;
        if (const int now = whole(vChannel); now != channel) {   // the ends of what is held would be another's
            if (channel >= 0) player.allOff();
            channel = now;
        }
        settle();
    }
    void process(const cell::Io& io) override
    {
        const unsigned int n = std::min(io.frames, static_cast<unsigned int>(cell::maxFrames));
        hit();
        const auto starts = [&](const cell::MidiEvent& e) { return cell::Asleep::plays(e) && mine(e); };
        if (resting && player.resting() && !std::any_of(io.midi, io.midi + io.midiCount, starts)) {
            for (unsigned int i = 0; i < io.midiCount; ++i)
                if (mine(io.midi[i])) forward(io.midi[i]);   // the wheels and the pedal: they cost nothing
            for (std::size_t c = 0; c < 2; ++c) std::fill_n(io.out[c], n, 0.0f);
            return;
        }
        resting = false;
        const cell::Transport& t = io.transport;
        const bool running = (t.flags & cell::transportRunning) != 0;
        unsigned int at = 0;
        for (unsigned int e = 0; e <= io.midiCount; ++e) {
            const unsigned int to = e < io.midiCount ? std::clamp(io.midi[e].frame, at, n) : n;
            while (at < to) {
                const unsigned int part = whole(vArp) != Player::arpOff ? std::min(to - at, 16u) : to - at;   // its steps to a third of a millisecond
                player.clock(t.beat + t.beatsPerFrame * at, running);
                voices.run(sound, io.out[0] + at, io.out[1] + at, static_cast<int>(part));
                at += part;
            }
            if (e < io.midiCount && mine(io.midi[e])) forward(io.midi[e]);
        }
        for (unsigned int i = 0; i < n; ++i) m[mOut] = std::max({m[mOut], std::fabs(io.out[0][i]), std::fabs(io.out[1][i])});
        still = voices.silent() && player.resting() ? still + static_cast<float>(n) / rate : 0.0f;
        if (still > 0.2f) resting = true;
    }
    void readMeters(float* to, int count) override
    {
        if (count < meterCount) return;
        m[mLfo] = voices.lfo();
        for (int i = 0; i < Voices::count; ++i) {
            m[static_cast<std::size_t>(mNote + i)] = static_cast<float>(player.noteOf(i) + 1) / 128.0f;
            m[static_cast<std::size_t>(mEnv + i)] = std::min(1.0f, voices.envelope(i));
        }
        m[mHeat] = std::min(1.0f, 1.5f * m[mOut]);
        std::copy(m.begin(), m.end(), to);
        m.fill(0.0f);
    }
    void paramText(int index, float value, char* to, std::size_t size) const override
    {
        const double x = static_cast<double>(value);
        const auto say = [&](const char* format, auto... a) { std::snprintf(to, size, format, a...); };
        const auto hertz = [&](double hz) { hz < 10.0 ? say("%.2f HZ", hz) : hz < 1000.0 ? say("%.0f HZ", hz) : say("%.1f KHZ", hz / 1000.0); };
        const auto seconds = [&](double s) { s < 0.01 ? say("%.1f MS", s * 1000.0) : s < 1.0 ? say("%.0f MS", s * 1000.0) : say("%.1f S", s); };
        switch (index) {
        case vCutoff: return hertz(static_cast<double>(cutoffHz(value)));
        case vLfoRate: return hertz(static_cast<double>(p1::Board::lfoHz(value)));
        case vEnvAmount: return say("%.1f OCT", 5.0 * static_cast<double>(p1::Board::envOctavesPerVolt(value)));
        case vFa: case vAa: return seconds(1.47 * static_cast<double>(p1::Board::attackSeconds(value)));   // to its top
        case vFr: case vAr: return seconds(3.0 * static_cast<double>(p1::Board::attackSeconds(value)));    // all but gone
        case vFd: case vAd: return seconds(3.0 * static_cast<double>(p1::Board::decaySeconds(value)));
        case vFreqA: case vFreqB: return say(std::lround(x) ? "%+ld" : "%ld", std::lround(x));
        case vFineB: case vTune: return say("%+.0f CENT", x);
        case vVolume: return say("%+.1f DB", x);
        case vMix: return x < 0.005 ? say("ALL A") : x > 0.995 ? say("ALL B") : std::fabs(x - 0.5) < 0.005 ? say("BOTH") : x < 0.5 ? say("A + %.0f%% B", 200.0 * x) : say("B + %.0f%% A", 200.0 - 200.0 * x);
        case vGlide: return x <= 0.0 ? say("OFF") : seconds(1.0 / static_cast<double>(p1::Board::glideVoltsPerSecond(value)));   // an octave
        case vBendRange: case vNote: case vVelocity: return say("%.0f", x);
        case vChannel: return value < 0.5f ? say("ALL") : say("%.0f", x);
        default:
            if (index >= vChord && index < vChord + 5) return std::lround(x) ? say("%+ld", std::lround(x)) : say("-");
            if (index < lateFirst) return say("%.1f", 10.0 * x);   // as on the dial
            cell::Processor::paramText(index, value, to, size);
        }
    }
    Voices voices;
    Player player{voices};

private:
    int whole(int i) const { return static_cast<int>(std::lround(v[i])); }
    bool on(int i) const { return v[i] > 0.5f; }
    /// @brief A value in semitones: whole ones as it is turned, anything as the core moves it.
    float semis(int i) const { return std::round(base[i]) + v[i] - base[i]; }
    void settle()
    {
        Sound& s = sound;
        s.polyEnv = v[vPolyEnv], s.polyB = v[vPolyB], s.polyFreq = on(vPolyFreq), s.polyPw = on(vPolyPw), s.polyFilter = on(vPolyFilter);
        s.lfoRate = v[vLfoRate], s.lfoAmount = v[vLfoAmount] + std::max(wheel, v[vModWheel]) * v[vWheel], s.lfoShape = whole(vLfoShape);
        s.lfoFreq = on(vLfoFreq), s.lfoPw = on(vLfoPw), s.lfoFilter = on(vLfoFilter);
        s.aSemis = semis(vFreqA), s.aPw = v[vPwA], s.aSaw = on(vSawA), s.aTri = on(vTriA), s.aPulse = on(vPulseA), s.aSync = on(vSync);
        s.bSemis = semis(vFreqB) + v[vFineB] / 100.0f, s.bPw = v[vPwB], s.bSaw = on(vSawB), s.bTri = on(vTriB), s.bPulse = on(vPulseB);
        s.bLow = on(vLowB), s.bKeys = !on(vFixedB);
        s.mix = v[vMix], s.noise = v[vNoise];
        s.cutoff = v[vCutoff], s.resonance = v[vReso], s.envAmount = v[vEnvAmount], s.track = 0.5f * v[vTrack];
        s.fAttack = v[vFa], s.fDecay = v[vFd], s.fSustain = v[vFs], s.fRelease = v[vFr];
        s.aAttack = v[vAa], s.aDecay = v[vAd], s.aSustain = v[vAs], s.aRelease = v[vAr];
        s.glide = v[vGlide], s.tune = v[vTune] / 1200.0f + std::clamp(bend + v[vPitchWheel], -1.0f, 1.0f) * v[vBendRange] / 12.0f;
        s.velFilter = v[vVelFilter], s.velAmp = v[vVelAmp], s.spread = v[vSpread], s.width = v[vWidth];
        s.volume = 0.25f * std::pow(10.0f, v[vVolume] / 20.0f);   // six, each flat out, are 1.5
        Player::Setting p;
        static constexpr double every[] = {1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125};
        p.mode = whole(vMode), p.arp = whole(vArp), p.octaves = whole(vArpOctaves) + 1, p.hold = on(vArpHold);
        p.every = every[std::clamp(whole(vArpRate), 0, 5)], p.detune = v[vDetune];
        for (int i = 0; i < 5; ++i) p.intervals[static_cast<std::size_t>(i)] = whole(vChord + i);
        player.set(p);
    }
    bool mine(const cell::MidiEvent& e) const { return channel <= 0 || e.addressed() || (e.bytes[0] & 0x0F) == channel - 1; }
    void forward(const cell::MidiEvent& e)
    {
        const int kind = e.bytes[0] & 0xF0, a = e.bytes[1] & 127, b = e.bytes[2] & 127;
        if (kind == 0x90 && b > 0) player.key(a, static_cast<float>(b) / 127.0f);
        else if (kind == 0x80 || kind == 0x90) player.release(a);
        else if (kind == 0xE0) bend = static_cast<float>((b << 7 | a) - 8192) / 8192.0f, settle();
        else if (kind == 0xB0 && a == 1) wheel = static_cast<float>(b) / 127.0f, settle();
        else if (kind == 0xB0 && a == 64) player.sustain(b >= 64);
        else if (kind == 0xB0 && a >= 120) player.allOff();
    }
    void hit()   // the value HIT, held as a key
    {
        const bool down = on(vHit);
        if (down == (sounding >= 0)) return;
        if (down) player.key(sounding = std::clamp(whole(vNote), 0, 127), static_cast<float>(std::clamp(whole(vVelocity), 1, 127)) / 127.0f), resting = false;
        else player.release(sounding), sounding = -1;
    }

    Sound sound;
    std::array<float, meterCount> m{};
    float rate = 48000.0f, still = 0.0f, bend = 0.0f, wheel = 0.0f;
    int sounding = -1, channel = -1;
    bool resting = false, based = false;
    float v[valueCount] = {}, base[valueCount] = {};
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Pro600Cell>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
