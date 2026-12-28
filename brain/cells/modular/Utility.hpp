#pragma once

#include "Dsp.hpp"
#include "Rack.hpp"

/// @file Utility.hpp
/// @brief The rack's utilities: MULT (one to three, twice), AUDIO I/O (the mixer's strips in and out, levels matched),
///        CV to MIDI (four voltages and gates as notes, or as controllers).
namespace rack {

/// @brief Two buffered multiples; the second has the first's input while it has none of its own: one to six.
class Mult final : public Module {
public:
    enum In { iA, iB };
    void prepare(double) override {}
    void clear() override { out = {}; }
    void set(const float*, const float*) override {}
    void sample(int) override
    {
        const double a = in[iA], b = has(iB) ? in[iB] : a;
        out[0] = out[1] = out[2] = a, out[3] = out[4] = out[5] = b;
    }
};
inline Panel multPanel()
{
    return {"mu", {}, {}, {{"a", "IN A"}, {"b", "IN B"}}, {{"a1", "A1"}, {"a2", "A2"}, {"a3", "A3"}, {"b1", "B1"}, {"b2", "B2"}, {"b3", "B3"}}};
}

/// @brief Between the mixer, where full scale is 1.0, and the rack's volts: 0 dBFS is 10 V, so a module's usual
///        +-5 V is -6 dBFS. Four strips in, four stereo strips out; an output's R has its L's signal while it has none.
class AudioIo final : public Module {
public:
    static constexpr double volts = 10.0;
    enum Knob { gainA, gainB, gainC, gainD, out1, out2, out3, out4 };
    std::array<double, 4> peak{};   ///< Each output's since the last look, of full scale.

    void prepare(double r) override { rate = r, clear(); }
    void clear() override { block = {}, peak = {}, out = {}; }
    void set(const float* k, const float* s) override
    {
        for (std::size_t i = 0; i < 8; ++i) gain[i] = k[i] <= -23.95f ? 0.0 : exp2(static_cast<double>(k[i]) * 0.16609640474);
        for (std::size_t i = 0; i < 4; ++i) direct[i] = s[i] > 0.5f;
        g = tangent(pi * 5.0 / rate);
    }
    void begin(const cell::Io& io) override { bus = &io; }
    void sample(int f) override { come(f), leave(f); }
    void come(int f)
    {
        for (std::size_t i = 0; i < 4; ++i) {
            now[i] += (gain[i] - now[i]) * 0.002;   // a knob turned does not click
            out[i] = std::clamp(static_cast<double>(bus->in[i][f]) * volts * now[i], -rail, rail);
        }
    }
    void leave(int f)
    {
        for (std::size_t o = 0; o < 4; ++o) {
            now[4 + o] += (gain[4 + o] - now[4 + o]) * 0.002;
            const double l = in[2 * o], r = has(static_cast<int>(2 * o + 1)) ? in[2 * o + 1] : l;
            const double left = has(static_cast<int>(2 * o)) ? l : r;   // R alone: on both
            const double to[2] = {left, r};
            for (std::size_t c = 0; c < 2; ++c) {
                Pole& p = block[2 * o + c];
                const double still = p.low(to[c], g);
                const double y = (direct[o] ? to[c] : to[c] - still) * now[4 + o] * (1.0 / volts);
                bus->out[2 * o + c][f] = static_cast<float>(y);
                peak[o] = std::max(peak[o], std::fabs(y));
            }
        }
    }

private:
    double rate = 48000.0, g = 0.0;
    std::array<double, 8> gain{}, now{};
    std::array<bool, 4> direct{};
    std::array<Pole, 8> block{};
    const cell::Io* bus = nullptr;
};
inline Panel audioIoPanel()
{
    Panel p{"io", {}, {}, {}, {{"a", "IN A"}, {"b", "IN B"}, {"c", "IN C"}, {"d", "IN D"}}};
    static constexpr const char* gains[8][2] = {{"ga", "IN A"}, {"gb", "IN B"}, {"gc", "IN C"}, {"gd", "IN D"}, {"g1", "OUT 1"}, {"g2", "OUT 2"}, {"g3", "OUT 3"}, {"g4", "OUT 4"}};
    for (const auto& k : gains) p.knobs.push_back({k[0], k[1], -24, 24, 0, {}, "%+.1f dB"});
    static constexpr const char* dc[4] = {"dc1", "dc2", "dc3", "dc4"};
    for (const char* id : dc) p.settings.push_back({id, "COUPLING", 0, 1, 0, {"AC", "DC"}, nullptr});
    static constexpr const char* jacks[8][2] = {{"o1l", "1 L"}, {"o1r", "1 R"}, {"o2l", "2 L"}, {"o2r", "2 R"}, {"o3l", "3 L"}, {"o3r", "3 R"}, {"o4l", "4 L"}, {"o4r", "4 R"}};
    for (const auto& j : jacks) p.ins.push_back({j[0], j[1]});
    return p;
}

/// @brief Four lanes of CV and gate as notes, a channel each or all on one; or four CVs as controllers. It leaves
///        by the cell's MIDI out with the frame each message belongs to; the core sends it on.
class CvMidi final : public Module {
public:
    enum Setting { mode, spread, ref, velocity, c1, c2, c3, c4 };
    enum In { iCv = 0, iGate = 4, iVel = 8 };

    void prepare(double r) override { rate = r, clear(); }
    void clear() override
    {
        for (Lane& l : lanes) l = {};
    }
    void set(const float*, const float* s) override
    {
        const auto now = [s](int i) { return static_cast<int>(std::lround(s[i])); };
        control = now(mode) == 1, apart = now(spread) == 0, reference = now(ref), loud = now(velocity);
        for (int i = 0; i < 4; ++i) lanes[static_cast<std::size_t>(i)].cc = now(c1 + i);
    }
    void begin(const cell::Io& io) override { bus = &io; }
    void sample(int f) override
    {
        for (std::size_t i = 0; i < 4; ++i) {
            Lane& l = lanes[i];
            const int ch = apart ? static_cast<int>(i) : 0;
            const bool up = !control && (l.up ? in[iGate + i] > 1.0 : in[iGate + i] > 2.0);
            if (up && !l.up) l.wait = 1 + static_cast<int>(0.0005 * rate);   // the CV beside it settles first
            if (!up && l.up) l.wait = 0;
            l.up = up;
            if (!up && l.note >= 0) send(f, 0x80 | l.ch, l.note, 64), l.note = -1;
            if (up && l.wait > 0 && --l.wait == 0) {
                if (l.note >= 0) send(f, 0x80 | l.ch, l.note, 64);
                l.note = std::clamp(reference + static_cast<int>(std::lround(in[iCv + i] * 12.0)), 0, 127), l.ch = ch;
                send(f, 0x90 | ch, l.note, has(static_cast<int>(iVel + i)) ? std::clamp(static_cast<int>(std::lround(in[iVel + i] * 12.7)), 1, 127) : loud);
            }
            if (control && has(static_cast<int>(i)) && --l.rest <= 0) {   // a controller, a hundred a second at most
                const double x = in[iCv + i] * 12.7;
                if (l.sent < 0 || std::fabs(x - l.sent) > 0.6) {
                    const int v = std::clamp(static_cast<int>(std::lround(x)), 0, 127);
                    if (v != l.sent) send(f, 0xB0 | ch, l.cc, v), l.sent = v, l.rest = static_cast<int>(0.01 * rate);
                }
            }
            if (!control) l.sent = -1;
        }
    }

private:
    struct Lane {
        bool up = false;
        int wait = 0, note = -1, ch = 0, cc = 1, sent = -1, rest = 0;
    };
    void send(int f, int status, int a, int b)
    {
        cell::MidiEvent e{};
        e.frame = static_cast<std::uint32_t>(bus->transport.frame + static_cast<std::uint64_t>(f));
        e.bytes[0] = static_cast<std::uint8_t>(status), e.bytes[1] = static_cast<std::uint8_t>(a), e.bytes[2] = static_cast<std::uint8_t>(b);
        if (bus->midiOut) bus->midiOut->push(e);
    }
    double rate = 48000.0;
    bool control = false, apart = true;
    int reference = 36, loud = 100;
    std::array<Lane, 4> lanes{};
    const cell::Io* bus = nullptr;
};
inline Panel cvMidiPanel()
{
    return {"cm",
            {},
            {{"mode", "MODE", 0, 1, 0, {"NOTES", "CTRL"}, nullptr}, {"spread", "CHANNELS", 0, 1, 0, {"ONE EACH", "ALL ON ONE"}, nullptr}, {"ref", "0 V IS", 0, 96, 36, {}, "NOTE %.0f"},
             {"velocity", "VELOCITY", 1, 127, 100, {}, "%.0f"}, {"c1", "1", 0, 127, 1, {}, "CC %.0f"}, {"c2", "2", 0, 127, 2, {}, "CC %.0f"}, {"c3", "3", 0, 127, 11, {}, "CC %.0f"},
             {"c4", "4", 0, 127, 74, {}, "CC %.0f"}},
            {{"cv1", "CV 1"}, {"cv2", "CV 2"}, {"cv3", "CV 3"}, {"cv4", "CV 4"}, {"gate1", "GATE 1"}, {"gate2", "GATE 2"}, {"gate3", "GATE 3"}, {"gate4", "GATE 4"},
             {"vel1", "VEL 1"}, {"vel2", "VEL 2"}, {"vel3", "VEL 3"}, {"vel4", "VEL 4"}},
            {}};
}

}  // namespace rack
