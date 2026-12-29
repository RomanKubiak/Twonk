/// @file main.cpp
/// @brief quadraverb: the Alesis QuadraVerb Plus, as a cell. lemus's model of the unit (upstream/,
///        AGPL-3.0) runs Alesis's own firmware (rom/, not in the repository) on its processor and effects
///        chip, between models of its analog stages.
///
/// The unit's display is never drawn: the firmware runs out of sight, and Twonk's own controls reach it as
/// a MIDI editor's would. A value left at -1 is as the loaded program has it; the firmware's edit buffer,
/// read back from its memory, says what that is, and also what still has to be sent. An edit takes the
/// firmware some 28 ms, so a control turned fast sends its latest value, never a queue of them.
///
/// Added for an insert: MIX and LEVEL, DRY (the unit's direct signal shut off, for a bus), HISS (the noise
/// of its parts, off unless asked for), POWER passing the dry sound, performance controls in place of
/// a keyboard for programs that listen to MIDI, and resting on silence.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "runtime/Cell.hpp"
#include "Controls.hpp"
#include "Describe.hpp"
#include "qv/core/unit.h"

extern "C" const unsigned char quadraverb_rom[], quadraverb_rom_end[];

namespace {

using namespace quad;

static_assert(inputUnity == static_cast<float>(qv::Unit::kInputUnity));
constexpr float quiet = 1e-6f;       ///< -120 dBFS

class Quadraverb final : public cell::Processor {
public:
    Quadraverb()
    {
        cell::Descriptor d{};
        describe(d);
        for (int i = 0; i < valueCount; ++i) v[i] = d.params[i].def;
        std::vector<std::uint8_t> rom(quadraverb_rom, quadraverb_rom_end);
        if (!qv::Board::prepareRom(rom)) {
            std::fprintf(stderr, "cell quadraverb: the ROM built in is not a QuadraVerb's\n");
            return;
        }
        unit = std::make_unique<qv::Unit>(std::move(rom));
        // the unit's memory is blank: boot, take the 90 factory programs, and let MIDI edit
        unit->setHiss(false);
        unit->powerOn();
        unit->recallFactoryPrograms();
        press(qv::Unit::kKeyMidi);
        for (int i = 0; i < 8 && line(0).find("SYSEX") == std::string::npos; ++i) press(qv::Unit::kKeyPageUp);
        press(qv::Unit::kKeyValueUp);
        if (line(1).find("ON") == std::string::npos) {
            std::fprintf(stderr, "cell quadraverb: the firmware did not start as expected (%s|%s)\n", line(0).c_str(), line(1).c_str());
            unit.reset();
            return;
        }
        press(qv::Unit::kKeyProgram);
        send({0xC0, startProgram});
        unit->runSilent(0.2);
        loadedProgram = startProgram;
        landed();
    }
    void prepare(float sampleRate) override
    {
        rate = sampleRate > 0.0f ? sampleRate : 48000.0;
        smooth = static_cast<float>(1.0 - std::exp(-1.0 / (0.005 * rate)));
        if (!unit) return;
        unit->prepare(rate);
        // the unit's own direct signal comes 0.28 ms sooner than the latency it names (measured): the dry
        // sound is held to that, so that the two together do not comb
        late.assign(static_cast<std::size_t>(std::max(unit->latency() - static_cast<int>(std::lround(279e-6 * rate)), 1)) * 2, 0.0f);
        settle();
    }
    void reset() override
    {
        if (!unit) return;
        unit->prepare(rate);
        std::fill(late.begin(), late.end(), 0.0f);
        settle();
        phase = Phase::start;   // the program again: the firmware clears the delay memory with it
        wait = 0.0;
    }
    void setParams(const float* values, int count) override
    {
        for (int i = 0; i < count && i < valueCount; ++i)
            if (std::isfinite(values[i])) v[i] = values[i];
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
        if (!unit) {   // no ROM: the dry sound
            for (std::size_t c = 0; c < 2; ++c) std::copy(dry[c].begin(), dry[c].begin() + n, io.out[c]);
            m[mOut] = m[mIn];
            return;
        }
        for (unsigned int i = 0; i < io.midiCount; ++i) forward(io.midi[i]);
        const bool working = busy = pump(static_cast<double>(n) / rate);
        const bool silent = peak < quiet;
        if (resting && silent && !working) {
            for (std::size_t c = 0; c < 2; ++c) std::fill(io.out[c], io.out[c] + n, 0.0f);
            return;
        }
        if (resting) {
            resting = false;
            unit->wake();
        }
        unit->inputPot = static_cast<double>(v[oInput]);
        unit->outputPot = static_cast<double>(v[oOutput]);
        unit->muteDry = value(lDry) < 0.5f;
        if (const bool hiss = value(lHiss) > 0.5f; hiss != unit->hiss()) unit->setHiss(hiss);
        unit->process(dry[0].data(), dry[1].data(), wet[0].data(), wet[1].data(), static_cast<int>(n));
        unit->board().takeMidiOut();   // its MIDI THRU: nobody listens

        // the dry sound as late as the unit is, so that MIX does not comb
        const float toMix = value(lPower) > 0.5f ? std::clamp(v[oMix], 0.0f, 1.0f) : 0.0f;
        const float toGain = value(lPower) > 0.5f ? std::pow(10.0f, v[oLevel] / 20.0f) : 1.0f;
        // the hiss goes with the sound: once the unit has settled on silence it is faded out
        const bool rest = silent && unit->asleep() && !working;
        const float step = rest ? -1.0f / 1024.0f : 1.0f / 32.0f;
        for (unsigned int i = 0; i < n; ++i) {
            mix = std::fabs(toMix - mix) < 1e-5f ? toMix : mix + (toMix - mix) * smooth;
            gain = std::fabs(toGain - gain) < 1e-5f ? toGain : gain + (toGain - gain) * smooth;
            awake = std::clamp(awake + step, 0.0f, 1.0f);
            for (std::size_t c = 0; c < 2; ++c) {
                const float straight = late[at + c];
                late[at + c] = dry[c][i];
                io.out[c][i] = (straight * (1.0f - mix) + wet[c][i] * mix) * gain * awake;
                m[mOut] = std::max(m[mOut], std::fabs(io.out[c][i]));
            }
            at = at + 2 >= late.size() ? 0 : at + 2;
        }
        resting = rest && awake <= 0.0f;
        m[mLeds] = std::max(m[mLeds], static_cast<float>(unit->headroom()));
        if (unit->clip()) m[mClip] = 1.0f;
        if (shape.config == cfgSampling) m[mSampler] = sampler();
    }
    void readMeters(float* to, int count) override
    {
        if (count < meterCount) return;
        m[mBusy] = phase != Phase::steady ? 1.0f : 0.0f;
        std::copy(m.begin(), m.end(), to);
        m.fill(0.0f);
    }
    float stands(int index, float value) const override
    {
        if (value >= 0.0f) return value;
        if (index >= ownFirst && index < lateFirst) return static_cast<float>(hers(index - ownFirst));
        return index == lateFirst + lConfig ? static_cast<float>(own[configAt]) : value;
    }
    /// @brief The firmware runs on without sound while it has a program or an edit to take in.
    bool idle() override
    {
        if (!unit) return false;
        constexpr double step = 0.003;
        busy = pump(step);
        if (busy) unit->runSilent(step);
        return busy;
    }
    bool changed() override
    {
        const bool was = fresh;
        fresh = false;
        return was;
    }
    void paramText(int index, float value, char* out, std::size_t size) const override
    {
        const double x = static_cast<double>(value);
        if (index >= ownFirst && index < lateFirst) {
            const Control& c = controls[index - ownFirst];
            int raw = static_cast<int>(std::lround(stands(index, value)));
            Shape s = wantedShape();
            if (c.at == 0x2A || c.at == 0x2D) raw = std::clamp(raw, 1, longest(s.config, s.delay));
            write(c, raw, s, out, size);
            return;
        }
        switch (index) {
        case oInput: {   // R_b over 1K + R_a, the 10K pot either side of its wiper
            const double g = 10.0 * x / (1.0 + 10.0 * (1.0 - x));
            if (g < 1e-3) std::snprintf(out, size, "OFF");
            else std::snprintf(out, size, "%+.1f dB", 20.0 * std::log10(g));
            return;
        }
        case oOutput: std::snprintf(out, size, "%.1f", x * 10.0); return;
        case oMix:
        case oWheel:
        case oTouch: std::snprintf(out, size, "%.0f%%", x * 100.0); return;
        case oBend: std::snprintf(out, size, "%+.0f%%", x * 100.0); return;
        case oLevel: std::snprintf(out, size, "%+.1f dB", x); return;
        case lateFirst + lProgram: programName(static_cast<int>(std::lround(x)), out, size); return;
        case lateFirst + lConfig: {
            static const char* const names[] = {"QUADMODE", "LEZLIE", "GRAPHIC EQ", "5 BAND EQ", "3 BAND EQ+REV", "RING MOD", "RESONATOR", "SAMPLING"};
            std::snprintf(out, size, "%s", names[std::clamp(static_cast<int>(std::lround(stands(index, value))), 0, configCount - 1)]);
            return;
        }
        case lateFirst + lNote: {
            static const char* const names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
            const int k = static_cast<int>(std::lround(x));
            std::snprintf(out, size, "%s%d", names[k % 12], k / 12 - 1);
            return;
        }
        case lateFirst + lVelocity: std::snprintf(out, size, "%.0f", x); return;
        default: cell::Processor::paramText(index, value, out, size); return;
        }
    }

    /// @brief The firmware's edit buffer, and its display's two lines (the tests read them).
    const std::uint8_t* buffer() const { return const_cast<qv::Unit&>(*unit).board().ram().data() + blockAt; }
    std::string line(int n) const { return const_cast<qv::Unit&>(*unit).board().lcd().text(n); }
    bool runs() const { return unit != nullptr; }
    const Places& where() const { return places; }
    const Shape& now() const { return shape; }
    bool working() const { return busy; }

private:
    enum class Phase { start, program, config, steady };

    float value(int l) const { return v[lateFirst + l]; }
    void press(int key)   // before anything sounds
    {
        unit->board().setKey(key, true);
        unit->runSilent(0.12);
        unit->board().setKey(key, false);
        unit->runSilent(0.15);
    }
    void send(std::initializer_list<int> bytes)
    {
        for (const int b : bytes) unit->board().midiIn(static_cast<std::uint8_t>(b));
        unit->wake();
        resting = false;
    }
    void edit(int function, int page, int x)
    {
        const int low = x & 0xFF, high = (x >> 8) & 0xFF;
        send({0xF0, 0x00, 0x00, 0x0E, 0x02, 0x01, function, page, low >> 1, ((low & 1) << 6) | (high >> 2), (high & 3) << 5, 0xF7});
    }
    template <class Block> static int read(const Block& from, const Control& c)
    {
        return c.bytes == 2 ? from[c.at] * 256 + from[c.at + 1u] : from[c.at];
    }
    void settle()
    {
        mix = value(lPower) > 0.5f ? std::clamp(v[oMix], 0.0f, 1.0f) : 0.0f;
        gain = value(lPower) > 0.5f ? std::pow(10.0f, v[oLevel] / 20.0f) : 1.0f;
        awake = 1.0f;
        resting = false;
        at = 0;
    }
    void programName(int p, char* out, std::size_t size) const
    {
        if (!unit || p < 0 || p >= programs) return;
        const std::uint8_t* from = const_cast<qv::Unit&>(*unit).board().ram().data() + storeAt + 128 * p + 0x6A;
        std::string name(reinterpret_cast<const char*>(from), 14);
        const std::size_t first = name.find_first_not_of(' '), last = name.find_last_not_of(' ');
        name = first == std::string::npos ? "" : name.substr(first, last - first + 1);
        for (char& ch : name)
            if (ch < 0x20 || ch > 0x7E) ch = '-';
        std::snprintf(out, size, "%s", name.c_str());
    }
    /// @brief A control as the program came with it.
    int hers(int control) const { return normal(controls[control], read(own, controls[control]), loadedConfig >= 0 ? loadedConfig : own[configAt]); }
    /// @brief What a control should be: as set, or as the program has it.
    int wanted(int control) const
    {
        const float set = v[ownFirst + control];
        return set > -0.5f ? std::clamp(static_cast<int>(std::lround(set)), 0, static_cast<int>(controls[control].max)) : hers(control);
    }
    int wantedProgram() const { return std::clamp(static_cast<int>(std::lround(value(lProgram))), 0, programs - 1); }
    int wantedConfig() const { return value(lConfig) > -0.5f ? std::clamp(static_cast<int>(std::lround(value(lConfig))), 0, configCount - 1) : -1; }
    Shape wantedShape() const
    {
        static constexpr int reverb = find("rev.type"), delay = find("dly.type"), pitch = find("pch.mode"), chorus = find("pch.chorus"), direct = find("mix.source");
        Shape s;
        s.config = wantedConfig() >= 0 ? wantedConfig() : own[configAt];
        s.reverb = wanted(reverb), s.delay = wanted(delay), s.direct = wanted(direct);
        s.pitch = wanted(s.config == cfgThreeBand ? chorus : pitch);
        return s;
    }
    Shape shapeNow() const
    {
        const std::uint8_t* b = buffer();
        return {b[configAt], b[reverbTypeAt], b[delayTypeAt], b[pitchModeAt], b[directAt]};
    }
    /// @brief A program (and its configuration) is in: what its values are, and which pages they are on.
    void landed()
    {
        std::copy(buffer(), buffer() + blockSize, own.begin());
        shape = shapeNow();
        place(shape, places);
        tried.fill(-1);
        next = 0;
        phase = Phase::steady;
        fresh = true;
        unit->wake();
        resting = false;
    }
    /// @brief One step of keeping the firmware as the controls are, @p seconds on. True while there is work.
    bool pump(double seconds)
    {
        keys(seconds);
        if (wait > 0.0) {
            wait -= seconds;
            // an edit is done as soon as the buffer moves: to its value, or as near as the firmware goes
            if (phase == Phase::steady && pending >= 0 && read(buffer(), controls[pending]) != before) wait = 0.0;
            if (wait > 0.0) return true;
        }
        pending = -1;
        if (phase == Phase::steady && (wantedProgram() != loadedProgram || wantedConfig() != loadedConfig)) phase = Phase::start;
        switch (phase) {
        case Phase::start:
            loadedProgram = wantedProgram();
            loadedConfig = wantedConfig();
            send({0xC0, loadedProgram});
            phase = Phase::program;
            wait = 0.15;   // the firmware's last write to the effects chip comes 90 ms after the message
            return true;
        case Phase::program:
            if (loadedConfig >= 0 && buffer()[configAt] != loadedConfig) {
                edit(fnConfig, 0, loadedConfig);
                phase = Phase::config;
                wait = 0.2;
                return true;
            }
            landed();
            return true;
        case Phase::config: landed(); return true;
        case Phase::steady: break;
        }
        if (perform()) return true;
        if (const Shape s = shapeNow(); !(s == shape)) {   // a type has changed: other pages, and other limits
            shape = s;
            place(shape, places);
            tried.fill(-1);
            fresh = true;
        }
        for (int k = 0; k < places.count; ++k) {
            const int i = (next + k) % places.count;
            const Place& p = places.list[static_cast<std::size_t>(i)];
            const Control& c = controls[p.control];
            const int want = wanted(p.control);
            if (read(buffer(), c) == want || tried[static_cast<std::size_t>(p.control)] == want) continue;   // there, or as near as the firmware goes
            if (p.tap > 0 && buffer()[tapAt] != p.tap - 1) {
                edit(fnDelay, tapPage(), p.tap - 1);
                wait = 0.06;
                next = i;
                return true;
            }
            edit(p.function, p.page, want);
            tried[static_cast<std::size_t>(p.control)] = want;
            pending = p.control;
            before = read(buffer(), c);
            wait = 0.25;   // it never moves when the firmware's limit is where it was
            next = (i + 1) % places.count;
            return true;
        }
        return false;
    }
    int tapPage() const   // the page before the first tap's time
    {
        for (int i = 0; i < places.count; ++i)
            if (places.list[static_cast<std::size_t>(i)].tap > 0) return places.list[static_cast<std::size_t>(i)].page - 1;
        return 0;
    }
    /// @brief The performance controls, as MIDI on channel 1. True when one was sent.
    bool perform()
    {
        const auto moved = [](int& was, int now) { return was == now ? false : (was = now, true); };
        if (moved(sentBend, std::clamp(static_cast<int>(std::lround((v[oBend] + 1.0f) * 8192.0f)), 0, 16383))) {
            send({0xE0, sentBend & 127, sentBend >> 7});
        } else if (moved(sentWheel, std::clamp(static_cast<int>(std::lround(v[oWheel] * 127.0f)), 0, 127))) {
            send({0xB0, 1, sentWheel});
        } else if (moved(sentTouch, std::clamp(static_cast<int>(std::lround(v[oTouch] * 127.0f)), 0, 127))) {
            send({0xD0, sentTouch});
        } else if (const bool hit = value(lHit) > 0.5f; hit != (sounding >= 0)) {
            if (hit) {
                sounding = std::clamp(static_cast<int>(std::lround(value(lNote))), 0, 127);
                send({0x90, sounding, std::clamp(static_cast<int>(std::lround(value(lVelocity))), 1, 127)});
            } else {
                send({0x80, sounding, 0});
                sounding = -1;
            }
        } else {
            return false;
        }
        wait = 0.01;
        return true;
    }
    /// @brief RECORD is the unit's BYPASS key, PLAY / STOP its EQ key; only SAMPLING uses them so.
    void keys(double seconds)
    {
        const int want[2] = {lRecord, lStop}, key[2] = {qv::Unit::kKeyBypass, qv::Unit::kKeyEq};
        for (std::size_t k = 0; k < 2; ++k) {
            const bool on = value(want[k]) > 0.5f;
            if (on && !held[k] && shape.config == cfgSampling && phase == Phase::steady) {
                unit->board().setKey(key[k], true);
                unit->wake();
                resting = false;
                down[k] = 0.12;   // long enough for the firmware's scan, however short the touch
            } else if (down[k] > 0.0 && (down[k] -= seconds) <= 0.0) {
                unit->board().setKey(key[k], false);
            }
            held[k] = on;
        }
    }
    /// @brief What the sampler is at, as the firmware says it: 1 waits for sound, 2 records, 3 plays, 4 stopped.
    float sampler() const
    {
        const std::string says = line(0);
        if (says.find("WAITING") != std::string::npos) return 1.0f;
        if (says.find("SAMPLING..") != std::string::npos) return 2.0f;
        if (says.find("TO STOP") != std::string::npos) return 3.0f;
        return says.find("TO TRIG") != std::string::npos ? 4.0f : 0.0f;
    }
    void forward(const cell::MidiEvent& e)
    {
        const int kind = e.bytes[0] & 0xF0;
        if (kind == 0xD0) send({kind, e.bytes[1]});
        else if (kind == 0x80 || kind == 0x90 || kind == 0xB0 || kind == 0xE0) send({kind, e.bytes[1], e.bytes[2]});
    }

    std::unique_ptr<qv::Unit> unit;
    std::array<std::array<float, cell::maxFrames>, 2> dry{}, wet{};
    std::vector<float> late = std::vector<float>(2, 0.0f);   ///< the dry sound's delay line, left and right in turn
    std::size_t at = 0;
    std::array<std::uint8_t, blockSize> own{};               ///< the edit buffer as the program came
    Places places;
    Shape shape;
    std::array<int, controlCount> tried{};                   ///< the last value sent for each, -1 for none
    Phase phase = Phase::steady;
    double rate = 48000.0, wait = 0.0;
    int loadedProgram = -1, loadedConfig = -1, pending = -1, before = 0, next = 0;
    int sentBend = 8192, sentWheel = 0, sentTouch = 0, sounding = -1;
    std::array<bool, 2> held{};
    std::array<double, 2> down{};
    bool fresh = false, resting = false, busy = false;
    float smooth = 0.01f, mix = 1.0f, gain = 1.0f, awake = 1.0f;
    std::array<float, meterCount> m{};
    float v[valueCount] = {};
};

static_assert(valueCount <= cell::maxParams, "a cell has no more values than that");
static_assert(ownFirst + find("tap8.time") < cell::modParams, "what comes before the taps' levels can be modulated");

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<Quadraverb>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
