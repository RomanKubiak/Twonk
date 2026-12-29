/// @file main.cpp
/// @brief virusc: the Access Virus C, as a cell. lemus's model of its board (upstream/, AGPL-3.0, its DSP56300
///        dsp56300's, GPL-3.0) runs Access's own firmware (rom/, not in the repository) on both of its processors.
///
/// The unit's display and knobs are never looked at: a program is called up as over MIDI, and Twonk's controls are
/// sent as an editor would, one parameter at a time, by SysEx; notes held go on sounding. A value left at -1 is as
/// the loaded program has it. The cell reads the program the firmware is editing in its memory, sends only what is
/// to be another there, and looks whether it came: some 10 ms each, so a control turned fast sends its latest
/// value, never a queue of them.
///
/// It is heavy: on the brain a chord takes half a processor, and up to all of it. So no more keys sound at once than
/// KEYS AT ONCE says; and when a block takes nearly the time there is for it, the oldest key goes and the keys let go
/// fade faster, until there is time again. Its blocks are uneven, so each is made after the one before has gone out: a
/// long one borrows from the next. It rests when nothing has
/// sounded for a while.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <memory>
#include <string>
#include <vector>

#include "runtime/Asleep.hpp"
#include "runtime/Cell.hpp"
#include "Controls.hpp"
#include "Describe.hpp"
#include "virusc/core/dac.h"
#include "virusc/core/machine.h"

extern "C" const unsigned char virus_c_rom[];

namespace {

using namespace virusc_cell;

constexpr float quiet = 1e-4f;             ///< -80 dBFS
constexpr float murmur = 1e-3f;            ///< -60 dBFS: some programs' phasers and delays go on under it for ever.
constexpr double restAfter = 2.5;          ///< Seconds quiet: longer than its longest delay.
constexpr double restsAnyhow = 12.0;       ///< Seconds of no more than murmuring.
constexpr double deaf = 9.5;               ///< The firmware takes no MIDI for that long after power-on.
constexpr double clockHolds = 1.0;         ///< Seconds after a MIDI clock's last tick in which the firmware takes no tempo.
constexpr double fullLoad = 0.85;          ///< Of the time there is for a block, over 50 ms.
constexpr double easyLoad = 0.60;          ///< Under this for half a second: the program's own release again.
constexpr int hurriedRelease = 24, releaseAt = 63;
/// @brief Its firmware's DSP programs are compiled as they are first met. These sixteen programs meet nearly all the
///        768 have: played once at the start, nothing is compiled under a player's hands.
constexpr int rehearsal[] = {184, 155, 60, 53, 522, 4, 514, 236, 150, 544, 278, 440, 129, 166, 176, 540};
using Record = std::array<std::uint8_t, programSize>;

double processorTime()
{
    timespec t{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return static_cast<double>(t.tv_sec) + 1e-9 * static_cast<double>(t.tv_nsec);
}

class VirusC final : public cell::Processor {
public:
    VirusC()
    {
        cell::Descriptor d{};
        describe(d);
        for (int i = 0; i < valueCount; ++i) v[i] = d.params[i].def;
        for (std::size_t p = 0; p < records.size(); ++p) std::copy_n(virus_c_rom + romPrograms + p * programSize, programSize, records[p].begin());
        unit = std::make_unique<virusc::Machine>();
        unit->setRom(virus_c_rom, virusc::kRomSize);
        unit->powerOn();
        silently(deaf);
        for (const int p : rehearsal) {
            call(p);
            for (const int k : {48, 60, 67}) send(0x90, k, 100);
            silently(0.3);
            for (const int k : {48, 60, 67}) send(0x80, k, 0);
            silently(0.1);
        }
        call(program());
        silently(1.0);
    }
    void prepare(float sampleRate) override
    {
        if (sampleRate > 0.0f) rate = static_cast<double>(sampleRate);
        for (auto& side : out) virusc::Dac::filter(side, virusc::kSampleRate, rate);
        smooth = static_cast<float>(1.0 - std::exp(-1.0 / (0.005 * rate)));
        reset();
    }
    void reset() override
    {
        quieten();
        for (auto& side : out) side.reset();
        made = due = midiCount = 0;
        gain = gainWanted();
        still = murmurs = load = easy = 0.0;
        resting = false;
    }
    void setParams(const float* values, int count) override
    {
        const bool own = late(lClock) < 0.5f;
        for (int i = 0; i < count && i < valueCount; ++i)
            if (std::isfinite(values[i])) v[i] = values[i];
        moved = true;
        if (!own && late(lClock) < 0.5f) tempoLost = true;
    }
    /// @brief The sound made after the block before; what comes in is for the one made after this (@ref after).
    void process(const cell::Io& io) override
    {
        after();
        const unsigned int n = std::min(io.frames, static_cast<unsigned int>(cell::maxFrames));
        while (made < n) keep(0.0f, 0.0f);
        for (unsigned int i = 0; i < n; ++i, ++taken, --made)
            for (std::size_t c = 0; c < 2; ++c) {
                io.out[c][i] = store[c][taken % storeSize];
                m[mOut] = std::max(m[mOut], std::fabs(io.out[c][i]));
            }
        due = n;
        transport = io.transport;
        midiCount = std::min(io.midiCount, static_cast<unsigned int>(cell::midiSlots));
        std::copy_n(io.midi, midiCount, midi.begin());
    }
    void after() override
    {
        if (due == 0) return;
        const unsigned int n = due;
        due = 0;
        const double begun = processorTime(), length = static_cast<double>(n) / rate;
        wakeFor(midi.data(), midiCount);
        busy = pump(length);
        const float toGain = gainWanted();
        if (resting && !busy) {
            for (unsigned int i = 0; i < n; ++i) keep(0.0f, 0.0f);
            gain = toGain;
            load = 0.0;
            clocked = false;
            sleepOn(midi.data(), midiCount);
            return;
        }
        asleep.tell([&](const cell::MidiEvent& e) { forward(e); });
        // Twonk's tempo as a MIDI clock: a tick each 24th of a beat
        double tick = 2.0 * n, each = 0.0;
        if (late(lClock) > 0.5f && transport.beatsPerFrame > 0.0) {
            const double ticks = transport.beat * 24.0;
            each = 1.0 / (transport.beatsPerFrame * 24.0);
            tick = (std::ceil(ticks) - ticks) * each;
            if (!clocked) unit->midiIn(0xFA);   // a clock that begins without a START keeps the arpeggiator waiting
            clocked = true;
        } else {
            clocked = false;
        }
        float loudest = 0.0f;
        unsigned int e = 0;
        for (unsigned int i = 0; i < n; ++i) {
            for (; e < midiCount && midi[e].frame <= i; ++e) forward(midi[e]);
            for (; static_cast<double>(i) >= tick; tick += each) unit->midiIn(0xF8);
            while (out[0].needsInput()) {
                unit->runFrame();
                out[0].push(unit->left());
                out[1].push(unit->right());
            }
            gain = std::fabs(toGain - gain) < 1e-5f ? toGain : gain + (toGain - gain) * smooth;
            const float l = out[0].pop(), r = out[1].pop();
            loudest = std::max({loudest, std::fabs(l), std::fabs(r)});
            keep(l * gain, r * gain);
        }
        for (; e < midiCount; ++e) forward(midi[e]);
        midiCount = 0;
        const bool idleKeys = held == 0 && !busy;
        still = idleKeys && loudest < quiet ? still + length : 0.0;
        murmurs = idleKeys && loudest < murmur ? murmurs + length : 0.0;
        if (still > restAfter || murmurs > restsAnyhow) resting = true;
        load += (std::min(4.0, (processorTime() - begun) / length) - load) * std::min(1.0, length / 0.05);
        sinceShed += length;
        easy = load < easyLoad ? easy + length : 0.0;
        if (load > fullLoad && sinceShed > 0.15) relieve();
        else if (hurried && easy > 0.5) hurried = false, moved = true;
        m[mKeys] = std::max(m[mKeys], static_cast<float>(held));
        m[mLoad] = std::max(m[mLoad], static_cast<float>(load));
    }
    void readMeters(float* to, int count) override
    {
        if (count < meterCount) return;
        m[mBusy] = calling ? 1.0f : 0.0f;
        std::copy(m.begin(), m.end(), to);
        m.fill(0.0f);
    }
    float stands(int index, float value) const override
    {
        if (value >= 0.0f || index < programFirst || index >= lateFirst) return value;
        return static_cast<float>(read(records[static_cast<std::size_t>(program())], controls[index - programFirst]));
    }
    /// @brief The unit runs on without sound while it has a program or an edit to take in.
    bool idle() override
    {
        busy = pump(0.003);
        if (busy) silently(0.003);
        return busy;
    }
    void paramText(int index, float value, char* to, std::size_t size) const override
    {
        const double x = static_cast<double>(value);
        if (index >= programFirst && index < lateFirst) {
            const Control& c = controls[index - programFirst];
            const int raw = std::clamp(static_cast<int>(std::lround(stands(index, value))), 0, static_cast<int>(c.most)), is = raw + c.least;
            const auto word = [&](const char* w) { std::snprintf(to, size, "%s", w); };
            const auto plain = [&] { std::snprintf(to, size, "%d", is); };
            const auto sign = [&](const char* unit = "") { std::snprintf(to, size, is == 64 ? "%d%s" : "%+d%s", is - 64, unit); };
            static constexpr const char* first[] = {"SINE", "TRIANGLE", "SAW", "SQUARE", "S+H", "S+GLIDE"};
            static constexpr const char* tones[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
            switch (c.show) {
            case Show::number: return plain();
            case Show::one: std::snprintf(to, size, "%d", raw + 1); return;
            case Show::sign: return sign();
            case Show::percent: std::snprintf(to, size, "%.0f%%", raw / 1.27); return;
            case Show::bpm:
                if (late(lClock) > 0.5f) word("TWONK'S");
                else std::snprintf(to, size, "%d BPM", raw + 63);
                return;
            case Show::list: return word(c.names[raw]);
            case Show::shape: return raw == 0 ? word("WAVE") : raw == 64 ? word("SAW") : raw == 127 ? word("PULSE") : sign();
            case Show::wave: return raw < 2 ? word(first[raw]) : void(std::snprintf(to, size, "WAVE %d", raw + 1));
            case Show::wave3: {
                static constexpr const char* own[] = {"OFF", "AS OSC 2", "SAW", "PULSE", "SINE", "TRIANGLE"};
                return raw < 6 ? word(own[raw]) : void(std::snprintf(to, size, "WAVE %d", raw - 3));
            }
            case Show::lfo: return raw < 6 ? word(first[raw]) : void(std::snprintf(to, size, "WAVE %d", raw - 3));
            case Show::pan: std::snprintf(to, size, raw == 64 ? "MIDDLE" : raw < 64 ? "L %d" : "R %d", std::abs(raw - 64)); return;
            case Show::hold: return raw == 64 ? word("STAYS") : void(std::snprintf(to, size, raw < 64 ? "FALLS %d" : "RISES %d", std::abs(raw - 64)));
            case Show::note: std::snprintf(to, size, "%s%d", tones[raw % 12], raw / 12 - 1); return;
            case Show::swing: std::snprintf(to, size, "%.0f%%", 50.0 + 25.0 * raw / 127.0); return;
            case Show::pulse: std::snprintf(to, size, "%.0f%%", 50.0 + 50.0 * raw / 127.0); return;
            case Show::cutoff2: return byteNow(linkAt) ? sign() : plain();
            case Show::depth: return isReverb(byteNow(delayModeAt)) ? word(names::rooms[std::min(raw, 3)]) : plain();
            case Show::damping: return isReverb(byteNow(delayModeAt)) ? plain() : word(names::delayLfo[std::min(raw, 5)]);
            }
            return;
        }
        switch (index) {
        case oLevel: std::snprintf(to, size, "%+.1f dB", x); return;
        case oBend: std::snprintf(to, size, "%+.0f%%", x * 100.0); return;
        case oWheel:
        case oTouch: std::snprintf(to, size, "%.0f%%", x * 100.0); return;
        case lateFirst + lProgram: std::snprintf(to, size, "%s", name(std::clamp(static_cast<int>(std::lround(x)), 0, programs - 1)).c_str()); return;
        case lateFirst + lChannel:
            if (value < 0.5f) std::snprintf(to, size, "ALL");
            else std::snprintf(to, size, "%.0f", x);
            return;
        case lateFirst + lKeys:
        case lateFirst + lNote:
        case lateFirst + lVelocity: std::snprintf(to, size, "%.0f", x); return;
        default: cell::Processor::paramText(index, value, to, size); return;
        }
    }

    // for the tests
    /// @brief The program the firmware is editing.
    Record now() const
    {
        Record r;
        std::copy_n(unit->ram().begin(), programSize, r.begin());
        return r;
    }
    const Record& target() const { return want; }
    const Record& factory(int p) const { return records[static_cast<std::size_t>(p)]; }
    std::string name(int p) const
    {
        const Record& r = records[static_cast<std::size_t>(p)];
        std::string s(r.begin() + nameAt, r.begin() + nameAt + nameLength);
        for (char& c : s)
            if (c < 32 || c > 126) c = ' ';
        s.erase(s.find_last_not_of(' ') + 1);
        s.erase(0, s.find_first_not_of(' '));
        for (std::size_t two; (two = s.find("  ")) != std::string::npos;) s.erase(two, 1);
        return s;
    }
    bool rests() const { return resting; }
    int refused() const { return lost; }
    int keysHeld() const { return held; }
    bool hurries() const { return hurried; }
    /// @brief Too much to do: what sounds already fades faster, and the oldest of the keys goes.
    void relieve()
    {
        if (!hurried) hurried = moved = true;
        if (held > 1) letOldestGo();
        sinceShed = easy = 0.0;
    }
    std::uint64_t framesMissed() const { return unit->framesMissed(); }
    /// @brief One of the program's values in @p r, from 0. The factory programs have an ON as any number but 0.
    static int read(const Record& r, const Control& c)
    {
        const int x = r[static_cast<std::size_t>(byteOf(c))];
        return std::clamp(x - c.least, 0, static_cast<int>(c.most));
    }

private:
    enum Key : std::uint8_t { up, down, pedalled };
    static constexpr std::size_t storeSize = 4 * cell::maxFrames;

    void keep(float l, float r)
    {
        const std::size_t at = (taken + made++) % storeSize;
        store[0][at] = l, store[1][at] = r;
    }

    float late(int l) const { return v[lateFirst + l]; }
    int program() const { return std::clamp(static_cast<int>(std::lround(late(lProgram))), 0, programs - 1); }
    float gainWanted() const { return std::pow(10.0f, v[oLevel] / 20.0f); }
    /// @brief A byte of the program as the controls have it.
    int byteNow(int at) const
    {
        static const std::array<std::int16_t, programSize> which = [] {
            std::array<std::int16_t, programSize> w;
            w.fill(-1);
            for (int i = 0; i < controlCount; ++i) w[static_cast<std::size_t>(byteOf(controls[i]))] = static_cast<std::int16_t>(i);
            return w;
        }();
        const Record& r = records[static_cast<std::size_t>(program())];
        const int i = which[static_cast<std::size_t>(at)];
        if (i < 0) return r[static_cast<std::size_t>(at)];
        const float set = v[programFirst + i];
        return controls[i].least + (set > -0.5f ? static_cast<int>(std::lround(set)) : read(r, controls[i]));
    }
    Record wanted() const
    {
        Record r = records[static_cast<std::size_t>(program())];
        const bool reverb = isReverb(byteNow(delayModeAt));
        for (int i = 0; i < controlCount; ++i) {
            const Control& c = controls[i];
            std::uint8_t& to = r[static_cast<std::size_t>(byteOf(c))];
            if (const float set = v[programFirst + i]; set > -0.5f) to = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(set)), 0, static_cast<int>(c.most)) + c.least);
            if (hurried && byteOf(c) == releaseAt) to = std::min<std::uint8_t>(to, hurriedRelease);
            if (reverb && c.show == Show::depth) to = std::min<std::uint8_t>(to, 3);
        }
        return r;
    }
    void silently(double seconds)
    {
        for (int i = static_cast<int>(seconds * virusc::kSampleRate) + 1; i > 0; --i) {
            unit->runFrame();
            clocked = false;
            if (i % 4096 == 0) cell::alive();
        }
    }
    void wake()
    {
        resting = false;
        still = murmurs = 0.0;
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
    bool hasLoaded(int p) const
    {   // its first five bytes are the performance's: the wheel, the bank...
        const Record& r = records[static_cast<std::size_t>(p)];
        return std::equal(r.begin() + 17, r.begin() + 64, unit->ram().begin() + 17) && std::equal(r.begin() + 67, r.begin() + programSize, unit->ram().begin() + 67);
    }
    void ask(int p) { send(0xB0, 32, 2 + p / bankSize, 0xC0, p % bankSize); }
    /// @brief A program called up at the start, waited for.
    void call(int p)
    {
        for (int tries = 0; tries < 8 && !hasLoaded(p); ++tries) {
            ask(p);
            for (int i = 0; i < 250 && !hasLoaded(p); ++i) silently(0.002);
        }
        silently(0.03);
        loaded = p;
    }

    // ---- the keys
    void release(int k)
    {
        send(0x80, k, 0);
        if (keys[static_cast<std::size_t>(k)] != up) --held;
        keys[static_cast<std::size_t>(k)] = up;
    }
    void letOldestGo()
    {
        int oldest = -1;
        for (int k = 0; k < 128; ++k)
            if (const std::size_t i = static_cast<std::size_t>(k); keys[i] != up && (oldest < 0 || since[i] < since[static_cast<std::size_t>(oldest)])) oldest = k;
        if (oldest >= 0) release(oldest);
    }
    void press(int k, int velocity)
    {
        const std::size_t i = static_cast<std::size_t>(k);
        if (keys[i] != up) release(k);
        const int most = std::clamp(static_cast<int>(std::lround(late(lKeys))), 1, 16);
        while (held >= most) letOldestGo();
        send(0x90, k, velocity);
        keys[i] = down;
        since[i] = ++presses;
        ++held;
    }
    void lift(int k)
    {
        if (keys[static_cast<std::size_t>(k)] != down) return;
        if (pedal) keys[static_cast<std::size_t>(k)] = pedalled;
        else release(k);
    }
    void quieten()
    {
        pedal = false;
        for (int k = 0; k < 128; ++k)
            if (keys[static_cast<std::size_t>(k)] != up) release(k);
        send(0xB0, 123, 0);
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
        const int kind = e.bytes[0] & 0xF0, a = e.bytes[1] & 127, b = e.bytes[2] & 127;
        if (!mine(e)) return;
        if (kind == 0x90 && b > 0) press(a, b);
        else if (kind == 0x80 || kind == 0x90) lift(a);
        else if (kind == 0xE0) post(kind, a, b);
        else if (kind == 0xD0) post(kind, a);
        else if (kind == 0xB0) {
            if (a >= 120) return quieten();
            if (a == 64) {   // here, not there: a key the pedal holds is one of the keys that sound at once
                pedal = b >= 64;
                for (int k = 0; k < 128 && !pedal; ++k)
                    if (keys[static_cast<std::size_t>(k)] == pedalled) release(k);
            } else if ((a >= 1 && a <= 16 && a != 5 && a != 7 && a != 8 && a != 10) || a == 65 || a == 66) {
                post(kind, a, b);   // the others are the program's own values, and the controls'
            }
        }
    }
    /// @brief The wheels, the touch and the button, as MIDI.
    void perform()
    {
        const auto changedTo = [](int& was, int is) { return was == is ? false : (was = is, true); };
        const auto of = [&](int own) { return std::clamp(static_cast<int>(std::lround(v[own] * 127.0f)), 0, 127); };
        const bool hit = late(lHit) > 0.5f;
        if (hit && sounding < 0) wake();
        if (!resting) {   // at rest they are kept where they are, for the next note
            if (changedTo(sentBend, std::clamp(static_cast<int>(std::lround((v[oBend] + 1.0f) * 8192.0f)), 0, 16383))) post(0xE0, sentBend & 127, sentBend >> 7);
            if (changedTo(sentWheel, of(oWheel))) post(0xB0, 1, sentWheel);
            if (changedTo(sentTouch, of(oTouch))) post(0xD0, sentTouch);
        }
        if (hit == (sounding >= 0)) return;
        if (hit) {
            sounding = std::clamp(static_cast<int>(std::lround(late(lNote))), 0, 127);
            press(sounding, std::clamp(static_cast<int>(std::lround(late(lVelocity))), 1, 127));
        } else {
            lift(sounding);
            sounding = -1;
        }
    }

    // ---- the program
    void edit(int index)
    {
        const Control& c = controls[index];
        expected = read(want, c);
        send(0xF0, 0x00, 0x20, 0x33, 0x01, 0x00, 0x70 + c.page, 0x40, c.at, expected + c.least, 0xF7);
        asked = index;
        waited = 0.0;
    }
    /// @brief One step of keeping the unit's program as the controls are, @p seconds on. True while there is work.
    bool pump(double seconds)
    {
        perform();
        waited += seconds;
        unclocked = clocked ? 0.0 : unclocked + seconds;
        if (program() != loaded) {
            loaded = program();
            ask(loaded);
            calling = true;
            asked = -1;
            waited = 0.0;
            return true;
        }
        if (calling) {
            if (!hasLoaded(loaded)) {
                if (waited > 1.0) loaded = -1;   // again
                return true;
            }
            calling = false;
            moved = true;
        }
        if (moved) {
            moved = false;
            want = wanted();
            given.fill(0);
        }
        const Record is = now();
        if (asked >= 0) {   // not there yet: a little longer, then again
            if (read(is, controls[asked]) != expected && waited < 0.15) return true;
            asked = -1;
        }
        for (int k = 0; k < controlCount; ++k) {
            const int i = (turn + k) % controlCount;
            const bool tempo = tempoLost && unclocked > clockHolds && controls[i].show == Show::bpm;   // after a MIDI clock it is the clock's until it is sent
            if (!tempo && read(is, controls[i]) == read(want, controls[i])) continue;
            std::uint8_t& tries = given[static_cast<std::size_t>(i)];
            if (tries >= 4) continue;
            if (++tries == 4) ++lost;
            if (tempo) tempoLost = false;
            turn = (i + 1) % controlCount;
            edit(i);
            return true;
        }
        return tempoLost;
    }

    cell::Asleep asleep;
    std::unique_ptr<virusc::Machine> unit;
    std::array<virusc::Resampler, 2> out;
    std::array<std::array<float, storeSize>, 2> store{};   ///< Made and not yet asked for: @ref made of it, from @ref taken.
    std::size_t taken = 0, made = 0;
    std::array<cell::MidiEvent, cell::midiSlots> midi{};   ///< What the block to make has to play.
    cell::Transport transport{};
    unsigned int due = 0, midiCount = 0;
    std::array<Record, programs> records{};
    Record want{};                                   ///< The program as it should be.
    std::array<std::uint8_t, controlCount> given{};  ///< How often each value was sent since the last was moved.
    std::array<std::uint8_t, 128> keys{};
    std::array<std::uint64_t, 128> since{};
    std::array<float, meterCount> m{};
    std::uint64_t presses = 0;
    double rate = 48000.0, waited = 0.0, still = 0.0, murmurs = 0.0, load = 0.0, sinceShed = 0.0, unclocked = 0.0, easy = 0.0;
    int loaded = -1, turn = 0, asked = -1, expected = 0, held = 0, sounding = -1, lost = 0;
    int sentBend = 8192, sentWheel = 0, sentTouch = 0;
    bool calling = false, moved = true, busy = false, resting = false, pedal = false, tempoLost = false, clocked = false, hurried = false;
    float smooth = 0.01f, gain = 1.0f;
    float v[valueCount] = {};
};

static_assert(valueCount <= cell::maxParams, "a cell has no more values than that");

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<VirusC>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
