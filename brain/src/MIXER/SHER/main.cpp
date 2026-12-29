/// @file main.cpp
/// @brief sher: the SHER inserts - sunskiefer/SHER's dual filterbank (upstream/, PolyForm
///        Noncommercial, see README.md) as a cell. Its panel: panel.lua, its presets: presets.lua.
///
/// The values carry upstream's names and units. Upstream takes the audio on its left input and a
/// sidechain on its right one; here the slot's pair is summed for it (SOURCE MONO) and the slot's
/// sidechain track takes the right one, or each channel goes its own way (STEREO, upstream's, which
/// has no sidechain).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <utility>
#include <vector>

#include "runtime/Cell.hpp"
extern "C" {
#include "sher_dsp.h"
}

namespace {

enum MeterId { mIn, mOut, mHertz, mAdsr, mAr, mLfo, mGate, meterCount };

/// @brief A value of the cell and the engine's setting it is. Switches: @p names from the engine's
///        0 up, or, for a plain one, none: the engine has ON as 0, the cell as 1.
struct Value {
    const char *id, *label, *group;
    float sher_params::*real;
    int sher_params::*pick;
    float min, max, def;
    std::vector<const char*> names;
    const char* unit;
};

const std::vector<Value>& values()
{
    using P = sher_params;
    const auto knob = [](const char* id, const char* label, const char* group, float P::*to, float min, float max, float def, const char* unit = "") {
        return Value{id, label, group, to, nullptr, min, max, def, {}, unit};
    };
    const auto choice = [](const char* id, const char* label, const char* group, int P::*to, int def, std::vector<const char*> names) {
        const float last = static_cast<float>(names.size()) - 1.0f;
        return Value{id, label, group, nullptr, to, 0.0f, last, static_cast<float>(def), std::move(names), ""};
    };
    const auto onOff = [](const char* id, const char* label, const char* group, int P::*to, int def) {
        return Value{id, label, group, nullptr, to, 0.0f, 1.0f, static_cast<float>(def), {}, ""};
    };
    // the first 64 are the ones the core can modulate, so what is set once stands at the end
    static const std::vector<Value> all = {
        knob("input", "INPUT", "INPUT", &P::input, 0, 10, 8),
        knob("f1_freq", "FREQ 1", "FILTER 1", &P::f1_freq, 1, 10, 5),
        knob("f1_env", "ENV 1", "FILTER 1", &P::f1_env, -1, 1, 0),
        knob("f1_reso", "RESO 1", "FILTER 1", &P::f1_reso, 1, 10, 5),
        knob("f1_lbh", "L B H 1", "FILTER 1", &P::f1_lbh, 0, 10, 0),
        knob("f1_corr", "-B/+LH 1", "FILTER 1", &P::f1_corr, 0, 10, 5),
        choice("harm", "HARMONICS", "FILTER 2", &P::harm, 0, {"FREE", "1", "1.5", "2", "3", "4", "5", "6", "7", "8", "9", "16"}),
        knob("f2_freq", "FREQ 2", "FILTER 2", &P::f2_freq, 1, 10, 5),
        knob("f2_env", "ENV 2", "FILTER 2", &P::f2_env, -1, 1, 0),
        knob("f2_reso", "RESO 2", "FILTER 2", &P::f2_reso, 1, 10, 5),
        knob("f2_lbh", "L B H 2", "FILTER 2", &P::f2_lbh, 0, 10, 0),
        knob("f2_corr", "-B/+LH 2", "FILTER 2", &P::f2_corr, 0, 10, 5),
        knob("par_ser", "PAR SER", "FILTER 2", &P::par_ser, 0, 10, 0),
        knob("byp_eff", "BYP EFF", "OUT", &P::byp_eff, 0, 10, 10),
        knob("fm", "FM", "MOD", &P::fm, 0, 10, 0),
        knob("am", "AM", "MOD", &P::am, 0, 10, 0),
        knob("lfo_speed", "SPEED", "LFO", &P::lfo_speed, 0, 10, 6),
        knob("lfo_depth", "DEPTH", "LFO", &P::lfo_depth, -10, 10, 0),
        knob("trig", "TRIG", "ENVELOPES", &P::trig, -90, 0, -58, "dB"),
        knob("adsr_a", "A", "ENVELOPES", &P::adsr_a, 0, 10, 0),
        knob("adsr_d", "D", "ENVELOPES", &P::adsr_d, 0, 10, 0),
        knob("adsr_s", "S", "ENVELOPES", &P::adsr_s, -5, 5, 0),
        knob("adsr_r", "R", "ENVELOPES", &P::adsr_r, 0, 10, 0),
        knob("ar_a", "AR A", "ENVELOPES", &P::ar_a, 0, 10, 0),
        knob("ar_r", "AR R", "ENVELOPES", &P::ar_r, 0, 10, 4),
        knob("fol_a", "FOL A", "FOLLOWER", &P::fol_a, 0, 10, 0),
        knob("fol_sens", "SENS.", "FOLLOWER", &P::fol_sens, -5, 5, 0),
        knob("fol_r", "FOL R", "FOLLOWER", &P::fol_r, 0, 10, 0),
        knob("fol_focus", "FOCUS", "FOLLOWER", &P::fol_focus, -1, 1, 0),
        knob("a2spd", "A>SPEED", "LFO", &P::a2spd, -4, 4, 0),
        knob("a2dep", "A>DEPTH", "LFO", &P::a2dep, -1, 1, 0),
        knob("fm_sc", "FM SC", "MOD", &P::fm_sc, -24, 24, 0, "dB"),
        knob("am_sc", "AM SC", "MOD", &P::am_sc, -24, 24, 0, "dB"),
        knob("noise", "NOISE", "CHARACTER", &P::noise, 0, 10, 0),
        knob("hum", "HUM", "CHARACTER", &P::hum, 0, 10, 0),
        knob("fm_bleed", "FM BLEED", "CHARACTER", &P::fm_bleed, 0, 10, 0),
        knob("lfo_bleed", "LFO BLEED", "CHARACTER", &P::lfo_bleed, 0, 10, 0),
        knob("asym", "ASYM", "CHARACTER", &P::asym, 0, 1, 0),
        knob("eq_low", "LOW", "PRE EQ", &P::eq_low, -24, 12, 0, "dB"),
        knob("eq_mid", "MID", "PRE EQ", &P::eq_mid, -24, 12, 0, "dB"),
        knob("eq_hi", "HIGH", "PRE EQ", &P::eq_hi, -24, 12, 0, "dB"),
        knob("eq_lof", "LOW FREQ", "PRE EQ", &P::eq_lof, 20, 1000, 250, "Hz"),
        knob("eq_hif", "HIGH FREQ", "PRE EQ", &P::eq_hif, 1000, 16000, 2500, "Hz"),
        knob("trim", "TRIM", "OUT", &P::trim, -72, 0, -27.6f, "dB"),
        knob("out1_main", "1 > MAIN", "OUT", &P::out1_main, 0, 1, 0),
        knob("wet", "WET", "OUT", &P::wet, -24, 24, 0, "dB"),
        knob("output", "OUTPUT", "OUT", &P::output, -24, 24, 0, "dB"),
        knob("width", "WIDTH", "OUT", &P::width, 0, 2, 1),
        knob("ceiling", "CEILING", "OUT", &P::ceiling, -24, 0, -1, "dB"),
        choice("hi_eq", "HI", "INPUT", &P::hi_eq, 1, {"HI BOOST", "NORMAL", "HI CUT"}),
        choice("sens_lim", "SENSITRIG", "INPUT", &P::sens_lim, 1, {"SENSITRIG", "NORMAL", "LIMIT"}),
        choice("transpose", "TRANSPOSE", "FILTER 2", &P::transpose, 1, {"+ OCTAVE", "OFF", "+ QUINT"}),
        choice("track", "TRACK", "FILTER 2", &P::track, 1, {"TRACK", "OFF", "TRACK LOW"}),
        choice("mod_src", "MOD SOURCE", "ENVELOPES", &P::mod_src, 0, {"ADSR", "FOLLOWER"}),
        choice("ar_trig", "AR TRIG", "LFO", &P::ar_trig, 0, {"FREE", "AR TRIG"}),
        choice("fm_src_sh", "FM WAVE", "MOD", &P::fm_src_sh, 1, {"QUINT", "OCTAVER", "TRACK"}),
        onOff("ar_on", "AR", "ENVELOPES", &P::ar_on, 1),
        onOff("lfo_sync", "SYNC", "LFO", &P::lfo_sync, 0),
        onOff("pre_eq", "PRE EQ", "PRE EQ", &P::pre_eq, 0),
        choice("character", "CHARACTER", "CHARACTER", &P::character, 0, {"CLEAN", "MEASURED", "AGED", "CUSTOM"}),
        onOff("audio_adsr", "AUDIO ADSR", "ENVELOPES", &P::audio_adsr, 1),
        onOff("audio_ar", "AUDIO AR", "ENVELOPES", &P::audio_ar, 1),
        onOff("adsr_fast", "ADSR FAST", "ENVELOPES", &P::adsr_fast, 0),
        onOff("ar_fast", "AR FAST", "ENVELOPES", &P::ar_fast, 0),
        choice("trig_src", "TRIG FROM", "ENVELOPES", &P::trig_src, 0, {"INPUT", "SIDECHAIN"}),
        choice("fol_src", "FOLLOWS", "FOLLOWER", &P::fol_src, 0, {"INPUT", "SIDECHAIN"}),
        choice("fm_src", "FM FROM", "MOD", &P::fm_src, 0, {"INPUT", "SIDECHAIN", "BOTH"}),
        choice("am_src", "AM FROM", "MOD", &P::am_src, 0, {"FILTER 2", "SIDECHAIN"}),
        choice("outputs", "OUTPUTS", "OUT", &P::outputs, 2, {"OUT 1", "MAIN", "1 L MAIN R"}),
        choice("safety", "SAFETY", "OUT", &P::safety, 0, {"OFF", "LIMIT", "SOFT CLIP", "HARD CLIP"}),
        choice("curve", "CURVE", "OUT", &P::curve, 1, {"LINEAR", "EQ POWER"}),
        choice("quality", "QUALITY", "OUT", &P::quality, 1, {"LOW", "MID", "HIGH"}),
        choice("source", "SOURCE", "INPUT", &P::stereo_in, 0, {"MONO", "STEREO"}),
        onOff("power", "POWER", "OUT", &P::power, 1),
        Value{"gate", "HIT", "ENVELOPES", nullptr, nullptr, 0, 1, 0, {}, ""},   // both envelopes by hand
    };
    return all;
}

void describe(cell::Descriptor& d)
{
    std::snprintf(d.name, sizeof d.name, "sher");
    d.instances = 1;
    cell::setCategory(d, "filter");
    cell::setAudio(d, 4, 2, 2, 1);   // the slot's pair, and the sidechain's
    cell::setMidi(d, cell::midiNote, 0);
    for (const Value& v : values()) {
        const std::vector<const char*>& n = v.names;
        const int def = static_cast<int>(v.def);
        if (v.real || n.size() > cell::maxOptions) cell::addParam(d, v.id, v.label, v.group, v.min, v.max, v.def);   // HARMONICS: a knob that clicks
        else if (n.empty()) cell::addOption(d, v.id, v.label, v.group, {}, def, v.pick ? cell::toggle : cell::button);
        else if (n.size() == 2) cell::addOption(d, v.id, v.label, v.group, {n[0], n[1]}, def, cell::combo);
        else if (n.size() == 3) cell::addOption(d, v.id, v.label, v.group, {n[0], n[1], n[2]}, def, cell::combo);
        else cell::addOption(d, v.id, v.label, v.group, {n[0], n[1], n[2], n[3]}, def, cell::combo);
    }
    cell::addMeter(d, "in", cell::level);
    cell::addMeter(d, "out", cell::level);
    cell::addMeter(d, "hertz", cell::level);   // the rest are numbers for the panel: filter 1's cutoff,
    cell::addMeter(d, "adsr", cell::level);    // what moves the filters, the AR's gain,
    cell::addMeter(d, "ar", cell::level);
    cell::addMeter(d, "lfo", cell::level);     // the LFO's place in its turn, 0..1,
    cell::addMeter(d, "gate", cell::level);    // and whether the ADSR is held
}

class Unit final : public cell::Processor {
public:
    Unit() : want(values().size()), now(values().size())
    {
        for (std::size_t i = 0; i < want.size(); ++i) want[i] = values()[i].def;
    }
    void prepare(float sampleRate) override
    {
        rate = sampleRate;
        reset();
    }
    void reset() override
    {
        sher_init(&core, rate);
        now = want;
        held = false;
        idle = 0;
    }
    void setParams(const float* v, int count) override
    {
        std::copy(v, v + std::min<std::size_t>(static_cast<std::size_t>(count), want.size()), want.begin());
    }
    void process(const cell::Io& io) override
    {
        if (io.transport.tempo > 20.0 && io.transport.tempo < 400.0) core.bpm = io.transport.tempo;
        for (unsigned int i = 0; i < io.midiCount; ++i) {   // channel 16, upstream's notes; sent to this cell alone, on any
            const cell::MidiEvent& e = io.midi[i];
            const std::uint8_t note[3] = {static_cast<std::uint8_t>(e.addressed() ? e.bytes[0] | 0x0F : e.bytes[0]), e.bytes[1], e.bytes[2]};
            trigger(note);
        }
        if ((want.back() > 0.5f) != held) {
            held = !held;
            const std::uint8_t note[3] = {static_cast<std::uint8_t>(held ? 0x9F : 0x8F), 80, 127};
            trigger(note);
        }
        for (unsigned int from = 0; from < io.frames; from += step) run(io, from, std::min(step, io.frames - from));
        m[mHertz] = core.fc1_disp;
        m[mAdsr] = settings.mod_src == 1 ? core.p[0].fol_env : core.adsr;
        m[mAr] = settings.ar_on != 0 ? 1.0f : core.ar;
        m[mLfo] = static_cast<float>(core.lfo_ph);
        m[mGate] = core.gate_adsr_audio || core.midi_adsr ? 1.0f : 0.0f;
    }
    void readMeters(float* to, int count) override
    {
        if (count < meterCount) return;
        std::copy(m, m + meterCount, to);
        m[mIn] = m[mOut] = 0.0f;
    }
    void paramText(int index, float value, char* out, std::size_t size) const override
    {
        const Value& v = values()[static_cast<std::size_t>(index)];
        const double x = static_cast<double>(value);
        if (v.names.size() > cell::maxOptions) {
            std::snprintf(out, size, "%s", v.names[static_cast<std::size_t>(std::clamp(std::lround(value), 0l, static_cast<long>(v.names.size()) - 1))]);
        } else if (!v.real) {
            cell::Processor::paramText(index, value, out, size);
        } else if (v.real == &sher_params::lfo_speed && want[indexOf(&sher_params::lfo_sync)] > 0.5f && value < 7.0f) {
            // the engine's divisions, under the speeds that are heard as a pitch
            static const char* const turns[] = {"4 BARS", "2 BARS", "1 BAR", "1/2", "1/4", "1/8", "1/16", "1/32", "1/64", "1/128"};
            std::snprintf(out, size, "%s", turns[std::clamp(static_cast<int>(x / 7.0 * 10.0), 0, 9)]);
        } else if (v.unit[0] == 'd') {
            std::snprintf(out, size, v.max > 0.0f ? "%+.1f dB" : "%.1f dB", x);
        } else if (v.unit[0] == 'H') {
            std::snprintf(out, size, x >= 1000.0 ? "%.1f kHz" : "%.0f Hz", x >= 1000.0 ? x / 1000.0 : x);
        } else {
            std::snprintf(out, size, v.min < 0.0f ? "%+.2f" : "%.2f", x);
        }
    }

private:
    static constexpr unsigned int step = 64;   ///< the settings follow the knobs this often

    /// @brief A trigger note. The engine sees an envelope let go only when its audio gate falls, so one
    ///        held by a note alone would stay open: its release is begun here.
    void trigger(const std::uint8_t* note)
    {
        const int adsr = core.midi_adsr, ar = core.midi_ar;
        sher_midi(&core, note, 3);
        if (adsr && !core.midi_adsr && !core.gate_adsr_audio && core.adsr_st != 0) core.adsr_st = 3;
        if (ar && !core.midi_ar && !core.gate_ar_audio && core.ar_st != 0) {
            core.ar_st = 3;
            core.ar_u = -1.0f;
        }
    }

    static std::size_t indexOf(int sher_params::*pick)
    {
        const std::vector<Value>& all = values();
        for (std::size_t i = 0; i < all.size(); ++i)
            if (all[i].pick == pick) return i;
        return 0;
    }

    /// @brief The knobs a step on towards where they are turned, 10 ms behind, and the engine's settings.
    void follow(unsigned int n)
    {
        const std::vector<Value>& all = values();
        const float share = 1.0f - std::exp(-static_cast<float>(n) / (0.010f * rate));
        for (std::size_t i = 0; i < all.size(); ++i) {
            const Value& v = all[i];
            if (v.real) {
                now[i] += (want[i] - now[i]) * share;
                if (std::fabs(want[i] - now[i]) < 1e-4f * (v.max - v.min)) now[i] = want[i];
                settings.*v.real = now[i];
            } else if (v.pick) {
                const int k = static_cast<int>(std::lround(want[i]));
                settings.*v.pick = v.names.size() ? k : 1 - k;
            }
        }
        // STEREO: on is 0 there, and one output of each channel's two is heard
        const bool stereo = settings.stereo_in == 1;
        settings.stereo_in = stereo ? 0 : 1;
        settings.stereo_out = settings.outputs == 0 ? 1 : 0;
        settings.mono_in = 0;
        settings.eco = 1;
    }

    void run(const cell::Io& io, unsigned int from, unsigned int n)
    {
        follow(n);
        const bool stereo = settings.stereo_in == 0;
        float in[2][step], peak = 0.0f, side = 0.0f;
        for (unsigned int i = 0; i < n; ++i) {
            const float l = io.in[0][from + i], r = io.in[1][from + i], sc = 0.5f * (io.in[2][from + i] + io.in[3][from + i]);
            in[0][i] = stereo ? l : 0.5f * (l + r);
            in[1][i] = stereo ? r : sc;
            peak = std::max(peak, std::max(std::fabs(l), std::fabs(r)));
            side = std::max(side, std::fabs(sc));
        }
        m[mIn] = std::max(m[mIn], peak);
        float* l = io.out[0] + from;
        float* r = io.out[1] + from;
        // the AR shut and silence for a second: nothing gets out, so nothing is worked out
        const bool shut = settings.ar_on == 0 && core.ar <= 0.0f && core.ar_st == 0 && !held;
        idle = shut && peak < 1e-7f && side < 1e-7f ? std::min(idle + n, 1u << 30) : 0;
        if (idle > static_cast<unsigned int>(rate)) {
            std::fill(l, l + n, 0.0f);
            std::fill(r, r + n, 0.0f);
            return;
        }
        sher_process(&core, &settings, in[0], in[1], l, r, static_cast<int>(n));
        for (unsigned int i = 0; i < n; ++i) {
            if (!std::isfinite(l[i]) || !std::isfinite(r[i])) {   // it blew up: from rest, rather than silence for good
                std::fill(l, l + n, 0.0f);
                std::fill(r, r + n, 0.0f);
                sher_init(&core, rate);
                break;
            }
            m[mOut] = std::max(m[mOut], std::max(std::fabs(l[i]), std::fabs(r[i])));
        }
    }

    float rate = 48000.0f;
    sher_core core{};
    sher_params settings{};
    std::vector<float> want, now;
    bool held = false;
    unsigned int idle = 0;
    float m[meterCount] = {};
};

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Unit>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
