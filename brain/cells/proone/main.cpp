/// @file main.cpp
/// @brief proone: the Sequential Circuits Pro-One's board (ProOneBoard.hpp, a circuit simulation
///        after the Technical Manual's schematics) as a cell. It is an instrument in an insert
///        slot: MIDI plays it, and what the slot carries is its AUDIO IN jack.
///
/// - Notes are its keyboard (as the 8021 reads it: NORMAL the lowest key and one trigger, RETRIG
///   the newest and a trigger each; the DAC's 64 notes, others brought in by octaves). MIDI 69
///   is A-440 with OSC A's OCTAVE at 1, as paragraph 5-2 tunes it.
/// - The pitch bend is the PITCH wheel (deadband and all), CC 1 the MOD wheel, on top of the
///   WHEEL value (which the MOD page can move).
/// - AUDIO IN is off (EXT INPUT OFF) until asked for: the slot's pair summed to mono, 1.0 as one
///   volt at the jack, into the board's microphone preamp - so NOISE/EXT wants to be low for a
///   line-level track. With it on, the knob no longer brings in noise, as with a plug in J7.
/// - The output is mono, on both channels.
///
/// Knobs are 0..1 and read as the panel's dial, 0 to 10. MIDI events land where they fall in the
/// block (the block is run in pieces between them).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>

#include "Cell.hpp"
#include "ProOneBoard.hpp"

namespace {

// the values, in this order: new ones go at the end (the MOD page keeps a value's index)
enum Value {
    vModEnv, vRouteEnv, vModOscB, vRouteOscB, vModLfo, vRouteLfo,
    vDestAFreq, vDestAPw, vDestBFreq, vDestBPw, vDestFilter,
    vAFreq, vAOctave, vASaw, vAPulse, vAPw, vASync,
    vBFreq, vBOctave, vBSaw, vBTri, vBPulse, vBPw, vBLoFreq, vBKybd,
    vLfoFreq, vLfoSaw, vLfoTri, vLfoPulse,
    vArp, vRetrig, vRepeat, vDrone,
    vMixA, vMixB, vMixNoise, vExt,
    vGlide, vGlideAuto,
    vCutoff, vResonance, vFilterEnv, vFilterKybd, vFAttack, vFDecay, vFSustain, vFRelease,
    vAAttack, vADecay, vASustain, vARelease,
    vMasterTune, vVolume, vWheel, vChannel,
    valueCount
};
enum MeterId { mOut, mGate, mIn, meterCount };
constexpr float headroom = 0.7f;   ///< The VCA flat out (12 V on the board) lands 3 dB under full scale: the filter on the way down overshoots a clipped edge.

int option(float v, int count) { return std::clamp(static_cast<int>(std::lround(v)), 0, count - 1); }
bool on(float v) { return v >= 0.5f; }

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "proone");
    d.instances = 1;
    cell::setCategory(d, "synth");
    cell::setAudio(d, 2, 2, 1, 1);
    cell::setMidi(d, cell::midiNote | cell::midiControl | cell::midiPitchBend, 0);
    const p1::Panel def;
    const auto knob = [&](const char* id, const char* label, const char* group, float value) {
        cell::addParam(d, id, label, group, 0.0f, 1.0f, value);
    };
    const auto sw = [&](const char* id, const char* label, const char* group, bool value) {
        cell::addOption(d, id, label, group, {}, value ? 1 : 0, cell::toggle);
    };
    const auto route = [&](const char* id, const char* label, int value) {
        cell::addOption(d, id, label, "MODULATION", {"WHEEL", "DIRECT"}, value, cell::toggle);
    };
    const auto dest = [&](const char* id, const char* label, int value) {
        cell::addOption(d, id, label, "MODULATION", {"WHEEL", "OFF", "DIRECT"}, value, cell::toggle);
    };
    knob("mod.env", "FILT ENV", "MODULATION", def.modEnv);
    route("mod.env.route", "ENV ROUTE", def.routeEnv);
    knob("mod.oscb", "OSC B", "MODULATION", def.modOscB);
    route("mod.oscb.route", "OSC B ROUTE", def.routeOscB);
    knob("mod.lfo", "LFO", "MODULATION", def.modLfo);
    route("mod.lfo.route", "LFO ROUTE", def.routeLfo);
    dest("to.a.freq", "OSC A FREQ", def.destAFreq);
    dest("to.a.pw", "OSC A PW", def.destAPw);
    dest("to.b.freq", "OSC B FREQ", def.destBFreq);
    dest("to.b.pw", "OSC B PW", def.destBPw);
    dest("to.filter", "FILTER", def.destFilter);

    knob("a.freq", "FREQUENCY", "OSCILLATOR A", def.aFreq);
    cell::addOption(d, "a.octave", "OCTAVE", "OSCILLATOR A", {"0", "1", "2", "3"}, def.aOctave, cell::radio);
    sw("a.saw", "SAWTOOTH", "OSCILLATOR A", def.aSaw);
    sw("a.pulse", "PULSE", "OSCILLATOR A", def.aPulse);
    knob("a.pw", "PULSE WIDTH", "OSCILLATOR A", def.aPw);
    sw("a.sync", "SYNC", "OSCILLATOR A", def.aSync);

    knob("b.freq", "FREQUENCY", "OSCILLATOR B", def.bFreq);
    cell::addOption(d, "b.octave", "OCTAVE", "OSCILLATOR B", {"0", "1", "2", "3"}, def.bOctave, cell::radio);
    sw("b.saw", "SAWTOOTH", "OSCILLATOR B", def.bSaw);
    sw("b.tri", "TRIANGLE", "OSCILLATOR B", def.bTri);
    sw("b.pulse", "PULSE", "OSCILLATOR B", def.bPulse);
    knob("b.pw", "PULSE WIDTH", "OSCILLATOR B", def.bPw);
    cell::addOption(d, "b.lofreq", "RANGE", "OSCILLATOR B", {"NORMAL", "LO FREQ"}, def.bLoFreq ? 1 : 0, cell::toggle);
    sw("b.kybd", "KYBD", "OSCILLATOR B", def.bKybd);

    knob("lfo.freq", "FREQUENCY", "LFO/CLOCK", def.lfoFreq);
    sw("lfo.saw", "SAWTOOTH", "LFO/CLOCK", def.lfoSaw);
    sw("lfo.tri", "TRIANGLE", "LFO/CLOCK", def.lfoTri);
    sw("lfo.pulse", "SQUARE", "LFO/CLOCK", def.lfoPulse);

    cell::addOption(d, "arp", "ARPEGGIATE", "MODE", {"OFF", "UP", "UP/DOWN"}, def.arp, cell::toggle);
    cell::addOption(d, "retrig", "KEYS", "MODE", {"NORMAL", "RETRIG"}, def.retrig ? 1 : 0, cell::toggle);
    cell::addOption(d, "repeat", "GATE", "MODE", {"NORMAL", "REPEAT"}, def.repeat ? 1 : 0, cell::toggle);
    sw("drone", "DRONE", "MODE", def.drone);

    knob("mix.a", "OSC A", "MIXER", def.mixA);
    knob("mix.b", "OSC B", "MIXER", def.mixB);
    knob("mix.noise", "NOISE/EXT", "MIXER", def.mixNoise);
    sw("ext", "EXT INPUT", "MIXER", def.ext);

    knob("glide", "RATE", "GLIDE", def.glide);
    cell::addOption(d, "glide.auto", "GLIDE", "GLIDE", {"NORMAL", "AUTO"}, def.glideAuto ? 1 : 0, cell::toggle);

    knob("cutoff", "CUTOFF", "FILTER", def.cutoff);
    knob("resonance", "RESONANCE", "FILTER", def.resonance);
    knob("filter.env", "ENV AMOUNT", "FILTER", def.filterEnv);
    knob("filter.kybd", "KYBD AMOUNT", "FILTER", def.filterKybd);
    knob("f.attack", "ATTACK", "FILTER", def.fAttack);
    knob("f.decay", "DECAY", "FILTER", def.fDecay);
    knob("f.sustain", "SUSTAIN", "FILTER", def.fSustain);
    knob("f.release", "RELEASE", "FILTER", def.fRelease);

    knob("a.attack", "ATTACK", "AMPLIFIER", def.aAttack);
    knob("a.decay", "DECAY", "AMPLIFIER", def.aDecay);
    knob("a.sustain", "SUSTAIN", "AMPLIFIER", def.aSustain);
    knob("a.release", "RELEASE", "AMPLIFIER", def.aRelease);

    knob("tune", "MASTER TUNE", "OUTPUT", def.masterTune);
    knob("volume", "VOLUME", "OUTPUT", def.volume);
    knob("wheel", "MOD WHEEL", "OUTPUT", def.modWheel);
    cell::addParam(d, "channel", "MIDI CH", "OUTPUT", 0.0f, 16.0f, 0.0f);   // 0: any

    cell::addMeter(d, "out", cell::level);
    cell::addMeter(d, "gate", cell::level);
    cell::addMeter(d, "in", cell::level);
}

class Unit final : public cell::Processor {
public:
    Unit()
    {
        // the descriptor's defaults, until the core sends its own
        cell::Descriptor d{};
        describe(d);
        for (int i = 0; i < valueCount; ++i) {
            v[i] = d.params[i].def;
            dial[i] = d.params[i].kind == cell::real;
        }
    }
    void prepare(float sampleRate) override
    {
        fs = sampleRate > 0.0f ? sampleRate : 48000.0f;
        board.prepare(fs);
        bend = wheel = 0.0f;
    }
    void reset() override { prepare(fs); }
    void setParams(const float* values, int count) override
    {
        for (int i = 0; i < count && i < valueCount; ++i) v[i] = values[i];
    }
    void process(const cell::Io& io) override
    {
        float inPeak = 0.0f, outPeak = 0.0f;
        const bool ext = on(v[vExt]);
        for (unsigned int i = 0; i < io.frames && i < cell::maxFrames; ++i) {
            mono[i] = 0.5f * (io.in[0][i] + io.in[1][i]);
            inPeak = std::max(inPeak, std::fabs(mono[i]));
        }
        unsigned int next = 0;
        for (unsigned int at = 0; at < io.frames;) {
            while (next < io.midiCount && io.midi[next].frame <= at) take(io.midi[next++]);
            const unsigned int until = next < io.midiCount ? std::min(io.frames, std::max(at + 1, io.midi[next].frame)) : io.frames;
            board.set(panel());
            board.process(ext ? mono + at : nullptr, io.out[0] + at, until - at);
            for (unsigned int i = at; i < until; ++i) io.out[0][i] *= headroom;
            at = until;
        }
        while (next < io.midiCount) take(io.midi[next++]);   // any stamped past the block
        for (unsigned int i = 0; i < io.frames; ++i) {
            io.out[1][i] = io.out[0][i];
            outPeak = std::max(outPeak, std::fabs(io.out[0][i]));
        }
        outLevel = std::max(outLevel, outPeak);
        inLevel = std::max(inLevel, ext ? inPeak : 0.0f);
        if (board.gate()) gateLevel = 1.0f;
    }
    void readMeters(float* m, int count) override
    {
        if (count < meterCount) return;
        m[mOut] = outLevel;
        m[mGate] = gateLevel;
        m[mIn] = inLevel;
        outLevel = gateLevel = inLevel = 0.0f;
    }
    void paramText(int index, float value, char* out, std::size_t size) const override
    {
        if (index == vChannel) {
            const int channel = option(value, 17);
            if (channel == 0) std::snprintf(out, size, "ANY");
            else std::snprintf(out, size, "%d", channel);
            return;
        }
        if (index == vMasterTune) {   // R1210 through 4.7M: cents either side
            std::snprintf(out, size, "%+.0f ct", static_cast<double>(p1::pot(value, 15.0f, 4.7e6f) - p1::pot(0.5f, 15.0f, 4.7e6f)) * 1200.0);
            return;
        }
        if (index >= 0 && index < valueCount && dial[index]) {
            std::snprintf(out, size, "%.1f", static_cast<double>(value) * 10.0);   // the dial
            return;
        }
        cell::Processor::paramText(index, value, out, size);
    }

private:
    void take(const cell::MidiEvent& e)
    {
        const int want = option(v[vChannel], 17);
        const int status = e.bytes[0] & 0xF0, channel = e.bytes[0] & 0x0F;
        if (want > 0 && channel != want - 1) return;
        const int d1 = e.bytes[1] & 0x7F, d2 = e.bytes[2] & 0x7F;
        if (status == 0x90 && d2 > 0) board.micro().key(d1, true);
        else if (status == 0x90 || status == 0x80) board.micro().key(d1, false);
        else if (status == 0xE0) bend = static_cast<float>((d2 << 7 | d1) - 8192) / 8192.0f;
        else if (status == 0xB0) {
            if (d1 == 1) wheel = static_cast<float>(d2) / 127.0f;
            else if (d1 == 120 || d1 == 123) board.micro().allOff();
        }
    }
    p1::Panel panel() const
    {
        p1::Panel p;
        p.modEnv = v[vModEnv], p.modOscB = v[vModOscB], p.modLfo = v[vModLfo];
        p.routeEnv = option(v[vRouteEnv], 2), p.routeOscB = option(v[vRouteOscB], 2), p.routeLfo = option(v[vRouteLfo], 2);
        p.destAFreq = option(v[vDestAFreq], 3), p.destAPw = option(v[vDestAPw], 3);
        p.destBFreq = option(v[vDestBFreq], 3), p.destBPw = option(v[vDestBPw], 3), p.destFilter = option(v[vDestFilter], 3);
        p.aFreq = v[vAFreq], p.aOctave = option(v[vAOctave], 4), p.aSaw = on(v[vASaw]), p.aPulse = on(v[vAPulse]);
        p.aPw = v[vAPw], p.aSync = on(v[vASync]);
        p.bFreq = v[vBFreq], p.bOctave = option(v[vBOctave], 4), p.bSaw = on(v[vBSaw]), p.bTri = on(v[vBTri]), p.bPulse = on(v[vBPulse]);
        p.bPw = v[vBPw], p.bLoFreq = on(v[vBLoFreq]), p.bKybd = on(v[vBKybd]);
        p.lfoFreq = v[vLfoFreq], p.lfoSaw = on(v[vLfoSaw]), p.lfoTri = on(v[vLfoTri]), p.lfoPulse = on(v[vLfoPulse]);
        p.arp = option(v[vArp], 3), p.retrig = on(v[vRetrig]), p.repeat = on(v[vRepeat]), p.drone = on(v[vDrone]);
        p.mixA = v[vMixA], p.mixB = v[vMixB], p.mixNoise = v[vMixNoise], p.ext = on(v[vExt]);
        p.glide = v[vGlide], p.glideAuto = on(v[vGlideAuto]);
        p.cutoff = v[vCutoff], p.resonance = v[vResonance], p.filterEnv = v[vFilterEnv], p.filterKybd = v[vFilterKybd];
        p.fAttack = v[vFAttack], p.fDecay = v[vFDecay], p.fSustain = v[vFSustain], p.fRelease = v[vFRelease];
        p.aAttack = v[vAAttack], p.aDecay = v[vADecay], p.aSustain = v[vASustain], p.aRelease = v[vARelease];
        p.masterTune = v[vMasterTune], p.volume = v[vVolume];
        p.pitchWheel = bend;
        p.modWheel = std::clamp(v[vWheel] + wheel, 0.0f, 1.0f);
        return p;
    }

    p1::Board board;
    float fs = 48000.0f;
    float v[valueCount] = {};
    bool dial[valueCount] = {};   ///< A knob: shown as the panel's 0 to 10.
    float mono[cell::maxFrames] = {};
    float bend = 0.0f, wheel = 0.0f;
    float outLevel = 0.0f, gateLevel = 0.0f, inLevel = 0.0f;
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
