/// @file main.cpp
/// @brief korgm1: the Korg M1, as a cell. lemus's model of its board (upstream/, AGPL-3.0) runs Korg's own OS
///        (rom/, not in the repository) on its processor, tone generator, filters and effects chip.
///
/// The instrument's display is never drawn: a program is called up with a MIDI program change, and Twonk's controls
/// are sent as an editor would, one parameter at a time, while the OS stands in its EDIT PROGRAM mode; notes held
/// go on sounding. A value left at -1 is as the loaded program has it. The cell reads the program the OS is editing
/// in its memory, sends only what is to be another there, and looks whether it came: a few ms each, so a control
/// turned fast sends its latest value, never a queue of them. It rests when nothing has sounded for a while.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "runtime/Asleep.hpp"
#include "runtime/Cell.hpp"
#include "Controls.hpp"
#include "Describe.hpp"
#include "korgm1/core/machine.h"
#include "korgm1/core/romset.h"

extern "C" const unsigned char m1_os_even[], m1_os_odd[], m1_tables[], m1_ram[], m1_waves[];

namespace {

using namespace m1;

constexpr std::size_t bank = 0xC820, edited = 0x1559;   ///< In the OS's memory: its programs, and the one it edits.
constexpr std::size_t midiFilter = 0x1447;              ///< GLOBAL's MIDI FILTERING; bit 3 lets edits in.
constexpr float quiet = 1e-4f;                          ///< -80 dBFS: its effects murmur on under it for ever.
constexpr double restAfter = 1.5;                       ///< Seconds of that, longer than its longest delay.
using Record = std::array<std::uint8_t, programSize>;

class KorgM1 final : public cell::Processor {
public:
    KorgM1()
    {
        cell::Descriptor d{};
        describe(d);
        for (int i = 0; i < valueCount; ++i) v[i] = d.params[i].def;
        const std::uint8_t* chips[8];
        for (std::size_t c = 0; c < 8; ++c) chips[c] = m1_waves + c * 0x80000;
        unit = std::make_unique<korgm1::Machine>(korgm1::joinOs(m1_os_even, m1_os_odd), korgm1::joinPcm(chips), std::vector<std::uint8_t>(m1_tables, m1_tables + 0x10000));
        std::copy(m1_ram, m1_ram + 0x10000, memory().begin());
        for (std::size_t p = 0; p < records.size(); ++p) std::copy_n(m1_ram + bank + p * programSize, programSize, records[p].begin());
        unit->boot();
        memory()[midiFilter] |= 8;
        unit->prepare(rate);
        settle();
    }
    void prepare(float sampleRate) override
    {
        if (sampleRate > 0.0f && static_cast<double>(sampleRate) != rate) unit->prepare(rate = static_cast<double>(sampleRate));
        smooth = static_cast<float>(1.0 - std::exp(-1.0 / (0.005 * rate)));
        reset();
    }
    void reset() override
    {
        quieten();
        gain = gainWanted();
        still = 0.0;
        resting = false;
    }
    void setParams(const float* values, int count) override
    {
        const Record before = based();
        for (int i = 0; i < count && i < valueCount; ++i)
            if (std::isfinite(values[i])) v[i] = values[i];
        moved = true;
        if (based() != before) fresh = true;   // what the values stand at is another
    }
    void process(const cell::Io& io) override
    {
        const unsigned int n = std::min(io.frames, static_cast<unsigned int>(cell::maxFrames));
        wakeFor(io.midi, io.midiCount);
        busy = pump(static_cast<double>(n) / rate);
        const float toGain = gainWanted();
        if (resting && !busy) {
            for (std::size_t c = 0; c < 2; ++c) std::fill_n(io.out[c], n, 0.0f);
            gain = toGain;
            sleepOn(io.midi, io.midiCount);
            return;
        }
        asleep.tell([&](const cell::MidiEvent& e) { forward(e); });
        unsigned int at = 0;
        for (unsigned int e = 0; e <= io.midiCount; ++e) {
            const unsigned int to = e < io.midiCount ? std::clamp(io.midi[e].frame, at, n) : n;
            if (to > at) unit->process(io.out[0] + at, io.out[1] + at, static_cast<int>(to - at));
            at = to;
            if (e < io.midiCount) forward(io.midi[e]);
        }
        float loudest = 0.0f;
        for (unsigned int i = 0; i < n; ++i) {
            gain = std::fabs(toGain - gain) < 1e-5f ? toGain : gain + (toGain - gain) * smooth;
            for (std::size_t c = 0; c < 2; ++c) {
                loudest = std::max(loudest, std::fabs(io.out[c][i]));
                io.out[c][i] *= gain;
                m[mOut] = std::max(m[mOut], std::fabs(io.out[c][i]));
            }
        }
        still = unit->board().voicesSilent() && loudest < quiet && held == 0 && sounding < 0 && !busy ? still + static_cast<double>(n) / rate : 0.0;
        if (still > restAfter) resting = true;
        int sound = 0;
        for (int i = 0; i < 16; ++i) sound += unit->board().tg_chip().active(i) ? 1 : 0;
        m[mVoices] = std::max(m[mVoices], static_cast<float>(sound));
    }
    void readMeters(float* to, int count) override
    {
        if (count < meterCount) return;
        m[mBusy] = step != Step::playing ? 1.0f : 0.0f;
        std::copy(m.begin(), m.end(), to);
        m.fill(0.0f);
    }
    float stands(int index, float value) const override
    {
        if (value >= 0.0f || index < programFirst || index >= lateFirst) return value;
        return static_cast<float>(std::max(0, read(based(), places[static_cast<std::size_t>(index - programFirst)])));
    }
    /// @brief The OS runs on without sound while it has a program or an edit to take in.
    bool idle() override
    {
        busy = pump(0.003);
        if (busy) silently(0.003);
        return busy;
    }
    bool changed() override
    {
        const bool was = fresh;
        fresh = false;
        return was;
    }
    void paramText(int index, float value, char* to, std::size_t size) const override
    {
        const double x = static_cast<double>(value);
        if (index >= programFirst && index < lateFirst) {
            const Place& p = places[static_cast<std::size_t>(index - programFirst)];
            const Control& c = *p.control;
            const Record r = based();
            const Slot* s = isSlot(c) ? slotOf(c, r[c.page == 24 ? 38 : 39]) : nullptr;
            const int raw = std::clamp(static_cast<int>(std::lround(stands(index, value))), 0, static_cast<int>(s ? s->most : c.most)), is = raw + c.least;
            if (s) return slotText(*s, raw, to, size);
            if (isSlot(c)) return void(std::snprintf(to, size, "-"));
            if ((c.at == 38 || c.at == 39) && r[c.at] != raw) return void(std::snprintf(to, size, "NOT WITH THE OTHER"));
            static constexpr const char* tones[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
            switch (c.show) {
            case Show::number: std::snprintf(to, size, "%d", is); return;
            case Show::sign: std::snprintf(to, size, is ? "%+d" : "%d", is); return;
            case Show::list: std::snprintf(to, size, "%s", c.names[raw]); return;
            case Show::note: std::snprintf(to, size, "%s%d", tones[raw % 12], raw / 12 - 1); return;
            case Show::wave:
                if (p.voice == 0 && r[10] == drums) std::snprintf(to, size, "KIT %d", std::min(raw, kits - 1) + 1);
                else std::snprintf(to, size, "%s", waveNames[raw]);
                return;
            }
            return;
        }
        switch (index) {
        case oLevel: std::snprintf(to, size, "%+.1f dB", x); return;
        case oBend: std::snprintf(to, size, "%+.0f%%", x * 100.0); return;
        case oPitchMg:
        case oFilterMg:
        case oTouch: std::snprintf(to, size, "%.0f%%", x * 100.0); return;
        case lateFirst + lProgram: std::snprintf(to, size, "%s", name(std::clamp(static_cast<int>(std::lround(x)), 0, programs - 1)).c_str()); return;
        case lateFirst + lChannel:
            if (value < 0.5f) std::snprintf(to, size, "ALL");
            else std::snprintf(to, size, "%.0f", x);
            return;
        case lateFirst + lNote:
        case lateFirst + lVelocity: std::snprintf(to, size, "%.0f", x); return;
        default: cell::Processor::paramText(index, value, to, size); return;
        }
    }

    // for the tests
    Record now() const
    {
        Record r;
        std::copy_n(unit->board().ram().begin() + edited, programSize, r.begin());
        return r;
    }
    const Record& target() const { return want; }
    const Record& factory(int p) const { return records[static_cast<std::size_t>(p)]; }
    std::string name(int p) const
    {
        const Record& r = records[static_cast<std::size_t>(p)];
        std::string s(r.begin(), r.begin() + 10);
        s.erase(s.find_last_not_of(' ') + 1);
        for (std::size_t two; (two = s.find("  ")) != std::string::npos;) s.erase(two, 1);
        return s;
    }
    bool working() const { return busy; }
    bool rests() const { return resting; }
    int refused() const { return lost; }
    /// @brief One of the program's values in @p r, raw; -1 when there is none (an effect with fewer).
    static int read(const Record& r, const Place& p)
    {
        const Control& c = *p.control;
        const std::size_t at = static_cast<std::size_t>(p.at);
        if (isSlot(c)) {
            const Slot* s = slotOf(c, r[c.page == 24 ? 38 : 39]);
            if (!s) return -1;
            const std::size_t b = slotAt(c, *s);
            const int x = s->kept == Kept::wide ? r[b] | r[b + 1] << 8 : s->kept == Kept::bit ? r[b] & 1 : s->least < 0 ? static_cast<std::int8_t>(r[b]) : r[b];
            return std::clamp(x - s->least, 0, static_cast<int>(s->most));
        }
        int x = r[at];
        if (c.how == How::bits) x = x >> c.shift & c.most;
        else if (c.how == How::sway) x = (x >> c.shift & 1) == 0 ? 1 : (x >> (c.shift + 4) & 1) != 0 ? 0 : 2;
        else x = (c.least < 0 ? static_cast<std::int8_t>(x) : x) - c.least;
        return std::clamp(x, 0, mostIn(r, p));
    }
    static void write(Record& r, const Place& p, int x)
    {
        const Control& c = *p.control;
        std::uint8_t& to = r[static_cast<std::size_t>(p.at)];
        if (isSlot(c)) {
            const Slot* s = slotOf(c, r[c.page == 24 ? 38 : 39]);
            if (!s) return;
            const std::size_t b = slotAt(c, *s);
            x = std::clamp(x, 0, static_cast<int>(s->most)) + s->least;
            r[b] = static_cast<std::uint8_t>(s->kept == Kept::bit ? (r[b] & 0xFE) | x : x);
            if (s->kept == Kept::wide) r[b + 1] = static_cast<std::uint8_t>(x >> 8);
            if (s->kept == Kept::pair) r[b + 1] = r[b];
            return;
        }
        x = std::clamp(x, 0, mostIn(r, p));
        if (c.how == How::bits) {
            const int on = c.at == 46 && c.most == 1 && c.shift < 4 ? x * 3 : x, mask = c.at == 46 && c.shift < 4 ? 3 : c.most;   // an effect's two sides
            to = static_cast<std::uint8_t>((to & ~(mask << c.shift)) | on << c.shift);
        } else if (c.how == How::sway) {
            to = static_cast<std::uint8_t>((to & ~(0x11 << c.shift)) | (x == 1 ? 0 : x == 2 ? 1 << c.shift : 0x11 << c.shift));
        } else {
            to = static_cast<std::uint8_t>(x + c.least);
        }
    }

private:
    /// @brief From one program to another: out of the edit, the program called up, into the edit.
    enum class Step { playing, called, entering };

    std::vector<std::uint8_t>& memory() { return unit->board().ram(); }
    float late(int l) const { return v[lateFirst + l]; }
    int program() const { return std::clamp(static_cast<int>(std::lround(late(lProgram))), 0, programs - 1); }
    float gainWanted() const { return std::pow(10.0f, v[oLevel] / 20.0f); }
    static std::size_t slotAt(const Control& c, const Slot& s)
    {   // the balances of both effects stand first, two and two; then each one's eight
        const std::size_t e = c.page == 24 ? 0 : 1;
        return s.at < 2 ? 40 + 2 * e + s.at : 40 + 8 * e + s.at;
    }
    static int mostIn(const Record& r, const Place& p) { return p.voice == 0 && p.control->show == Show::wave && r[10] == drums ? kits - 1 : p.control->most; }
    static void slotText(const Slot& s, int raw, char* to, std::size_t size)
    {
        const int is = raw + s.least;
        switch (s.unit) {
        case Unit::number: std::snprintf(to, size, "%d", is); return;
        case Unit::plus: std::snprintf(to, size, is ? "%+d" : "%d", is); return;
        case Unit::percent: std::snprintf(to, size, "%d%%", is); return;
        case Unit::percentSigned: std::snprintf(to, size, is ? "%+d%%" : "%d%%", is); return;
        case Unit::ms: std::snprintf(to, size, "%d ms", is); return;
        case Unit::early: std::snprintf(to, size, "%d ms", 10 * (raw + 10)); return;
        case Unit::db: std::snprintf(to, size, is ? "%+d dB" : "%d dB", is); return;
        case Unit::reverb: std::snprintf(to, size, "%.1f s", 0.2 + 0.1 * raw); return;
        case Unit::speed: {
            const double hz = raw < 100 ? 0.03 * (raw + 1) : raw < 200 ? 3.0 + 0.1 * (raw - 99) : raw - 186.0;
            std::snprintf(to, size, raw < 100 ? "%.2f Hz" : raw < 200 ? "%.1f Hz" : "%.0f Hz", hz);
            return;
        }
        case Unit::wave: std::snprintf(to, size, "%s", raw ? "TRIANGLE" : "SINE"); return;
        case Unit::low: std::snprintf(to, size, "%s", raw == 0 ? "250 Hz" : raw == 1 ? "500 Hz" : "1 kHz"); return;
        case Unit::high: std::snprintf(to, size, "%s", raw == 0 ? "1 kHz" : raw == 1 ? "2 kHz" : "4 kHz"); return;
        case Unit::balance:
            if (raw == 0) std::snprintf(to, size, "DRY");
            else if (raw == s.most) std::snprintf(to, size, "EFFECT");
            else std::snprintf(to, size, "%d : %d", s.most - raw, raw);
            return;
        }
    }
    /// @brief The program with the oscillators and effects chosen: an effect another than its own starts as the OS
    ///        starts it. What a value stands at that is not set. Of two effects that @ref clash one is left out: the
    ///        program's own, or the second.
    Record based() const
    {
        const Record& own = records[static_cast<std::size_t>(program())];
        Record r = own;
        const auto chosen = [&](int place) { return v[programFirst + place] > -0.5f; };
        for (const int i : firsts)
            if (chosen(i)) write(r, places[static_cast<std::size_t>(i)], static_cast<int>(std::lround(v[programFirst + i])));
        if (clash(r[38], r[39])) r[chosen(firsts[2]) && !chosen(firsts[1]) ? 38 : 39] = noEffect;
        for (const Place& p : places)
            if (isSlot(*p.control))
                if (const std::size_t type = p.control->page == 24 ? 38 : 39; r[type] != own[type])
                    if (const Slot* one = slotOf(*p.control, r[type])) write(r, p, one->start);
        return r;
    }
    void silently(double seconds)
    {
        std::array<float, 64> l, r;
        for (int i = static_cast<int>(seconds * rate) / 64 + 1; i > 0; --i) unit->process(l.data(), r.data(), 64);
    }
    void settle()
    {
        for (int i = 0; i < 2000 && pump(0.003); ++i) silently(0.003);
    }
    void wake()
    {
        resting = false;
        still = 0.0;
    }
    template <class... Byte>
    void post(Byte... bytes)   // not worth waking for
    {
        (unit->midiIn(static_cast<std::uint8_t>(bytes)), ...);
    }
    template <class... Byte>
    void send(Byte... bytes)
    {
        post(bytes...);
        wake();
    }
    void quieten()
    {
        send(0xB0, 64, 0);
        for (int k = 0; k < 128; ++k)
            if (keys[static_cast<std::size_t>(k)]) send(0x80, k, 0);
        if (sounding >= 0) send(0x80, sounding, 0);
        send(0xB0, 123, 0);
        keys.fill(0);
        held = 0;
        sounding = -1;
    }
    bool mine(const cell::MidiEvent& e) const
    {
        const int channel = static_cast<int>(std::lround(late(lChannel)));
        return channel == 0 || e.addressed() || (e.bytes[0] & 0x0F) == channel - 1;
    }
    /// @brief A key goes down among @p count events: only that ends the rest.
    void wakeFor(const cell::MidiEvent* events, unsigned int count)
    {
        if (resting && std::any_of(events, events + count, [&](const cell::MidiEvent& e) { return cell::Asleep::plays(e) && mine(e); })) wake();
    }
    void sleepOn(const cell::MidiEvent* events, unsigned int count)
    {
        for (unsigned int i = 0; i < count; ++i)
            if (mine(events[i])) asleep.keep(events[i]);
    }
    void forward(const cell::MidiEvent& e)
    {
        const int kind = e.bytes[0] & 0xF0;
        if (!mine(e)) return;
        if (kind == 0x80 || kind == 0x90) {
            std::uint8_t& down = keys[e.bytes[1] & 127u];
            const bool on = kind == 0x90 && e.bytes[2] > 0;
            if (on != (down != 0)) held += on ? 1 : -1;
            down = on;
            send(kind, e.bytes[1], e.bytes[2]);
        } else if (kind == 0xB0) {
            if (e.bytes[1] == 0 || e.bytes[1] == 32) return;   // the program is the PROGRAM control's
            if (e.bytes[1] >= 120) return quieten();
            post(kind, e.bytes[1], e.bytes[2]);
        } else if (kind == 0xE0) {
            post(kind, e.bytes[1], e.bytes[2]);
        } else if (kind == 0xD0) {
            post(kind, e.bytes[1]);
        }
    }
    /// @brief The joystick, the touch and the button, as MIDI.
    void perform()
    {
        const auto changedTo = [](int& was, int now) { return was == now ? false : (was = now, true); };
        const auto of = [&](int own) { return std::clamp(static_cast<int>(std::lround(v[own] * 127.0f)), 0, 127); };
        const bool hit = late(lHit) > 0.5f;
        if (hit && sounding < 0) wake();
        if (!resting) {   // at rest they are kept where they are, for the next note
            if (changedTo(sentBend, std::clamp(static_cast<int>(std::lround((v[oBend] + 1.0f) * 8192.0f)), 0, 16383))) post(0xE0, sentBend & 127, sentBend >> 7);
            if (changedTo(sentUp, of(oPitchMg))) post(0xB0, 1, sentUp);
            if (changedTo(sentDown, of(oFilterMg))) post(0xB0, 2, sentDown);
            if (changedTo(sentTouch, of(oTouch))) post(0xD0, sentTouch);
        }
        if (hit == (sounding >= 0)) return;
        if (hit) {
            sounding = std::clamp(static_cast<int>(std::lround(late(lNote))), 0, 127);
            send(0x90, sounding, std::clamp(static_cast<int>(std::lround(late(lVelocity))), 1, 127));
        } else {
            send(0x80, sounding, 0);
            sounding = -1;
        }
    }
    void mode(int which) { send(0xF0, 0x42, 0x30, 0x19, 0x4E, which, 0, 0xF7); }
    /// @brief Sends one value, and the next step waits for it to come.
    void edit(int index) { edit(index, read(want, places[static_cast<std::size_t>(index)])); }
    void edit(int index, int raw)
    {
        const Place& p = places[static_cast<std::size_t>(index)];
        const Control& c = *p.control;
        const Slot* s = isSlot(c) ? slotOf(c, want[c.page == 24 ? 38 : 39]) : nullptr;
        const int x = (raw + (s ? s->least : c.least)) & 0x3FFF;   // two's complement
        send(0xF0, 0x42, 0x30, 0x19, 0x41, pageIn(want[10], p.page), s ? s->position : c.position, x & 127, x >> 7, 0xF7);
        asked = index;
        expected = raw;
        waited = 0.0;
    }
    /// @brief Whether the OS's program still differs from the wanted one there; the value is not asked for where the
    ///        mode has no page for it.
    bool differs(const Record& is, int index) const
    {
        const Place& p = places[static_cast<std::size_t>(index)];
        return pageIn(want[10], p.page) >= 0 && read(is, p) != read(want, p);
    }
    /// @brief One step of keeping the OS's program as the controls are, @p seconds on. True while there is work.
    bool pump(double seconds)
    {
        perform();
        waited += seconds;
        const Record is = now();
        if (step == Step::called) {
            if (is != records[static_cast<std::size_t>(loaded)] && waited < 0.5) return true;
            mode(3);
            step = Step::entering;
            waited = 0.0;
            return true;
        }
        if (step == Step::entering) {
            if (waited < 0.13) return true;
            step = Step::playing;
            moved = fresh = true;
        }
        if (program() != loaded) {
            loaded = program();
            mode(2);
            send(0xC0, loaded);
            step = Step::called;
            asked = -1;
            waited = 0.0;
            return true;
        }
        if (moved) {
            moved = false;
            want = based();
            for (int i = 0; i < programCount; ++i)
                if (const float set = v[programFirst + i]; set > -0.5f && std::find(firsts.begin(), firsts.end(), i) == firsts.end()) write(want, places[static_cast<std::size_t>(i)], static_cast<int>(std::lround(set)));
            given.fill(0);
        }
        if (asked >= 0) {   // not there yet: a little longer, then again
            if (read(is, places[static_cast<std::size_t>(asked)]) != expected && waited < 0.15) return true;
            asked = -1;
        }
        // the oscillators first, then which effects: they set others. Then each its turn.
        for (int k = -firstOnes; k < programCount; ++k) {
            const int i = k < 0 ? firsts[static_cast<std::size_t>(k + firstOnes)] : (turn + k) % programCount;
            if (!differs(is, i)) continue;
            std::uint8_t& tries = given[static_cast<std::size_t>(i)];
            if (tries >= 4) continue;
            if (++tries == 4) ++lost;
            if (k >= 0) turn = (i + 1) % programCount;
            if (const int other = i == firsts[1] ? firsts[2] : i == firsts[2] ? firsts[1] : -1; other >= 0) {   // is the other in its way?
                const Place &mine = places[static_cast<std::size_t>(i)], &its = places[static_cast<std::size_t>(other)];
                if (clash(want[static_cast<std::size_t>(mine.at)], is[static_cast<std::size_t>(its.at)])) {
                    --tries;
                    edit(other, noEffect);
                    return true;
                }
            }
            edit(i);
            return true;
        }
        return false;
    }

    static constexpr int firstOnes = 3;
    static constexpr std::array<int, firstOnes> firsts = [] {
        std::array<int, firstOnes> f{};
        for (int i = 0; i < programCount; ++i) {
            const Place& p = places[static_cast<std::size_t>(i)];
            if (p.at == 10 && !isSlot(*p.control)) f[0] = i;
            if (p.at == 38) f[1] = i;
            if (p.at == 39) f[2] = i;
        }
        return f;
    }();

    cell::Asleep asleep;
    std::unique_ptr<korgm1::Machine> unit;
    std::array<Record, programs> records{};
    Record want{};                                   ///< The program as it should be.
    std::array<std::uint8_t, programCount> given{};  ///< How often each value was sent since the last was moved.
    std::array<std::uint8_t, 128> keys{};
    std::array<float, meterCount> m{};
    double rate = 48000.0, waited = 0.0, still = 0.0;
    Step step = Step::playing;
    int loaded = -1, turn = 0, asked = -1, expected = 0, held = 0, sounding = -1, lost = 0;
    int sentBend = 8192, sentUp = 0, sentDown = 0, sentTouch = 0;
    bool moved = true, fresh = false, busy = false, resting = false;
    float smooth = 0.01f, gain = 1.0f;
    float v[valueCount] = {};
};

static_assert(valueCount <= cell::maxParams, "a cell has no more values than that");

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<KorgM1>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
