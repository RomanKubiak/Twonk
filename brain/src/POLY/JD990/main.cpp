/// @file main.cpp
/// @brief jd990: the Roland JD-990, as a cell. gearmulator's model of the synthesizer (upstream/, GPL-3.0)
///        runs Roland's own firmware (rom/, not in the repository) on its processor, tone generator, filters
///        and two effects chips.
///
/// The instrument's display is never drawn: a program is called up with a MIDI program change, and Twonk's
/// controls are written into the temporary patch as an editor would, with Roland's DT1 messages. A value
/// left at -1 is as the loaded program has it. The cell knows what the firmware's patch holds and sends only
/// what is to be another; an edit takes the firmware some 25 ms, so a control turned fast sends its latest
/// value, never a queue of them.
///
/// It stands in a strip as an insert: what comes in passes by at INPUT LEVEL, or goes INTO the JD's EFFECTS,
/// which then have it to themselves. It rests when nothing has sounded for a while.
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
#include "Waves.hpp"
#include "jade/jadeLib/firmwareHacks.h"
#include "jade/jadeLib/jade.h"
#include "jade/jadeLib/jadePresetDecoder.h"
#include "jade/jadeLib/jadeSysex.h"

extern "C" const unsigned char jd990_firmware[], jd990_firmware_end[], jd990_waves[], jd990_waves_end[];

namespace {

using namespace jd;

constexpr double unitRate = 44100.0;
constexpr float quiet = 2e-4f;           ///< -74 dBFS: what the instrument makes of silence is under it
constexpr double restAfter = 6.0;        ///< Seconds of that, longer than a tone can wait for its key's release.
using Record = std::array<std::uint8_t, patchSize>;

class Jd990 final : public cell::Processor {
public:
    Jd990()
    {
        cell::Descriptor d{};
        describe(d);
        for (int i = 0; i < valueCount; ++i) v[i] = d.params[i].def;
        const jadeLib::Rom rom(std::vector<std::uint8_t>(jd990_firmware, jd990_firmware_end), "jd990");
        if (!rom.isValid()) {
            std::fprintf(stderr, "cell jd990: the firmware built in is not a JD-990's v1.05\n");
            return;
        }
        for (int p = 0; p < patches; ++p) records[static_cast<std::size_t>(p)] = factory(rom.getData(), p);
        const Waves waves = wavesOf(jd990_waves, static_cast<std::size_t>(jd990_waves_end - jd990_waves));
        waveSet = waves.count;
        unit = std::make_unique<jadeLib::Jade>(rom.getData(), waves.memory);
        if (!unit->isValid()) {
            std::fprintf(stderr, "cell jd990: the instrument did not start\n");
            unit.reset();
            return;
        }
        silently(0.3);
        while (pump(0.003)) silently(0.003);
    }
    void prepare(float sampleRate) override
    {
        rate = sampleRate > 0.0f ? sampleRate : unitRate;
        smooth = static_cast<float>(1.0 - std::exp(-1.0 / (0.005 * rate)));
        reset();
    }
    void reset() override
    {
        if (unit) quieten();
        for (auto& c : heard) c.fill(0.0f);
        between = 0.0;
        gain = gainWanted();
        thru = thruWanted();
        awake = 1.0f;
        still = 0.0;
        resting = false;
    }
    void setParams(const float* values, int count) override
    {
        for (int i = 0; i < count && i < valueCount; ++i)
            if (std::isfinite(values[i])) v[i] = values[i];
        moved = true;
    }
    void process(const cell::Io& io) override
    {
        const unsigned int n = std::min(io.frames, static_cast<unsigned int>(cell::maxFrames));
        float peak = 0.0f;
        for (unsigned int i = 0; i < n; ++i)
            for (std::size_t c = 0; c < 2; ++c) {
                const float x = std::isfinite(io.in[c][i]) ? io.in[c][i] : 0.0f;
                dry[c][i] = x;
                peak = std::max(peak, std::fabs(x));
            }
        m[mIn] = std::max(m[mIn], peak);
        const bool on = unit && late(lPower) > 0.5f, effects = late(lInput) > 0.5f;
        if (unit && effects != through) {   // the effects' input is two of the voices: nothing plays meanwhile
            quieten();
            through = effects;
            unit->setAudioInputEnabled(through);
            wake();
        }
        if (unit && !on && powered) quieten();
        powered = on;
        if (on && !through) wakeFor(io.midi, io.midiCount);
        busy = unit && pump(static_cast<double>(n) / rate);
        if (on && through && peak > quiet) wake();
        const float toGain = gainWanted(), toThru = thruWanted();
        if (!on || (resting && !busy)) {
            for (unsigned int i = 0; i < n; ++i) {
                near(thru, toThru);
                for (std::size_t c = 0; c < 2; ++c) out(io, c, i, dry[c][i] * thru);
            }
            gain = toGain;
            if (on && !through) sleepOn(io.midi, io.midiCount);
            if (busy) silently(static_cast<double>(n) / rate);   // switched off, it still takes in what is set
            return;
        }
        asleep.tell([&](const cell::MidiEvent& e) { forward(e); });
        unit->setAnalogEmulation(late(lAnalog) > 0.5f);
        const bool rest = still > restAfter && !busy;
        const float fade = rest ? -1.0f / 1024.0f : 1.0f / 32.0f;
        const double step = unitRate / rate;
        float loudest = 0.0f;
        unsigned int next = 0;
        for (unsigned int i = 0; i < n; ++i) {
            for (; next < io.midiCount && io.midi[next].frame <= i; ++next) forward(io.midi[next]);
            std::array<float, 2> x{};
            if (step == 1.0) {
                x = render(i);
            } else {   // another rate than its own: read between its samples
                for (between += step; between >= 1.0; between -= 1.0) {
                    const std::array<float, 2> now = render(i);
                    for (std::size_t c = 0; c < 2; ++c) heard[c] = {heard[c][1], heard[c][2], heard[c][3], now[c]};
                }
                const float t = static_cast<float>(between);
                for (std::size_t c = 0; c < 2; ++c) {
                    const auto& h = heard[c];
                    const float a = 0.5f * (h[3] - h[0]) + 1.5f * (h[1] - h[2]), b = h[0] - 2.5f * h[1] + 2.0f * h[2] - 0.5f * h[3];
                    x[c] = ((a * t + b) * t + 0.5f * (h[2] - h[0])) * t + h[1];
                }
            }
            near(gain, toGain), near(thru, toThru);
            awake = std::clamp(awake + fade, 0.0f, 1.0f);
            for (std::size_t c = 0; c < 2; ++c) {
                loudest = std::max(loudest, std::fabs(x[c]));
                out(io, c, i, x[c] * gain * awake + dry[c][i] * thru);
            }
        }
        for (; next < io.midiCount; ++next) forward(io.midi[next]);
        still = loudest < quiet && held == 0 && sounding < 0 ? still + static_cast<double>(n) / rate : 0.0;
        if (rest && awake <= 0.0f) resting = true;
        m[mVoices] = std::max(m[mVoices], loudest < quiet ? 0.0f : static_cast<float>(__builtin_popcount(unit->ep().activeMask() & 0xFFFFFF)));
    }
    void readMeters(float* to, int count) override
    {
        if (count < meterCount) return;
        m[mBusy] = loading ? 1.0f : 0.0f;
        m[mWaves] = static_cast<float>(waveSet);
        std::copy(m.begin(), m.end(), to);
        m.fill(0.0f);
    }
    float stands(int index, float value) const override
    {
        if (value >= 0.0f || index < patchFirst || index >= lateFirst) return value;
        return static_cast<float>(read(records[static_cast<std::size_t>(program())], places[static_cast<std::size_t>(index - patchFirst)]));
    }
    /// @brief The firmware runs on without sound while it has a program or an edit to take in.
    bool idle() override
    {
        if (!unit) return false;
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
        if (index >= patchFirst && index < lateFirst) {
            const Place& p = places[static_cast<std::size_t>(index - patchFirst)];
            const Control& c = *p.control;
            const int raw = std::clamp(static_cast<int>(std::lround(stands(index, value))), 0, c.max);
            switch (c.show) {
            case Show::number: std::snprintf(to, size, "%d", raw); return;
            case Show::list: std::snprintf(to, size, "%s", c.text.names[raw]); return;
            case Show::signed50: std::snprintf(to, size, "%+d", raw - 50); return;
            case Show::signed48: std::snprintf(to, size, "%+d", raw - 48); return;
            case Show::signed12: std::snprintf(to, size, "%+d", raw - 12); return;
            case Show::signed10: std::snprintf(to, size, "%+d", raw - 10); return;
            case Show::wave: std::snprintf(to, size, "%s", waveNames[raw]); return;
            }
            return;
        }
        switch (index) {
        case oLevel: std::snprintf(to, size, "%+.1f dB", x); return;
        case oBend: std::snprintf(to, size, "%+.0f%%", x * 100.0); return;
        case oWheel:
        case oTouch:
        case lateFirst + lThru: std::snprintf(to, size, "%.0f%%", x * 100.0); return;
        case lateFirst + lProgram: {
            const Record& r = records[static_cast<std::size_t>(std::clamp(static_cast<int>(std::lround(x)), 0, patches - 1))];
            std::string name(r.begin(), r.begin() + 16);
            name.erase(name.find_last_not_of(' ') + 1);
            std::snprintf(to, size, "%s", name.c_str());
            return;
        }
        case lateFirst + lChannel:
            if (value < 0.5f) std::snprintf(to, size, "ALL");
            else std::snprintf(to, size, "%.0f", x);
            return;
        case lateFirst + lNote: std::snprintf(to, size, "%s", noteNameNames[std::clamp(static_cast<int>(std::lround(x)), 0, 127)]); return;
        case lateFirst + lVelocity: std::snprintf(to, size, "%.0f", x); return;
        default: cell::Processor::paramText(index, value, to, size); return;
        }
    }

    /// @brief For the tests: the firmware's own copy of the patch, and what it is to be.
    bool memory(Record& r) const
    {
        std::vector<std::uint8_t> now;
        if (!unit || !jadeLib::fw::readTempPatch(unit->sram(), now) || now.size() != r.size()) return false;
        std::copy(now.begin(), now.end(), r.begin());
        return true;
    }
    const Record& target() const { return want; }
    const Record& patch(int p) const { return records[static_cast<std::size_t>(p)]; }
    bool runs() const { return unit != nullptr; }
    bool working() const { return busy; }
    bool rests() const { return resting; }
    int waves() const { return waveSet; }

private:
    float late(int l) const { return v[lateFirst + l]; }
    int program() const { return std::clamp(static_cast<int>(std::lround(late(lProgram))), 0, patches - 1); }
    float gainWanted() const { return late(lPower) > 0.5f ? std::pow(10.0f, v[oLevel] / 20.0f) : 0.0f; }
    /// @brief What comes in is heard past the instrument unless it is in its effects.
    float thruWanted() const { return late(lPower) < 0.5f || !unit ? 1.0f : late(lInput) > 0.5f ? 0.0f : std::clamp(late(lThru), 0.0f, 1.0f); }
    void near(float& x, float to) const { x = std::fabs(to - x) < 1e-5f ? to : x + (to - x) * smooth; }
    void out(const cell::Io& io, std::size_t c, unsigned int i, float x)
    {
        io.out[c][i] = x;
        m[mOut] = std::max(m[mOut], std::fabs(x));
    }
    static int read(const Record& r, const Place& p)
    {
        const std::size_t at = static_cast<std::size_t>(p.at);
        const int x = p.control->bytes() == 2 ? r[at] * 128 + r[at + 1] : r[at];
        return std::min(x, p.control->max);
    }
    static Record factory(const std::vector<std::uint8_t>& rom, int p)
    {
        Record r{};
        const auto dump = jadeLib::decodePresetPatch(rom, static_cast<jadeLib::PresetBank>(p / 64), static_cast<std::uint32_t>(p % 64));
        // F0 41 device 57 12, four of address, the data, a checksum, F7: and again
        for (std::size_t i = 0; i + 11 < dump.size();) {
            std::size_t end = i;
            while (end < dump.size() && dump[end] != 0xF7) ++end;
            std::size_t at = static_cast<std::size_t>(dump[i + 7]) * 128u + dump[i + 8];
            for (std::size_t k = i + 9; k + 1 < end && at < r.size(); ++k) r[at++] = dump[k];
            i = end + 1;
        }
        return r;
    }
    std::array<float, 2> render(unsigned int i)
    {
        float scale = 1.0f / 131072.0f;
        if (through) {
            const auto word = [](float x) { return static_cast<std::int32_t>(std::clamp(x * jadeLib::g_inputScale, -8388608.0f, 8388607.0f)); };
            unit->setInput({word(dry[0][i]), word(dry[1][i])});
            scale *= jadeLib::g_inputMakeupGain;
        }
        const auto s = unit->renderSample();
        return {static_cast<float>(s.first) * scale, static_cast<float>(s.second) * scale};
    }
    void silently(double seconds)
    {
        if (through) unit->setInput({0, 0});
        for (int i = static_cast<int>(seconds * unitRate); i > 0; --i) unit->renderSample();
    }
    void wake()
    {
        resting = false;
        still = 0.0;
    }
    /// @brief A short message, on the one channel the firmware listens to.
    void send(int status, int a, int b)
    {
        unit->addMidiEvent(synthLib::SMidiEvent(synthLib::MidiEventSource::Host, static_cast<std::uint8_t>(status), static_cast<std::uint8_t>(a), static_cast<std::uint8_t>(b)));
        if (status < 0xA0) wake();   // a key; the wheels and the touch are not worth it
    }
    void write(int at, int count)
    {
        synthLib::SMidiEvent e(synthLib::MidiEventSource::Host);
        e.sysex = jadeLib::sysex::buildDT1(jadeLib::sysex::makeAddress(jadeLib::sysex::AreaTempPatch, 0, static_cast<std::uint8_t>(at >> 7), static_cast<std::uint8_t>(at & 127)),
                                           want.data() + at, static_cast<std::size_t>(count));
        wait = static_cast<double>(e.sysex.size()) * 10.0 / 31250.0 + 0.002;   // the time it takes on the cable
        unit->addMidiEvent(e);
    }
    void quieten()   // every note and pedal let go, and no tails
    {
        send(0xB0, 64, 0);
        send(0xB0, 123, 0);
        send(0xB0, 120, 0);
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
        if (through || !powered || !mine(e)) return;
        if (kind == 0x80 || kind == 0x90) {
            std::uint8_t& down = keys[e.bytes[1] & 127u];
            const bool on = kind == 0x90 && e.bytes[2] > 0;
            if (on != (down != 0)) held += on ? 1 : -1;
            down = on;
        } else if (kind == 0xB0 && e.bytes[1] >= 120) {
            keys.fill(0);
            held = 0;
        } else if (kind == 0xB0 && (e.bytes[1] == 0 || e.bytes[1] == 32)) {
            return;   // the program is the PROGRAM control's
        }
        if (kind == 0x80 || kind == 0x90 || kind == 0xB0 || kind == 0xE0) send(kind, e.bytes[1], e.bytes[2]);
        else if (kind == 0xD0) send(kind, e.bytes[1], 0);
    }
    /// @brief The performance controls, as MIDI.
    void perform()
    {
        const auto changedTo = [](int& was, int now) { return was == now ? false : (was = now, true); };
        const bool hit = late(lHit) > 0.5f && powered && !through;
        if (hit && sounding < 0) wake();
        if (!resting) {   // at rest they are kept where they are, for the next note
            if (changedTo(sentBend, std::clamp(static_cast<int>(std::lround((v[oBend] + 1.0f) * 8192.0f)), 0, 16383))) send(0xE0, sentBend & 127, sentBend >> 7);
            if (changedTo(sentWheel, std::clamp(static_cast<int>(std::lround(v[oWheel] * 127.0f)), 0, 127))) send(0xB0, 1, sentWheel);
            if (changedTo(sentTouch, std::clamp(static_cast<int>(std::lround(v[oTouch] * 127.0f)), 0, 127))) send(0xD0, sentTouch, 0);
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
    /// @brief One step of keeping the firmware's patch as the controls are, @p seconds on. True while there is work.
    bool pump(double seconds)
    {
        perform();
        if (wait > 0.0) {
            wait -= seconds;
            return true;
        }
        if (!unit->firmwareDigested()) return true;
        if (loading) {
            // loaded: its memory has the whole program, unless the firmware is busy with many notes
            loading = (!memory(has) || has != records[static_cast<std::size_t>(loaded)]) && (loadingFor += seconds) < 0.3;
            if (loading) return true;
            memory(has);
            moved = fresh = true;
        }
        if (moved) {
            moved = false;
            checks = 2;
            want = records[static_cast<std::size_t>(program())];
            for (int i = 0; i < patchCount; ++i) {
                const float set = v[patchFirst + i];
                if (!(set > -0.5f)) continue;
                const Place& p = places[static_cast<std::size_t>(i)];
                const int x = std::clamp(static_cast<int>(std::lround(set)), 0, p.control->max);
                const std::size_t at = static_cast<std::size_t>(p.at);
                if (p.control->bytes() == 2) want[at] = static_cast<std::uint8_t>(x >> 7), want[at + 1] = x & 127;
                else want[at] = static_cast<std::uint8_t>(x);
            }
        }
        if (program() != loaded) {
            loaded = program();
            send(0xB0, 0, loaded < 64 ? 80 : 81);   // INTERNAL, or the two PRESET banks as one of 128
            send(0xB0, 32, 0);
            send(0xC0, loaded < 64 ? loaded : loaded - 64, 0);
            loading = true;
            loadingFor = 0.0;
            wait = 0.01;
            return true;
        }
        // the first bytes that differ from where the last edit ended, so that every control gets its turn: a
        // short run, for a note must not wait behind it on the cable, or a long one when there is much to say
        int different = 0;
        for (std::size_t i = 0; i < want.size(); ++i) different += want[i] != has[i];
        if (different == 0) {   // all sent: is it all there? The firmware keeps a value from where it cannot be
            if (checks == 0 || !memory(is) || is == has) return checks = 0, false;
            --checks;
            has = is;
            return true;
        }
        const int longest = different > 40 ? 128 : 16;
        int from = turn;
        while (want[static_cast<std::size_t>(from)] == has[static_cast<std::size_t>(from)]) from = (from + 1) % patchSize;
        // a value of two bytes goes whole
        for (const Place& p : places)
            if (p.control->bytes() == 2 && p.at + 1 == from) from = p.at;
        int to = from + 1;
        for (int i = from + 1; i < std::min(patchSize, from + longest); ++i)
            if (want[static_cast<std::size_t>(i)] != has[static_cast<std::size_t>(i)]) to = i + 1;
        for (const Place& p : places)
            if (p.control->bytes() == 2 && p.at + 1 == to) to = p.at + 2;
        write(from, to - from);
        std::copy(want.begin() + from, want.begin() + to, has.begin() + from);
        turn = to % patchSize;
        return true;
    }

    std::unique_ptr<jadeLib::Jade> unit;
    std::array<Record, patches> records{};                  ///< The programs, as the firmware's memory has them once loaded.
    Record want{}, has{}, is{};                              ///< The patch as it should be, as it was sent, as it was read back.
    std::array<std::array<float, cell::maxFrames>, 2> dry{};
    std::array<std::array<float, 4>, 2> heard{};             ///< Its last four samples, for another rate than 44.1 kHz.
    std::array<std::uint8_t, 128> keys{};
    std::array<float, meterCount> m{};
    double rate = unitRate, between = 0.0, wait = 0.0, loadingFor = 0.0, still = 0.0;
    int waveSet = 0, loaded = -1, turn = 0, checks = 0, held = 0, sounding = -1;
    int sentBend = 8192, sentWheel = 0, sentTouch = 0;
    cell::Asleep asleep;
    bool moved = true, fresh = false, loading = false, busy = false, resting = false, through = false, powered = true;
    float smooth = 0.01f, gain = 1.0f, thru = 1.0f, awake = 1.0f;
    float v[valueCount] = {};
};

static_assert(valueCount <= cell::maxParams, "a cell has no more values than that");

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Jd990>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
