#pragma once

#include <cstdlib>

#include "Dsp.hpp"
#include "Rack.hpp"

/// @file MidiCv.hpp
/// @brief MIDI to four voltages and four gates, as a Doepfer A-190-5 does it (its modes POLY, MONO, UNISON), with a
///        velocity for each voice, a controller, and the transport as clock, reset and run.
namespace rack {

class MidiCv final : public Module {
public:
    enum Knob { glide };
    enum Setting { mode, channel, bend, ref, retrig, volts, cc, n1, n2, n3, n4, division };
    enum Mode { poly, mono, pairs, unison, drums, controllers };
    enum Out { oCv = 0, oGate = 4, oVel = 8, oMod = 12, oClock, oReset, oRun, outs };

    void prepare(double r) override { rate = r, clear(); }
    void clear() override
    {
        voices = {};
        for (auto& k : keys) k.count = 0;
        wheel.fill(0.0), pedal.fill(false);
        turn = 0, control = 0.0, resetLeft = 0;
        wasRunning = false, out = {};
    }
    void set(const float* k, const float* s) override
    {
        const auto now = [s](int i) { return static_cast<int>(std::lround(s[i])); };
        if (now(mode) != way || now(channel) != from) letGo();   // the ends of what is held would be another's
        way = now(mode), from = now(channel), reference = now(ref);
        range = static_cast<double>(s[bend]) / 12.0;
        gap = static_cast<int>(static_cast<double>(s[retrig]) * 0.001 * rate);
        gate = now(volts) == 0 ? 5.0 : now(volts) == 1 ? 8.0 : 10.0;
        number = now(cc);
        for (int i = 0; i < 4; ++i) notes[static_cast<std::size_t>(i)] = now(n1 + i);
        const double t = static_cast<double>(k[glide]);
        slide = t < 0.0005 ? 1.0 : 1.0 - std::exp(-4.0 / (t * t * 4.0 * rate));   // to 98 % in the time shown
        static constexpr double perBeat[8] = {0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 3.0, 24.0};
        ticks = perBeat[static_cast<std::size_t>(std::clamp(now(division), 0, 7))];
    }
    void begin(const cell::Io& io) override
    {
        const cell::Transport& t = io.transport;
        beat = t.beat, perFrame = t.beatsPerFrame;
        const bool runs = (t.flags & cell::transportRunning) != 0;
        if (runs && (!wasRunning || (t.flags & cell::transportMoved) != 0)) resetLeft = pulse();
        running = wasRunning = runs;
    }
    void midi(const cell::MidiEvent& e) override
    {
        const int status = e.bytes[0] & 0xF0, a = e.bytes[1], b = e.bytes[2];
        const int ch = e.addressed() ? std::max(0, from - 1) : e.bytes[0] & 0x0F;
        const int group = groupOf(ch);
        if (group < 0) return;
        const std::size_t g = static_cast<std::size_t>(group);
        if (status == 0x90 && b > 0) return on(group, a, b);
        if (status == 0x80 || status == 0x90) return off(group, a);
        if (status == 0xE0) wheel[g] = ((b << 7 | a) - 8192) / 8192.0;
        else if (status == 0xD0) {
            if (number == 128) control = a / 12.7;
        } else if (status == 0xB0) {
            if (a == 120 || a == 123) return letGo();
            if (a == 64) {
                pedal[g] = b >= 64;
                if (!pedal[g]) lift(group);
            }
            if (a == number) control = b / 12.7;
            if (way == controllers)
                for (std::size_t i = 0; i < 4; ++i)
                    if (a == notes[i]) voices[i].to = b / 12.7, voices[i].open = b >= 64;
        }
    }
    void sample(int frame) override
    {
        for (std::size_t i = 0; i < 4; ++i) {
            Voice& v = voices[i];
            v.now += (v.to - v.now) * (v.jump ? 1.0 : slide);
            v.jump = false;
            const double bent = way == controllers || way == drums ? 0.0 : wheel[static_cast<std::size_t>(way == mono ? i : way == pairs ? i / 2 : 0)] * range;
            out[oCv + i] = std::clamp(v.now + bent, -rail, rail);
            if (v.shut > 0) --v.shut;
            if (v.left > 0 && --v.left == 0) v.open = false;   // a drum's trigger
            out[oGate + i] = v.open && v.shut == 0 ? gate : 0.0;
            out[oVel + i] = v.velocity;
        }
        out[oMod] = control;
        const double at = (beat + perFrame * frame) * ticks, in = at - std::floor(at);
        const double wide = std::min(0.5, 0.010 * rate * perFrame * ticks);   // half its period, 10 ms at most
        out[oClock] = running && in < wide ? gate : 0.0;
        out[oReset] = resetLeft > 0 ? gate : 0.0;
        if (resetLeft > 0) --resetLeft;
        out[oRun] = running ? gate : 0.0;
    }
    bool text(bool isKnob, int index, float value, char* to, std::size_t size) const override
    {
        const double x = static_cast<double>(value);
        const int v = static_cast<int>(std::lround(value));
        if (isKnob) {
            const double ms = x * x * 4000.0;
            if (x < 0.0005) std::snprintf(to, size, "OFF");
            else std::snprintf(to, size, ms < 1000.0 ? "%.0f ms" : "%.2f s", ms < 1000.0 ? ms : ms * 0.001);
            return true;
        }
        if (index == channel && v == 0) return std::snprintf(to, size, "ALL"), true;
        if (index == cc && v == 128) return std::snprintf(to, size, "PRESSURE"), true;
        if (index == cc || (index >= n1 && index <= n4 && way == controllers)) return std::snprintf(to, size, "CC %d", v), true;
        if (index == ref || (index >= n1 && index <= n4)) {
            static constexpr const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
            return std::snprintf(to, size, "%s%d (%d)", names[v % 12], v / 12 - 1, v), true;
        }
        return false;
    }

private:
    struct Voice {
        double to = 0.0, now = 0.0, velocity = 0.0;
        int note = -1, shut = 0, left = 0, group = 0;
        bool open = false, held = false, jump = false;
        unsigned age = 0;
    };
    /// @brief The keys down on a group's channel, the last one last.
    struct Keys {
        std::array<int, 16> note{};
        int count = 0;
        void add(int n)
        {
            remove(n);
            if (count == 16) std::copy(note.begin() + 1, note.end(), note.begin()), --count;
            note[static_cast<std::size_t>(count++)] = n;
        }
        void remove(int n)
        {
            const auto end = std::remove(note.begin(), note.begin() + count, n);
            count = static_cast<int>(end - note.begin());
        }
    };
    int pulse() const { return std::max(1, static_cast<int>(0.010 * rate)); }
    double voltage(int note) const { return (note - reference) / 12.0; }
    /// @brief Which of the module's parts channel @p ch plays, -1: none. One that listens to ALL has its first on 1.
    int groupOf(int ch) const
    {
        const int first = std::max(0, from - 1), at = ch - first;
        if (way == mono) return at >= 0 && at < 4 ? at : -1;
        if (way == pairs) return at >= 0 && at < 2 ? at : -1;
        return from == 0 || at == 0 ? 0 : -1;
    }
    void open(Voice& v, int note, int velocity, int group)
    {
        const bool sounding = v.open;
        v.to = voltage(note), v.note = note, v.group = group, v.held = true, v.age = ++turn;
        v.velocity = velocity / 12.7;
        if (sounding && gap > 0) v.shut = gap;
        v.open = true;
    }
    void on(int group, int note, int velocity)
    {
        if (way == controllers) return;
        if (way == drums) {
            for (std::size_t i = 0; i < 4; ++i)
                if (notes[i] == note) {
                    Voice& v = voices[i];
                    v.velocity = velocity / 12.7, v.to = v.velocity, v.jump = true;
                    if (v.open) v.shut = std::max(1, static_cast<int>(0.001 * rate));   // hit again while it is up: a new edge
                    v.open = true, v.left = pulse() + v.shut;
                }
            return;
        }
        keys[static_cast<std::size_t>(group)].add(note);
        if (way == mono) return open(voices[static_cast<std::size_t>(group)], note, velocity, group);
        if (way == unison) {
            for (Voice& v : voices) open(v, note, velocity, group);
            return;
        }
        // POLY: the voices in turn, a free one first, else the oldest
        const std::size_t begin = way == pairs ? static_cast<std::size_t>(group) * 2 : 0, count = way == pairs ? 2 : 4;
        std::size_t best = begin;
        for (std::size_t i = begin; i < begin + count; ++i) {
            const Voice &v = voices[i], &b = voices[best];
            if (v.open != b.open ? !v.open : v.age < b.age) best = i;
        }
        for (std::size_t i = begin; i < begin + count; ++i)
            if (voices[i].open && voices[i].note == note) best = i;   // the same key again: its own
        open(voices[best], note, velocity, group);
    }
    void off(int group, int note)
    {
        if (way == controllers || way == drums) return;
        Keys& k = keys[static_cast<std::size_t>(group)];
        k.remove(note);
        const bool down = pedal[static_cast<std::size_t>(group)];
        for (Voice& v : voices) {
            if (!v.open || v.note != note || v.group != group) continue;
            if (way == mono || way == unison) {
                if (k.count > 0) {   // back to the key still held, the gate left open
                    v.note = k.note[static_cast<std::size_t>(k.count - 1)], v.to = voltage(v.note);
                    continue;
                }
            }
            v.held = false;
            if (!down) v.open = false;
        }
    }
    void lift(int group)
    {
        for (Voice& v : voices)
            if (v.group == group && !v.held) v.open = false;
    }
    void letGo()
    {
        for (Voice& v : voices) v.open = v.held = false, v.left = v.shut = 0;
        for (Keys& k : keys) k.count = 0;
    }

    double rate = 48000.0;
    int way = poly, from = 0, reference = 36, gap = 0, number = 1;
    std::array<int, 4> notes{};
    double range = 0.0, gate = 5.0, slide = 1.0, ticks = 4.0;
    std::array<Voice, 4> voices{};
    std::array<Keys, 4> keys{};
    std::array<double, 4> wheel{};
    std::array<bool, 4> pedal{};
    unsigned turn = 0;
    double control = 0.0, beat = 0.0, perFrame = 0.0;
    int resetLeft = 0;
    bool running = false, wasRunning = false;
};

inline Panel midiCvPanel()
{
    return {"mc",
            {{"glide", "GLIDE", 0, 1, 0, {}, nullptr}},
            {{"mode", "MODE", 0, 5, 0, {"POLY 4", "MONO X4", "POLY 2+2", "UNISON", "DRUMS", "CTRL"}, nullptr},
             {"channel", "CHANNEL", 0, 16, 0, {}, "%.0f"}, {"bend", "BEND", 0, 24, 2, {}, "%.0f ST"}, {"ref", "0 V IS", 0, 96, 36, {}, nullptr},
             {"retrig", "RETRIG", 0, 50, 0, {}, "%.0f ms"}, {"volts", "GATE", 0, 2, 0, {"5 V", "8 V", "10 V"}, nullptr}, {"cc", "MOD IS", 0, 128, 1, {}, nullptr},
             {"n1", "1", 0, 127, 36, {}, nullptr}, {"n2", "2", 0, 127, 38, {}, nullptr}, {"n3", "3", 0, 127, 42, {}, nullptr}, {"n4", "4", 0, 127, 46, {}, nullptr},
             {"division", "CLOCK", 0, 7, 4, {"1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/8T", "24 PPQ"}, nullptr}},
            {},
            {{"cv1", "CV 1"}, {"cv2", "CV 2"}, {"cv3", "CV 3"}, {"cv4", "CV 4"}, {"gate1", "GATE 1"}, {"gate2", "GATE 2"}, {"gate3", "GATE 3"}, {"gate4", "GATE 4"},
             {"vel1", "VEL 1"}, {"vel2", "VEL 2"}, {"vel3", "VEL 3"}, {"vel4", "VEL 4"}, {"mod", "MOD"}, {"clock", "CLOCK"}, {"reset", "RESET"}, {"run", "RUN"}}};
}

}  // namespace rack
