// The speech chips, as MAME emulates them (BSD-3-Clause), built through third_party/mame's
// stand-in for its framework:
//   GI SP0256-AL2 "Narrator" - allophones from its internal ROM (Joe Zbiciak, tim lindner)
//   Votrax SC-01A - phonemes, the formant filters modelled (Olivier Galibert)
//   TI TMS5220 - LPC speech; here the phrases of Zaccaria's Zankor pinball, fed in Speak External
// Each is played as one voice: a note says a word (or a phrase), at a pitch that follows the
// note - the chip running at its own clock and its output read faster or slower, as a
// varispeed tape (pitch and pace together, as changing the chip's clock did).
#include "ChipCommon.hpp"

#include "mame_shim.h"   // before the devices: MAME's framework, stood in for
#include "sp0256.h"
#include "tms5220.h"
#include "votrax.h"

#include <array>
#include <cstdio>
#include <deque>
#include <fstream>

/// @file ChipSpeech.cpp
/// @brief The speech chips: SP0256, Votrax SC-01A, TMS5220.

namespace chip {
namespace {

const char* const modeNames[] = {"FIXED", "BY NOTE", "NEXT"};
const char* const offOn[] = {"OFF", "ON"};

bool readFile(const std::string& path, std::vector<u8>& out, std::size_t size)
{
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign(size, 0);
    f.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(size));
    return f.gcount() > 0;
}

/// @brief A word, spelled in a chip's phonemes.
struct Word {
    const char* name;
    std::vector<u8> codes;
};

// --- SP0256-AL2 allophones (the datasheet's numbering) ---------------------------------------
enum Al2 : u8 {
    PA1, PA2, PA3, PA4, PA5, OY, AY, EH, KK3, PP, JH, NN1, IH, TT2, RR1, AX, MM, TT1, DH1, IY, EY, DD1, UW1, AO, AA, YY2, AE, HH1, BB1, TH, UH, UW2,
    AW, DD2, GG3, VV, GG1, SH, ZH, RR2, FF, KK2, KK1, ZZ, NG, LL, WW, XR, WH, YY1, CH, ER1, ER2, OW, DH2, SS, NN2, HH2, OR, AR, YR, GG2, EL, BB2
};
const std::vector<Word>& al2Words()
{
    static const std::vector<Word> w = {
        {"HELLO", {HH1, EH, LL, AX, OW}},          {"ONE", {WW, AX, AX, NN1}},            {"TWO", {TT2, UW2}},
        {"THREE", {TH, RR1, IY}},                  {"FOUR", {FF, FF, OR}},                {"FIVE", {FF, FF, AY, VV}},
        {"SIX", {SS, SS, IH, IH, PA3, KK2, SS}},   {"SEVEN", {SS, SS, EH, EH, VV, IH, NN1}}, {"EIGHT", {EY, PA3, TT2}},
        {"NINE", {NN1, AA, AY, NN1}},              {"TEN", {TT2, EH, EH, NN1}},           {"COMPUTER", {KK1, AX, MM, PA1, PP, YY1, UW1, TT2, ER1}},
        {"ROBOT", {RR1, OW, PA2, BB2, AA, PA3, TT2}}, {"GROOVE", {GG1, RR2, UW2, VV}},     {"DANCE", {DD2, AE, AE, NN1, SS}},
        {"MUSIC", {MM, YY1, UW1, ZZ, IH, PA2, KK2}}, {"BASS", {BB2, EY, SS}},            {"DROP", {DD2, RR2, AA, PA3, PP}},
        {"YEAH", {YY2, EH, EH}},                   {"GO", {GG1, OW}},                     {"STOP", {SS, PA3, TT2, AA, PA3, PP}},
        {"ELECTRO", {IH, LL, EH, PA3, KK2, TT2, RR1, OW}}, {"SYSTEM", {SS, IH, SS, PA3, TT2, EH, MM}}, {"DANGER", {DD2, EY, NN1, JH, ER1}},
        {"LASER", {LL, EY, ZZ, ER1}},              {"ACID", {AE, SS, IH, PA2, DD1}},      {"FUNK", {FF, UH, NG, PA3, KK2}},
        {"JACK", {JH, AE, AE, PA3, KK2}},          {"BODY", {BB2, AA, PA2, DD2, IY}},     {"POWER", {PP, AW, ER1}},
    };
    return w;
}

// --- Votrax SC-01 phonemes (the datasheet's numbering) ------------------------------------------
enum Sc01 : u8 {
    EH3, EH2, EH1, PA0, DT, A1, A2, ZHv, AH2, I3, I2, I1, M, N, B, V, CHv, SHv, Z, AW1, NGv, AH1, OO1, OO, L, K, J, H, G, F, D, S,
    A, AYv, Y1, UH3, AH, P, O, I, U, Y, T, R, E, W, AEv, AE1, AW2, UH2, UH1, UHv, O2, O1, IU, U1, THV, THv, ER, EHv, E1, AWv, PA1v, STOP
};
const std::vector<Word>& sc01Words()
{
    static const std::vector<Word> w = {
        {"HELLO", {H, EH3, EH1, L, O1, U}},         {"ONE", {W, UH1, UHv, N}},              {"TWO", {T, U1, U}},
        {"THREE", {THv, R, E1, Y}},                 {"FOUR", {F, O2, O, R}},                {"FIVE", {F, AH1, EH3, Y, V}},
        {"SIX", {S, I3, I, K, S}},                  {"SEVEN", {S, EH1, EH3, V, I, N}},     {"EIGHT", {A1, AYv, Y, T}},
        {"NINE", {N, AH1, EH3, Y, N}},              {"TEN", {T, EH1, EH3, N}},             {"COMPUTER", {K, UHv, M, P, Y1, U1, T, ER}},
        {"ROBOT", {R, O1, U, B, AH1, T}},           {"GROOVE", {G, R, U1, U, V}},           {"DANCE", {D, AE1, EH3, N, S}},
        {"MUSIC", {M, Y1, U1, U, Z, I, K}},         {"BASS", {B, AE1, EH3, S}},             {"DROP", {D, R, AH1, P}},
        {"YEAH", {Y1, AE1, EH3}},                   {"GO", {G, O1, U}},                     {"STOP", {S, T, AH1, P}},
        {"ELECTRO", {I, L, EH1, K, T, R, O1, U}},   {"SYSTEM", {S, I3, S, T, EH1, M}},      {"DANGER", {D, A1, AYv, N, J, ER}},
        {"LASER", {L, A1, AYv, Z, ER}},             {"ACID", {AE1, EH3, S, I, D}},          {"FUNK", {F, UH1, NGv, K}},
        {"JACK", {J, AE1, EH3, K}},                 {"BODY", {B, AH1, D, E1, Y}},           {"POWER", {P, AW1, ER}},
    };
    return w;
}

std::vector<const char*> namesOf(const std::vector<Word>& words)
{
    std::vector<const char*> n;
    for (const Word& w : words) n.push_back(w.name);
    return n;
}

enum WordP { pWord, pMode, pTrack, pTune, pInflection, pCount };

const std::vector<ParamSpec>& wordSpecs(bool votrax)
{
    static const std::vector<const char*> al2Names = namesOf(al2Words()), sc01Names = namesOf(sc01Words());
    static const std::vector<ParamSpec> al2 = {
        {"word", "WORD", "SPEECH", 0, static_cast<int>(al2Names.size()) - 1, 0, al2Names.data()},
        {"mode", "NOTES PICK", "SPEECH", 0, 2, 1, modeNames}, {"track", "PITCH TRACK", "SPEECH", 0, 1, 1, offOn},
        {"tune", "TUNE", "SPEECH", -12, 12, 0}};
    static const std::vector<ParamSpec> sc01 = {
        {"word", "WORD", "SPEECH", 0, static_cast<int>(sc01Names.size()) - 1, 0, sc01Names.data()},
        {"mode", "NOTES PICK", "SPEECH", 0, 2, 1, modeNames}, {"track", "PITCH TRACK", "SPEECH", 0, 1, 1, offOn},
        {"tune", "TUNE", "SPEECH", -12, 12, 0}, {"inflection", "INFLECTION", "SPEECH", 0, 3, 0}};
    return votrax ? sc01 : al2;
}

const char* const setNames[] = {"ENGLISH", "ITALIAN"};
const char* const phraseNames[] = {"PHRASE 1", "PHRASE 2", "PHRASE 3", "PHRASE 4", "PHRASE 5", "PHRASE 6", "PHRASE 7", "PHRASE 8",
                                   "PHRASE 9", "PHRASE 10", "PHRASE 11", "PHRASE 12", "PHRASE 13", "PHRASE 14", "PHRASE 15", "PHRASE 16",
                                   "PHRASE 17", "PHRASE 18", "PHRASE 19", "PHRASE 20", "PHRASE 21", "PHRASE 22", "PHRASE 23", "PHRASE 24"};
enum TmsP { tPhrase, tMode, tTrack, tTune, tSet, tCount };
const std::vector<ParamSpec>& tmsSpecs()
{
    static const std::vector<ParamSpec> s = {
        {"phrase", "PHRASE", "SPEECH", 0, 23, 0, phraseNames}, {"mode", "NOTES PICK", "SPEECH", 0, 2, 1, modeNames},
        {"track", "PITCH TRACK", "SPEECH", 0, 1, 1, offOn},    {"tune", "TUNE", "SPEECH", -12, 12, 0},
        {"set", "ZANKOR", "SPEECH", 0, 1, 0, setNames}};
    return s;
}

/// @brief The playing side all three share: which word a note says, its pitch, the output
///        resampled from the chip's rate by the note's ratio.
class Speech : public Chip {
public:
    explicit Speech(const std::vector<ParamSpec>& specs) : v(defaults(specs)) {}
    int voices() const override { return 1; }
    void setRate(double r) override
    {
        rate = r;
        retune();
    }
    void setParam(int index, int value) override
    {
        if (index >= 0 && index < static_cast<int>(v.size())) v[static_cast<std::size_t>(index)] = value;
        retune();
    }
    void noteOn(int, int key, int) override
    {
        if (!ready) return;
        note = key;
        const int count = itemCount();
        if (count <= 0) return;
        int item = v[0];
        if (v[1] == 1) item = ((key - 36) % count + count) % count;   // each key its own word
        else if (v[1] == 2) item = next++ % count;                   // each note the next
        retune();
        say(std::clamp(item, 0, count - 1));
    }
    void noteOff(int) override {}
    void render(float* left, float* right, unsigned int frames) override
    {
        if (!ready) {
            std::fill(left, left + frames, 0.0f);
            std::fill(right, right + frames, 0.0f);
            return;
        }
        rs.run(left, right, frames, [this](float& l, float& r) { l = r = sample() * gain; });
    }

protected:
    virtual int itemCount() const = 0;
    virtual void say(int item) = 0;
    virtual float sample() = 0;
    virtual double chipRate() const = 0;
    void retune()
    {
        const double semis = (v[2] ? note - 60 : 0) + v[3];
        rs.configure(chipRate() * std::pow(2.0, semis / 12.0), rate > 0 ? rate : 48000.0);
    }
    /// @brief One sample of MAME device @p dev, its clock and timers moved on with it.
    template <typename D>
    static float pull(D& dev)
    {
        float x = 0.0f;
        sound_stream st;
        st.out = &x;
        st.count = 1;
        static_cast<device_sound_interface&>(dev).sound_stream_update(st);
        const double r = static_cast<device_sound_interface&>(dev).own.sample_rate();
        dev.advance(r > 0 ? 1.0 / r : 1e-4);
        return x;
    }

    std::vector<int> v;
    bool ready = false;
    int note = 60, next = 0;
    double rate = 0.0;
    float gain = 1.0f;
    Resampler rs;
};

class Narrator : public Speech {
public:
    Narrator() : Speech(wordSpecs(false))
    {
        std::vector<u8> al2;
        if (!readFile(romFolder() + "/al2.bin", al2, 0x800) && !readFile(romFolder() + "/sp0256-al2.bin", al2, 0x800)) {
            std::fprintf(stderr, "chip: SP0256-AL2 ROM missing (%s/al2.bin)\n", romFolder().c_str());
            return;
        }
        rom.assign(0x10000, 0);
        // the AL2's ROM sits at 0x1000; the device reads it bit-reversed (MAME's dump is not)
        for (std::size_t i = 0; i < al2.size(); ++i) {
            u8 b = al2[i], r = 0;
            for (int k = 0; k < 8; ++k) r = static_cast<u8>((r << 1) | ((b >> k) & 1));
            rom[0x1000 + i] = r;
        }
        region.data = rom.data();
        region.size = static_cast<u32>(rom.size());
        shimRegion = &region;
        dev = std::make_unique<sp0256_device>(machine_config{}, "sp0256", nullptr, 3120000);
        shimRegion = nullptr;
        dev->startDevice();
        ready = true;
        gain = 3.0f;
    }

protected:
    int itemCount() const override { return static_cast<int>(al2Words().size()); }
    double chipRate() const override { return 3120000.0 / 312.0; }
    void say(int item) override
    {
        queue.clear();
        dev->reset();
        for (u8 c : al2Words()[static_cast<std::size_t>(item)].codes) queue.push_back(c);
        queue.push_back(PA2);
    }
    float sample() override
    {
        if (!queue.empty() && dev->lrq_r()) {   // ready for the next allophone
            dev->ald_w(queue.front());
            queue.pop_front();
        }
        return pull(*dev);
    }
    std::vector<u8> rom;
    memory_region region;
    std::unique_ptr<sp0256_device> dev;
    std::deque<u8> queue;
};

class Votrax : public Speech {
public:
    Votrax() : Speech(wordSpecs(true))
    {
        if (!readFile(romFolder() + "/sc01a.bin", rom, 0x200)) {
            std::fprintf(stderr, "chip: Votrax SC-01A ROM missing (%s/sc01a.bin)\n", romFolder().c_str());
            return;
        }
        region.data = rom.data();
        region.size = static_cast<u32>(rom.size());
        shimRegion = &region;
        dev = std::make_unique<votrax_sc01a_device>(machine_config{}, "votrax", nullptr, 720000);
        shimRegion = nullptr;
        dev->startDevice();
        ready = true;
        gain = 1.5f;
    }

protected:
    int itemCount() const override { return static_cast<int>(sc01Words().size()); }
    double chipRate() const override { return 720000.0 / 18.0; }
    void say(int item) override
    {
        queue.clear();
        dev->inflection_w(static_cast<u8>(v[pInflection] & 3));
        for (u8 c : sc01Words()[static_cast<std::size_t>(item)].codes) queue.push_back(c);
        queue.push_back(PA0);
        queue.push_back(STOP);
    }
    float sample() override
    {
        if (!queue.empty() && dev->request()) {   // A/R up: ready for the next phoneme
            dev->write(queue.front());
            queue.pop_front();
        }
        return pull(*dev);
    }
    std::vector<u8> rom;
    memory_region region;
    std::unique_ptr<votrax_sc01a_device> dev;
    std::deque<u8> queue;
};

/// The TMS5220 with Zaccaria's Zankor speech. The ROM is the game's sound data, not a word
/// list: phrases are found by reading it as LPC frames and keeping the runs that look like
/// speech (mostly voiced, ending in a STOP frame) - so a few may be odd sounds, not words.
class Lpc : public Speech {
public:
    Lpc() : Speech(tmsSpecs())
    {
        const bool en = readFile(romFolder() + "/zankor/1en.64", roms[0], 0x2000);
        const bool it = readFile(romFolder() + "/zankor/zankor2i/zan_1e.764", roms[1], 0x2000);
        if (!en && !it) {
            std::fprintf(stderr, "chip: Zankor speech ROMs missing (%s/zankor)\n", romFolder().c_str());
            return;
        }
        for (int s = 0; s < 2; ++s) find(roms[s], phrases[s]);
        dev = std::make_unique<tms5220_device>(machine_config{}, "tms5220", nullptr, 640000);
        dev->startDevice();
        ready = true;
        gain = 0.6f;
    }

protected:
    int itemCount() const override { return std::min<int>(24, static_cast<int>(phrases[set()].size())); }
    double chipRate() const override { return 640000.0 / 80.0; }
    int set() const { return phrases[v[tSet] & 1].empty() ? (v[tSet] & 1) ^ 1 : (v[tSet] & 1); }
    void say(int item) override
    {
        const auto& [start, end] = phrases[set()][static_cast<std::size_t>(item)];
        dev->reset();
        dev->data_w(0x60);   // Speak External: the frames come through the FIFO
        data = &roms[set()];
        at = start;
        stop = end;
    }
    float sample() override
    {
        if (data && at < stop && (dev->status_r() & 0x40)) {   // buffer low: up to 8 bytes more
            for (int i = 0; i < 8 && at < stop; ++i) dev->data_w((*data)[at++]);
        }
        return pull(*dev);
    }
    /// @brief Phrases in @p rom: from each place, read frames until a STOP; a run that is
    ///        mostly voiced and not too long or short is a phrase, and the search goes on after it.
    static void find(const std::vector<u8>& rom, std::vector<std::pair<std::size_t, std::size_t>>& out)
    {
        for (std::size_t o = 0; o < rom.size();) {
            std::size_t pos = o * 8;
            const std::size_t n = rom.size() * 8;
            int frames = 0, voiced = 0, silent = 0;
            bool ok = false;
            const auto bits = [&](int c) {
                int val = 0;
                while (c--) {
                    if (pos >= n) throw 0;
                    val = (val << 1) | ((rom[pos >> 3] >> (pos & 7)) & 1);
                    ++pos;
                }
                return val;
            };
            try {
                for (;;) {
                    const int e = bits(4);
                    ++frames;
                    if (e == 15) { ok = true; break; }
                    if (frames > 700) break;
                    if (e == 0) { ++silent; continue; }
                    const int rep = bits(1), pitch = bits(6);
                    if (rep) continue;
                    bits(18);
                    if (pitch) bits(21), ++voiced;
                }
            } catch (int) {
            }
            const std::size_t end = (pos + 7) / 8;
            if (ok && frames >= 10 && voiced * 10 >= frames * 3 && silent * 2 < frames) {
                out.push_back({o, end});
                o = end;
            } else {
                ++o;
            }
        }
    }
    std::array<std::vector<u8>, 2> roms;
    std::array<std::vector<std::pair<std::size_t, std::size_t>>, 2> phrases;
    std::unique_ptr<tms5220_device> dev;
    const std::vector<u8>* data = nullptr;
    std::size_t at = 0, stop = 0;
};

}  // namespace

const std::vector<ParamSpec>& speechParams(Type type)
{
    static const std::vector<ParamSpec> none;
    switch (type) {
    case Type::sp0256: return wordSpecs(false);
    case Type::votrax: return wordSpecs(true);
    case Type::tms5220: return tmsSpecs();
    default: return none;
    }
}

const std::vector<Preset>& speechPresets(Type type)
{
    static const std::vector<Preset> words = {{"WORD PER KEY", {}}, {"NEXT WORD", {{"mode", 2}}}, {"ROBOT, NO TRACK", {{"mode", 0}, {"word", 12}, {"track", 0}}}};
    static const std::vector<Preset> tms = {{"ENGLISH", {}}, {"ITALIAN", {{"set", 1}}}, {"NEXT PHRASE", {{"mode", 2}}}};
    return type == Type::tms5220 ? tms : words;
}

std::unique_ptr<Chip> makeSpeech(Type type)
{
    switch (type) {
    case Type::sp0256: return std::make_unique<Narrator>();
    case Type::votrax: return std::make_unique<Votrax>();
    case Type::tms5220: return std::make_unique<Lpc>();
    default: return nullptr;
    }
}

}  // namespace chip
