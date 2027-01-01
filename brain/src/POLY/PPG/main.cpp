/// @file main.cpp
/// @brief ppg: the PPG Wave 2.3, as a cell. Its own software (rom/, not in the repository) runs on a 6809 (Board.hpp),
///        makes the wavetables and sets the sixteen oscillators and the voices' control voltages; the filters and
///        amplifiers behind them are modelled (Analogue.hpp).
///
/// Notes go to the software as MIDI. A program is put into its battery memory and called up; a value turned after that
/// is written where the software keeps the values of the sound it plays, as its panel does, so notes held go on. Only
/// another wavetable has the program called up again: the software takes two seconds to make one, its processor then
/// runs faster. A value left at -1 is as the program has it. It rests when nothing has sounded for a while.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>

#include "runtime/Asleep.hpp"
#include "runtime/Cell.hpp"
#include "Analogue.hpp"
#include "Describe.hpp"

extern "C" const unsigned char ppg_rom[], ppg_sounds[];

namespace {

using namespace ppg;
using Record = std::array<std::uint8_t, programSize>;
using Values = std::array<int, fieldCount>;

constexpr int landscape = 32;   ///< Points of each wave in the picture of the table: sixteen waves a trace.

/// @brief The factory sounds are on their way as MIDI: two halves of a byte each, behind F0 29 01 0D.
Record factory(int p)
{
    const unsigned char* from = ppg_sounds + 128 + 4 + 2 * p * programSize;
    Record r;
    for (std::size_t i = 0; i < r.size(); ++i) r[i] = static_cast<std::uint8_t>(from[2 * i] << 4 | (from[2 * i + 1] & 15));
    return r;
}
template <class Visit>   // visit(place, bit it starts at)
void packed(Visit&& visit)
{
    int bit = 15;
    for (const Packed& p : packing) visit(p, bit), bit += p.bits;
}
int bitsAt(const Record& r, int bit, int count)
{
    int x = 0;
    for (int i = 0; i < count; ++i) x |= (r[static_cast<std::size_t>(bit + i) / 8] >> ((bit + i) & 7) & 1) << i;
    return x;
}
int whereIs(const Field& f, int& most)   // of the field, in the record
{
    int at = -1;
    packed([&](const Packed& p, int bit) {
        if (p.at == f.at) at = bit + f.shift;
    });
    most = 0;
    while ((1 << most) <= f.most) ++most;
    return at;
}
int read(const Record& r, int i)
{
    if (i == tableField) return r[0] & 31;
    if (i == keysField) return std::min(r[0] >> 5, 3);
    int bits = 0;
    const int at = whereIs(fields[static_cast<std::size_t>(i)], bits);
    return bitsAt(r, at, bits);
}
void write(Record& r, int i, int x)
{
    if (i == tableField) return void(r[0] = static_cast<std::uint8_t>((r[0] & 0xE0) | (x & 31)));
    if (i == keysField) return void(r[0] = static_cast<std::uint8_t>((r[0] & 31) | x << 5));
    int bits = 0;
    const int at = whereIs(fields[static_cast<std::size_t>(i)], bits);
    for (int b = 0; b < bits; ++b) {
        std::uint8_t& to = r[static_cast<std::size_t>(at + b) / 8];
        const int mask = 1 << ((at + b) & 7);
        to = static_cast<std::uint8_t>((to & ~mask) | (x >> b & 1 ? mask : 0));
    }
}

class PpgWave final : public cell::Processor {
public:
    PpgWave() : board(ppg_rom)
    {
        cell::Descriptor d{};
        describe(d);
        for (int i = 0; i < valueCount; ++i) v[i] = d.params[i].def;
        for (int p = 0; p < soundCount; ++p) records[static_cast<std::size_t>(p)] = factory(p);
        std::array<std::uint8_t, programs * programSize> bank;
        for (std::size_t p = 0; p < soundCount; ++p) std::copy(records[p].begin(), records[p].end(), bank.begin() + static_cast<std::ptrdiff_t>(p * programSize));
        board.boot(bank.data());
        Record upper = records[0];
        write(upper, tableField, upperTable);
        call(upper);   // the upper waves, which stay
        settle();
        pump();
        settle();
        analogue.prepare(rate);
    }
    void prepare(float sampleRate) override
    {
        if (sampleRate > 0.0f) rate = static_cast<double>(sampleRate);
        smooth = static_cast<float>(1.0 - std::exp(-1.0 / (0.005 * rate)));
        analogue.prepare(rate);
        reset();
    }
    void reset() override
    {
        quieten();
        analogue.reset();
        gain = gainWanted();
        still = 0.0;
        resting = false;
    }
    void setParams(const float* values, int count) override
    {
        const int was = program();
        for (int i = 0; i < count && i < valueCount; ++i)
            if (std::isfinite(values[i])) v[i] = values[i];
        moved = true;
        if (program() != was) fresh = true;
    }
    void process(const cell::Io& io) override
    {
        const unsigned int n = std::min(io.frames, static_cast<unsigned int>(cell::maxFrames));
        wakeFor(io.midi, io.midiCount);
        pump();   // first: what is struck now has the new sound
        perform();
        if (resting && !busy) {
            for (std::size_t c = 0; c < 2; ++c) std::fill_n(io.out[c], n, 0.0f);
            gain = gainWanted();
            sleepOn(io.midi, io.midiCount);
            return;
        }
        asleep.tell([&](const cell::MidiEvent& e) { forward(e); });
        V left, right;
        sides(left, right);
        const double tune = std::exp2(static_cast<double>(v[oTune]) / 1200.0) * trim;
        unsigned int at = 0;
        for (unsigned int e = 0; e <= io.midiCount; ++e) {
            const unsigned int to = e < io.midiCount ? std::clamp(io.midi[e].frame, at, n) : n;
            while (at < to) {
                const unsigned int part = std::min(to - at, 16u);
                advance(static_cast<double>(part) / rate);
                analogue.run(board, io.out[0] + at, io.out[1] + at, static_cast<int>(part), tune, left, right);
                at += part;
            }
            if (e < io.midiCount) forward(io.midi[e]);
        }
        const float toGain = gainWanted();
        float loudest = 0.0f;
        for (unsigned int i = 0; i < n; ++i) {
            gain = std::fabs(toGain - gain) < 1e-6f ? toGain : gain + (toGain - gain) * smooth;
            for (std::size_t c = 0; c < 2; ++c) {
                io.out[c][i] *= gain;
                loudest = std::max(loudest, std::fabs(io.out[c][i]));
            }
        }
        out = std::max(out, loudest);
        picture(static_cast<double>(n) / rate);
        still = loudest < 1e-5f && held == 0 && sounding < 0 && !busy && analogue.heard(board) == 0 ? still + static_cast<double>(n) / rate : 0.0;
        if (still > 1.0) resting = true;
    }
    void readMeters(float* to, int count) override
    {
        if (count < meterCount) return;
        to[mOut] = out, out = 0.0f;
        to[mBusy] = busy ? 1.0f : 0.0f;
        for (int i = 0; i < voiceCount; ++i) {
            const auto wave = [&](const Oscillator& o) { return o.on ? static_cast<float>(1 + (o.position & 127)) / 128.0f : 0.0f; };
            to[mVoice + i] = resting ? 0.0f : analogue.amplitude(i);
            to[mWave + i] = wave(board.osc[static_cast<std::size_t>(i)]);
            to[mSub + i] = wave(board.osc[static_cast<std::size_t>(i + 8)]);
            to[mCorner + i] = analogue.corner(i);
        }
    }
    float stands(int index, float value) const override
    {
        if (value >= 0.0f || index < programFirst || index >= lateFirst) return value;
        return static_cast<float>(read(records[static_cast<std::size_t>(program())], index - programFirst));
    }
    /// @brief The software runs on without sound while it makes a wavetable.
    bool idle() override
    {
        pump();
        if (busy) board.run(0.05), waited += 0.05, finished();
        landscapes();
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
        if (index >= programFirst && index < lateFirst) return fieldText(index - programFirst, static_cast<int>(std::lround(stands(index, value))), to, size);
        switch (index) {
        case oLevel: std::snprintf(to, size, "%+.1f dB", x); return;
        case oBend: std::snprintf(to, size, "%+.0f%%", x * 100.0); return;
        case oWheel:
        case oTouch:
        case oSpread: std::snprintf(to, size, "%.0f%%", x * 100.0); return;
        case oTune: std::snprintf(to, size, "%+.0f CENT", x); return;
        case lProgram: std::snprintf(to, size, "%02d", program()); return;
        case lOctave: std::snprintf(to, size, "%+.0f", x); return;
        case lChannel:
            if (value < 0.5f) std::snprintf(to, size, "ALL");
            else std::snprintf(to, size, "%.0f", x);
            return;
        case lNote:
        case lVelocity: std::snprintf(to, size, "%.0f", x); return;
        default: cell::Processor::paramText(index, value, to, size); return;
        }
    }

    // for the tests
    const Record& sound(int p) const { return records[static_cast<std::size_t>(p)]; }
    Board& machine() { return board; }
    bool working() const { return busy; }
    bool rests() const { return resting; }
    Values wants() const { return wanted(); }

private:
    static constexpr int upperTable = 30, slot = 1;
    static constexpr double trim = 1.0;                ///< From what TTUNE can do to 440 Hz.
    static constexpr double hurry = 16.0;              ///< Times its own speed while it makes a wavetable.
    static constexpr float scale = 0.3f;               ///< One voice's loudest against the output's.

    int late(int l) const { return static_cast<int>(std::lround(v[l])); }
    int program() const { return std::clamp(late(lProgram), 0, soundCount - 1); }
    float gainWanted() const { return scale * std::pow(10.0f, v[oLevel] / 20.0f); }

    static void fieldText(int i, int x, char* to, std::size_t size)
    {
        const Field& f = fields[static_cast<std::size_t>(i)];
        const auto one = [&](std::initializer_list<const char*> names) { std::snprintf(to, size, "%s", names.begin()[std::clamp(x, 0, static_cast<int>(names.size()) - 1)]); };
        switch (f.at) {
        case 0x42:
            if (x == upperTable) std::snprintf(to, size, "30 UPPER");
            else if (x == 31) std::snprintf(to, size, "31 SAMPLES");
            else std::snprintf(to, size, "%d", x);
            return;
        case 0x2D: one({"POLY 8X1", "QUAD 4X2", "DUO 2X4", "MONO 1X8"}); return;
        case 0x112:
        case 0x126:
            if (x < 60) std::snprintf(to, size, "%d", x);
            else x -= 60, one({"60 TRIANGLE", "61 PULSE", "62 SQUARE", "63 SAW"});
            return;
        case 0x122: one({"TRIANGLE", "SAW DOWN", "SAW UP", "SQUARE"}); return;
        case 0x56: one({"OFFSET", "DIRECT", "ENV 3", "OFF"}); return;
        case 0x52:
        case 0x5D: std::snprintf(to, size, "%d%%", (x * 100 + 1) / 3); return;
        case 0x5C: std::snprintf(to, size, x == 4 ? "EVEN" : "%+d", x - 4); return;
        case 0x57: one({"0", "3 CENT", "7 CENT", "9 CENT", "24 CENT", "FIFTH", "1 OCTAVE", "2 OCTAVES"}); return;
        case 0x50: one({"OFF", "PITCH", "FILTER", "WAVES", "SUB PITCH", "PITCH+FILT", "PITCH+WAVE", "FILT+WAVE"}); return;
        case 0x125: std::snprintf(to, size, "%+d", x - 16); return;
        default: break;
        }
        if (f.at >= 0x60 && f.at < 0x68) return void(std::snprintf(to, size, x % 12 ? "%d" : "%d %d'", x, 32 >> std::min(x / 12, 5)));
        if (f.most == 1) return void(std::snprintf(to, size, "%s", x ? "ON" : "OFF"));
        std::snprintf(to, size, "%d", f.most == 3 && f.at == 0x51 ? x : x * f.times / (f.at >= 0x110 ? 2 : 1));   // as its display has it: 0 to 63
    }

    /// @brief The program with what was turned.
    Values wanted() const
    {
        Values w;
        for (int i = 0; i < fieldCount; ++i) w[static_cast<std::size_t>(i)] = std::clamp(static_cast<int>(std::lround(stands(programFirst + i, v[programFirst + i]))), 0, static_cast<int>(fields[static_cast<std::size_t>(i)].most));
        return w;
    }
    /// @brief Keeps the software's sound as the controls are.
    void pump()
    {
        if (!moved || busy) return;
        moved = false;
        const Values w = wanted();
        const int table = w[tableField] == upperTable ? upperTable - 1 : w[tableField];   // it would fill the upper waves again, and leave the table as it was
        const Record& own = records[static_cast<std::size_t>(program())];
        if (table != loadedTable || program() != loaded) {
            Record r = own;
            r[1] &= 0x80;   // no split
            for (int i = 0; i < fieldCount; ++i) write(r, i, i == tableField ? table : w[static_cast<std::size_t>(i)]);
            call(r);
            board.memory[0x2D] = static_cast<std::uint8_t>(w[keysField]);   // at once, for a key struck before the program is in
            loaded = program(), loadedTable = table, is = w;
            return;
        }
        for (std::size_t i = 0; i < w.size(); ++i) {
            if (w[i] == is[i] || static_cast<int>(i) == tableField) continue;
            const Field& f = fields[i];
            std::uint8_t& to = board.memory[f.at];
            to = f.most == 1 ? static_cast<std::uint8_t>((to & ~(1 << f.shift)) | w[i] << f.shift) : static_cast<std::uint8_t>(w[i] * f.times);
            is[i] = w[i];
        }
    }
    void call(const Record& r)
    {
        std::copy(r.begin(), r.end(), board.memory.begin() + Board::programsAt + slot * programSize);
        board.midi(0xC0), board.midi(slot - 1);
        busy = true, waited = 0.0;
    }
    void finished()
    {
        if (busy && waited > 0.15 && !board.loading()) busy = false, fresh = true;
    }
    void advance(double seconds)
    {
        const double own = seconds * (busy ? hurry : 1.0);
        if (!busy) return board.run(own, 1 << std::clamp(late(lSpeed), 0, 2));
        board.run(own), waited += own;
        finished();
    }
    void settle()
    {
        for (int i = 0; i < 400 && busy; ++i) board.run(0.02), waited += 0.02, finished();
    }

    // ---- the panel's pictures

    void picture(double seconds)
    {
        landscapes();
        since += seconds;
        if (!traces || since < 0.03) return;
        since = 0.0;
        int loudest = 0;
        for (int i = 1; i < voiceCount; ++i)
            if (analogue.amplitude(i) > analogue.amplitude(loudest) + 0.02f) loudest = i;
        for (std::size_t t = 0; t < 2; ++t) {
            const Oscillator& o = board.osc[static_cast<std::size_t>(loudest) + 8 * t];
            std::array<float, 128> row;
            for (std::size_t i = 0; i < row.size(); ++i) row[i] = o.on ? board.sample(o.bank, o.position, static_cast<int>(i)) : 0.0f;
            traces[tOsc + t].write(row.data(), static_cast<int>(row.size()));
        }
    }
    void landscapes()
    {
        if (!traces || busy || shown == loadedTable) return;
        shown = loadedTable;
        for (int t = 0; t < 4; ++t) {
            std::array<float, 16 * landscape> row;
            for (int w = 0; w < 16; ++w)
                for (int i = 0; i < landscape; ++i) row[static_cast<std::size_t>(w * landscape + i)] = board.sample(0, t * 16 + w, i * 128 / landscape);
            traces[tTable + t].write(row.data(), static_cast<int>(row.size()));
        }
    }

    // ---- playing

    void sides(V& left, V& right) const
    {
        static constexpr float place[voiceCount] = {-0.15f, 0.15f, -0.9f, 0.9f, -0.45f, 0.45f, -0.7f, 0.7f};
        for (int i = 0; i < voiceCount; ++i) {
            const float p = place[i] * std::clamp(v[oSpread], 0.0f, 1.0f);
            left[i] = std::sqrt(1.0f - p), right[i] = std::sqrt(1.0f + p);
        }
    }
    void wake()
    {
        resting = false;
        still = 0.0;
    }
    /// @brief The keys its software knows are from MIDI's 28 on: what is under them, octaves up.
    int keyOf(int note) const
    {
        int k = note + 12 * std::clamp(late(lOctave), -2, 2);
        while (k < 28) k += 12;
        while (k > 127) k -= 12;
        return k;
    }
    void key(int note, int velocity)
    {
        std::uint8_t& down = keys[static_cast<std::size_t>(note & 127)];   // the key it went down as, in case OCTAVE moved
        if (velocity > 0) {
            if (down != 0) board.midi(0x80), board.midi(down), board.midi(0), --held;
            down = static_cast<std::uint8_t>(keyOf(note));
            ++held;
            board.midi(0x90), board.midi(down), board.midi(static_cast<std::uint8_t>(velocity));
            wake();
        } else if (down != 0) {
            board.midi(0x80), board.midi(down), board.midi(0);
            down = 0, --held;
        }
    }
    void quieten()
    {
        pedal(0);
        for (int k = 0; k < 128; ++k) key(k, 0);
        held = 0, sounding = -1;
    }
    void pedal(int value)
    {
        pedalled = value >= 64;
        if (pedalled) return;
        for (std::size_t k = 0; k < waiting.size(); ++k)
            if (waiting[k]) waiting[k] = false, key(static_cast<int>(k), 0);
    }
    bool mine(const cell::MidiEvent& e) const
    {
        const int channel = late(lChannel);
        return channel == 0 || e.addressed() || (e.bytes[0] & 0x0F) == channel - 1;
    }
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
        const std::size_t k = e.bytes[1] & 127u;
        if (kind == 0x90 && e.bytes[2] > 0) {
            waiting[k] = false;
            key(static_cast<int>(k), e.bytes[2]);
        } else if (kind == 0x80 || kind == 0x90) {
            if (pedalled && keys[k] != 0) waiting[k] = true;
            else key(static_cast<int>(k), 0);
        } else if (kind == 0xB0) {
            if (e.bytes[1] == 1) wheelTo(e.bytes[2]);
            else if (e.bytes[1] == 64) pedal(e.bytes[2]);
            else if (e.bytes[1] >= 120) quieten();
        } else if (kind == 0xE0) {
            bendTo(e.bytes[1] | e.bytes[2] << 7);
        } else if (kind == 0xD0) {
            touchTo(e.bytes[1]);
        }
    }
    void touchTo(int x) { board.pressure = static_cast<std::uint8_t>(x * 48 / 127); }
    void wheelTo(int x) { board.midi(0xB0), board.midi(1), board.midi(static_cast<std::uint8_t>(x)); }
    void bendTo(int x) { board.midi(0xE0), board.midi(static_cast<std::uint8_t>(x & 127)), board.midi(static_cast<std::uint8_t>(x >> 7 & 127)); }
    /// @brief The panel's bender, wheel, touch and button.
    void perform()
    {
        const auto changedTo = [](int& was, int now) { return was == now ? false : (was = now, true); };
        const auto of = [&](int own) { return std::clamp(static_cast<int>(std::lround(v[own] * 127.0f)), 0, 127); };
        const bool hit = late(lHit) > 0;
        if (hit && sounding == -1) wake();
        if (!resting) {
            if (changedTo(sentBend, std::clamp(static_cast<int>(std::lround((v[oBend] + 1.0f) * 8192.0f)), 0, 16383))) bendTo(sentBend);
            if (changedTo(sentWheel, of(oWheel))) wheelTo(sentWheel);
            if (changedTo(sentTouch, of(oTouch))) touchTo(sentTouch);
        }
        if (hit && sounding == -1) key(sounding = std::clamp(late(lNote), 0, 127), std::clamp(late(lVelocity), 1, 127));
        if (!hit && sounding != -1) {
            if (sounding >= 0) key(sounding, 0);
            sounding = -1;
        }
    }

    cell::Asleep asleep;
    Board board;
    Analogue analogue;
    std::array<Record, soundCount> records{};
    Values is{};                                    ///< What the software's sound has.
    std::array<std::uint8_t, 128> keys{};           ///< What each key went down as, 0 when it is up.
    std::array<bool, 128> waiting{};                ///< Let go while the pedal holds it.
    double rate = 48000.0, still = 0.0, waited = 0.0, since = 0.0;
    int loaded = -1, loadedTable = -1, shown = -1, held = 0, sounding = -1;
    int sentBend = 8192, sentWheel = 0, sentTouch = 0;
    bool moved = true, fresh = false, busy = false, resting = false, pedalled = false;
    float smooth = 0.01f, gain = scale, out = 0.0f;
    float v[valueCount] = {};
};

static_assert(valueCount <= cell::maxParams, "a cell has no more values than that");

std::unique_ptr<cell::Processor> make(int) { return std::make_unique<PpgWave>(); }

}  // namespace

int main(int argc, char** argv) { return cell::run(argc, argv, {describe, make}); }
