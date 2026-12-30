#include "KeyArp.hpp"
#include "SEQ1601/Seq1601.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <map>
#include <memory>
#include <sstream>

/// @file KeyArp.cpp
/// @brief The arpeggiator: its divisions and scales, its sequences, its notes on the audio clock.

namespace {
std::vector<KeyArp*>& registry()
{
    static std::vector<KeyArp*> list;
    return list;
}
}  // namespace

namespace {
struct Division { const char* name; double beats; };
constexpr Division divisions[KeyArp::divisionCount] = {
    {"4/1", 16.0}, {"2/1", 8.0}, {"1/1D", 6.0}, {"1/1", 4.0}, {"1/2D", 3.0}, {"1/2", 2.0},
    {"1/4D", 1.5}, {"1/2T", 4.0 / 3.0}, {"1/4", 1.0}, {"1/8D", 0.75}, {"1/4T", 2.0 / 3.0}, {"1/8", 0.5},
    {"1/16D", 0.375}, {"1/8T", 1.0 / 3.0}, {"1/16", 0.25}, {"1/16Q", 0.2}, {"1/32D", 0.1875}, {"1/16T", 1.0 / 6.0},
    {"1/16S", 1.0 / 7.0}, {"1/32", 0.125}, {"1/64D", 0.09375}, {"1/32T", 1.0 / 12.0}, {"1/64", 0.0625}, {"1/64T", 1.0 / 24.0}};

constexpr std::uint16_t notes(std::initializer_list<int> semitones)
{
    std::uint16_t bits = 0;
    for (const int n : semitones) bits = static_cast<std::uint16_t>(bits | 1u << n);
    return bits;
}
constexpr KeyArp::Scale same(const char* group, const char* name, std::initializer_list<int> n) { return {group, name, notes(n), notes(n)}; }

// The Indian, Arabian and other scales as far as the twelve semitones go: maqams that live on
// quarter tones (Rast, Bayati, Sikah, Saba) are not here, they would be other scales.
constexpr KeyArp::Scale scales[] = {
    {"", "SCALE OFF", 0, 0},
    same("", "MAJOR", {0, 2, 4, 5, 7, 9, 11}),
    same("", "MINOR", {0, 2, 3, 5, 7, 8, 10}),
    same("", "HARMONIC MINOR", {0, 2, 3, 5, 7, 8, 11}),
    {"", "MELODIC MINOR", notes({0, 2, 3, 5, 7, 9, 11}), notes({0, 2, 3, 5, 7, 8, 10})},
    same("", "DORIAN", {0, 2, 3, 5, 7, 9, 10}),
    same("", "PHRYGIAN", {0, 1, 3, 5, 7, 8, 10}),
    same("", "LYDIAN", {0, 2, 4, 6, 7, 9, 11}),
    same("", "MIXOLYDIAN", {0, 2, 4, 5, 7, 9, 10}),
    same("", "LOCRIAN", {0, 1, 3, 5, 6, 8, 10}),
    same("", "MAJOR PENTATONIC", {0, 2, 4, 7, 9}),
    same("", "MINOR PENTATONIC", {0, 3, 5, 7, 10}),
    same("", "BLUES", {0, 3, 5, 6, 7, 10}),
    same("", "WHOLE TONE", {0, 2, 4, 6, 8, 10}),
    same("", "DIMINISHED", {0, 2, 3, 5, 6, 8, 9, 11}),
    same("", "CHROMATIC", {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}),
    same("INDIAN", "BHAIRAV", {0, 1, 4, 5, 7, 8, 11}),
    same("INDIAN", "BHAIRAVI", {0, 1, 3, 5, 7, 8, 10}),
    same("INDIAN", "YAMAN", {0, 2, 4, 6, 7, 9, 11}),
    same("INDIAN", "MARWA", {0, 1, 4, 6, 9, 11}),
    same("INDIAN", "PURVI", {0, 1, 4, 6, 7, 8, 11}),
    same("INDIAN", "TODI", {0, 1, 3, 6, 7, 8, 11}),
    same("INDIAN", "ASAVARI", {0, 2, 3, 5, 7, 8, 10}),
    same("INDIAN", "KAFI", {0, 2, 3, 5, 7, 9, 10}),
    same("INDIAN", "CHARUKESHI", {0, 2, 4, 5, 7, 8, 10}),
    same("INDIAN", "MALKAUNS", {0, 3, 5, 8, 10}),
    same("INDIAN", "BHUPALI", {0, 2, 4, 7, 9}),
    same("INDIAN", "SHIVRANJANI", {0, 2, 3, 7, 9}),
    same("INDIAN", "HAMSADHWANI", {0, 2, 4, 7, 11}),
    same("INDIAN", "MEGH", {0, 2, 5, 7, 10}),
    {"INDIAN", "BHIMPALASI", notes({0, 3, 5, 7, 10}), notes({0, 2, 3, 5, 7, 9, 10})},
    {"INDIAN", "DESH", notes({0, 2, 5, 7, 11}), notes({0, 2, 4, 5, 7, 9, 10})},
    same("ARABIAN", "HIJAZ", {0, 1, 4, 5, 7, 8, 10}),
    same("ARABIAN", "HIJAZ KAR", {0, 1, 4, 5, 7, 8, 11}),
    {"ARABIAN", "NAHAWAND", notes({0, 2, 3, 5, 7, 8, 11}), notes({0, 2, 3, 5, 7, 8, 10})},
    same("ARABIAN", "KURD", {0, 1, 3, 5, 7, 8, 10}),
    same("ARABIAN", "AJAM", {0, 2, 4, 5, 7, 9, 11}),
    same("ARABIAN", "NIKRIZ", {0, 2, 3, 6, 7, 9, 10}),
    same("ARABIAN", "NAWA ATHAR", {0, 2, 3, 6, 7, 8, 11}),
    same("ARABIAN", "ATHAR KURD", {0, 1, 3, 6, 7, 8, 11}),
    same("PERSIAN", "PERSIAN", {0, 1, 4, 5, 6, 8, 11}),
    same("SPANISH", "EIGHT TONE", {0, 1, 3, 4, 5, 6, 8, 10}),
    same("HUNGARIAN", "MAJOR", {0, 3, 4, 6, 7, 9, 10}),
    same("ETHIOPIAN", "TIZITA MINOR", {0, 2, 3, 7, 8}),
    same("ETHIOPIAN", "BATI", {0, 4, 5, 7, 11}),
    same("ETHIOPIAN", "AMBASSEL", {0, 1, 5, 7, 8}),
    same("ETHIOPIAN", "ANCHIHOYE", {0, 1, 5, 6, 9}),
    same("JAPANESE", "HIRAJOSHI", {0, 2, 3, 7, 8}),
    same("JAPANESE", "IN SEN", {0, 1, 5, 7, 10}),
    same("JAPANESE", "IWATO", {0, 1, 5, 6, 10}),
    same("JAPANESE", "YO", {0, 2, 5, 7, 9}),
    same("JAPANESE", "RYUKYU", {0, 4, 5, 7, 11}),
    same("BALINESE", "PELOG", {0, 1, 3, 7, 8}),
};
}  // namespace

const char* KeyArp::divisionName(int d) { return divisions[std::clamp(d, 0, divisionCount - 1)].name; }
double KeyArp::divisionTicks(int d) { return divisions[std::clamp(d, 0, divisionCount - 1)].beats * TransportLine::ppqn; }
int KeyArp::scaleCount() { return static_cast<int>(sizeof scales / sizeof scales[0]); }
const KeyArp::Scale& KeyArp::scaleAt(int s) { return scales[std::clamp(s, 0, scaleCount() - 1)]; }

const char* KeyArp::modeName(int m)
{
    static constexpr const char* names[modeCount] = {"UP", "DOWN", "UP-DN", "DN-UP", "CONVERGE", "DIVERGE", "THIRDS", "PEDAL", "WALK", "RANDOM", "PLAYED"};
    return names[std::clamp(m, 0, modeCount - 1)];
}

void KeyArp::setHz(float v) { hz = std::clamp(std::round(v * 10.0f) / 10.0f, slowest, fastest); }

KeyArp::KeyArp(int t) : target(t) { registry().push_back(this); }

KeyArp::~KeyArp()
{
    auto& r = registry();
    r.erase(std::remove(r.begin(), r.end(), this), r.end());
}

KeyArp& KeyArp::of(int t)
{
    static std::array<std::unique_ptr<KeyArp>, 96> engines;
    static_assert(Seq1601::targetCount <= 96, "an arp for every target");
    const std::size_t k = static_cast<std::size_t>(std::clamp(t, 0, 95));
    if (!engines[k]) engines[k] = std::make_unique<KeyArp>(static_cast<int>(k));
    return *engines[k];
}

const std::vector<KeyArp*>& KeyArp::all() { return registry(); }

namespace {
/// @brief The session's records whose instance is not there (yet), by its key.
std::map<std::string, std::string>& waiting()
{
    static std::map<std::string, std::string> records;
    return records;
}
std::string scaleId(int s) { return std::string(KeyArp::scaleAt(s).group) + "/" + KeyArp::scaleAt(s).name; }
}  // namespace

void KeyArp::reset()
{
    on = hold = false;
    sync = true;
    division = 14;
    mode = up;
    scale = 0;
    octaves = 1;
    hz = 8.0f;
    order.clear();
}

std::string KeyArp::settings() const
{
    char rate[32];
    std::snprintf(rate, sizeof rate, "%g", static_cast<double>(hz));
    // the scale last: its name has spaces
    return std::string("on=") + (on ? "1" : "0") + " latch=" + (hold ? "1" : "0") + " sync=" + (sync ? "1" : "0") + " step=" + divisionName(division) +
           " hz=" + rate + " mode=" + modeName(mode) + " oct=" + std::to_string(octaves) + " scale=" + scaleId(scale);
}

void KeyArp::apply(const std::string& fields)
{
    reset();
    std::istringstream in(fields);
    std::string field;
    while (in >> field) {
        const std::size_t equals = field.find('=');
        if (equals == std::string::npos) continue;
        const std::string name = field.substr(0, equals);
        std::string value = field.substr(equals + 1);
        if (name == "scale") {
            std::string rest;
            std::getline(in, rest);
            value += rest;
            for (int s = 0; s < scaleCount(); ++s)
                if (value == scaleId(s)) scale = s;
        } else if (name == "on") on = value == "1";
        else if (name == "latch") hold = value == "1";
        else if (name == "sync") sync = value == "1";
        else if (name == "hz") {
            const float v = static_cast<float>(std::atof(value.c_str()));
            if (v > 0.0f) setHz(v);
        } else if (name == "oct") octaves = std::clamp(std::atoi(value.c_str()), 1, 4);
        else if (name == "step") {
            for (int d = 0; d < divisionCount; ++d)
                if (value == divisionName(d)) division = d;
        } else if (name == "mode") {
            for (int m = 0; m < modeCount; ++m)
                if (value == modeName(m)) mode = m;
        }
    }
}

std::string KeyArp::capture()
{
    static const std::string defaults = [] { return KeyArp().settings(); }();
    std::map<std::string, std::string> records = waiting();   // sorted: the same settings, the same text
    for (const KeyArp* a : registry()) {
        const std::string name = a->target >= 0 ? std::to_string(a->target) : a->key;
        if (name.empty()) continue;
        std::string s = a->settings();
        if (s != defaults) records[name] = std::move(s);
    }
    std::string out;
    for (const auto& [name, s] : records) out += "arp " + name + " " + s + "\n";
    return out;
}

void KeyArp::resetAll()
{
    waiting().clear();
    for (KeyArp* a : registry()) a->reset();
}

void KeyArp::restore(const std::string& record)
{
    std::istringstream in(record);
    std::string name, fields;
    if (!(in >> name)) return;
    std::getline(in, fields);
    if (!fields.empty()) fields.erase(0, 1);
    if (name.find_first_not_of("0123456789") == std::string::npos) {   // an engine's
        const int t = std::atoi(name.c_str());
        if (name.size() <= 2 && t < Seq1601::targetCount) of(t).apply(fields);
        return;
    }
    for (KeyArp* a : registry())
        if (a->target < 0 && a->key == name) {
            a->apply(fields);
            return;
        }
    waiting()[name] = fields;
}

void KeyArp::setKey(const std::string& name)
{
    key = name;
    const auto it = waiting().find(name);
    if (it == waiting().end()) return;
    apply(it->second);
    waiting().erase(it);
}

void KeyArp::input(const std::bitset<128>& down)
{
    const std::bitset<128> pressed = down & ~lastDown;
    if (!takes()) {   // off: nothing kept over
        order.clear();
        lastDown = down;
        return;
    }
    if (hold) {
        // LATCH: a key touched goes into the sequence, touched again comes out of it
        for (int n = 0; n < 128; ++n) {
            if (!pressed.test(static_cast<std::size_t>(n))) continue;
            const auto it = std::find(order.begin(), order.end(), n);
            if (it == order.end()) order.push_back(n);
            else order.erase(it);
        }
    } else {
        // the keys held on the screen, in the order they went down
        order.erase(std::remove_if(order.begin(), order.end(), [&](int n) { return !down.test(static_cast<std::size_t>(n)); }), order.end());
        for (int n = 0; n < 128; ++n)
            if (down.test(static_cast<std::size_t>(n)) && std::find(order.begin(), order.end(), n) == order.end())
                order.push_back(n);
    }
    lastDown = down;
}

std::bitset<128> KeyArp::lit() const
{
    std::bitset<128> b = sounding;
    if (takes())
        for (const int n : order) b.set(static_cast<std::size_t>(n));
    return b;
}

std::vector<int> KeyArp::sequence(const std::vector<int>& held, int mode, int scale, int octaves)
{
    std::vector<int> base = held;
    if (base.empty()) return base;
    if (mode != played) std::sort(base.begin(), base.end());
    const int span = 12 * std::clamp(octaves, 1, 4);
    const Scale& s = scaleAt(scale);
    // rising: what is gone up; falling: what is come down; ladder: rising with its top, for the
    // modes that need both ends
    std::vector<int> rising, falling, ladder;
    if (!s.up) {
        for (int o = 0; o < span; o += 12)
            for (const int n : base) rising.push_back(n + o);
        ladder = rising;
        falling.assign(rising.rbegin(), rising.rend());
    } else {
        const int tonic = base.front();
        const auto in = [&](std::uint16_t set, int n) { return set >> (((n - tonic) % 12 + 12) % 12) & 1; };
        for (const int key : base) {
            int from = key;
            while (!in(s.up, from)) --from;   // a key outside the scale: the note of it below
            for (int n = from; n < from + span; ++n)
                if (in(s.up, n)) rising.push_back(n);
            for (int n = from + span; n > from; --n)
                if (in(s.down, n)) falling.push_back(n);
        }
        ladder = rising;
        ladder.push_back(rising.back() - (rising.back() - tonic) % 12 + 12);
        std::sort(ladder.begin(), ladder.end());
        ladder.erase(std::unique(ladder.begin(), ladder.end()), ladder.end());
    }
    std::vector<int> seq;
    const auto add = [&](const std::vector<int>& v, std::size_t skipFirst = 0, std::size_t skipLast = 0) {
        for (std::size_t i = skipFirst; i + skipLast < v.size(); ++i) seq.push_back(v[i]);
    };
    const std::size_t count = ladder.size();
    switch (mode) {
    case down: add(falling); break;
    case upDown:   // a scale's way down starts on the tonic above and ends over the one below: no note twice
        add(rising);
        if (s.up) add(falling);
        else add(falling, 1, 1);
        break;
    case downUp:
        add(falling);
        if (s.up) add(rising);
        else add(rising, 1, 1);
        break;
    case converge:
    case diverge:
        for (std::size_t i = 0; i < count; ++i) seq.push_back(i % 2 ? ladder[count - 1 - i / 2] : ladder[i / 2]);
        if (mode == diverge) std::reverse(seq.begin(), seq.end());
        break;
    case thirds:   // each note and the next but one
        for (std::size_t i = 0; i < rising.size(); ++i) {
            const std::size_t third = i + 2;
            seq.push_back(rising[i]);
            seq.push_back(rising[third % rising.size()] + static_cast<int>(third / rising.size()) * span);
        }
        break;
    case pedal:    // the lowest between all the others
        for (std::size_t i = 1; i < count; ++i) seq.push_back(ladder[0]), seq.push_back(ladder[i]);
        if (count == 1) add(ladder);
        break;
    case walk: add(ladder); break;
    default: add(rising); break;
    }
    seq.erase(std::remove_if(seq.begin(), seq.end(), [](int n) { return n < 0 || n > 127; }), seq.end());
    return seq;
}

int KeyArp::nextNote(const std::vector<int>& seq)
{
    const int count = static_cast<int>(seq.size());
    const auto dice = [&] { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; };
    if (mode == random) return seq[dice() % static_cast<std::uint32_t>(count)];
    if (mode == walk) {   // a step up or down, turned back at the ends
        const int n = seq[static_cast<std::size_t>(std::min(position, count - 1))];
        position = std::min(position, count - 1) + (dice() >> 16 & 1 ? 1 : -1);
        if (position < 0) position = std::min(1, count - 1);
        if (position >= count) position = std::max(0, count - 2);
        return n;
    }
    if (position >= count) position = 0;
    return seq[static_cast<std::size_t>(position++)];
}

void KeyArp::endAll(Out& out)
{
    offs.erase(std::remove_if(offs.begin(), offs.end(), [&](const Pending& p) {
                   if (p.sent) return false;
                   out.off(*this, p.note, 0);
                   sounding.reset(static_cast<std::size_t>(p.note));
                   return true;
               }), offs.end());
}

void KeyArp::pump(Out& out, std::int64_t now, std::int64_t horizon, const TransportLine::Snapshot& line)
{
    // the note-offs due go out; those whose frame has gone by are done with
    for (std::size_t i = 0; i < offs.size();) {
        Pending& p = offs[i];
        if (!p.sent && p.frame <= horizon) {
            out.off(*this, p.note, static_cast<std::uint64_t>(std::max<std::int64_t>(1, p.frame)));
            p.sent = true;
        }
        if (!p.sent || p.frame > now) { ++i; continue; }
        const int note = p.note;
        offs.erase(offs.begin() + static_cast<std::ptrdiff_t>(i));
        if (std::none_of(offs.begin(), offs.end(), [note](const Pending& q) { return q.note == note; })) sounding.reset(static_cast<std::size_t>(note));
    }

    if (!on) {
        nextFrame = lastFrame = -1;
        offs.erase(std::remove_if(offs.begin(), offs.end(), [](const Pending& p) { return !p.sent; }), offs.end());
        // HOLD alone (or nothing): what sounds is what is held
        std::bitset<128> want;
        if (hold) for (const int n : order) want.set(static_cast<std::size_t>(n));
        for (int n = 0; n < 128; ++n) {
            const std::size_t k = static_cast<std::size_t>(n);
            if (sounding.test(k) && !want.test(k)) { out.off(*this, n, 0); sounding.reset(k); }
        }
        for (const int n : order)
            if (want.test(static_cast<std::size_t>(n)) && !sounding.test(static_cast<std::size_t>(n))) {
                out.on(*this, n, velocity, 0);
                sounding.set(static_cast<std::size_t>(n));
            }
        return;
    }

    const std::vector<int> seq = sequence(order, mode, scale, octaves);
    if (seq.empty()) {
        endAll(out);   // a slow step's note is not left on after its key
        nextFrame = lastFrame = -1;
        position = 0;
        return;
    }
    const bool ticks = sync && line.running;
    const double tps = divisionTicks(division);
    const double stepFrames = sync ? tps / std::max(1e-9, line.ticksPerFrame()) : line.rate / static_cast<double>(std::clamp(hz, slowest, fastest));
    const auto onLine = [&] { return static_cast<std::int64_t>(std::llround(line.frameAt(static_cast<double>(nextStep) * tps))); };
    if (ticks) {
        // on the next division when it starts, when the division is another, and when the transport has jumped
        const bool jumped = onTicks && nextFrame >= 0 && static_cast<double>(onLine() - horizon) > stepFrames * 1.5;
        if (nextFrame < 0 || !onTicks || tps != stepTicks || jumped) {
            const std::int64_t from = jumped ? now : std::max(now, lastFrame + 1);
            nextStep = static_cast<std::int64_t>(std::ceil(line.tickAt(from) / tps - 1e-6));
            if (onLine() <= lastFrame && !jumped) ++nextStep;
        }
        nextFrame = onLine();   // where the line has it now: the tempo may have moved
    } else {
        nextFrame = lastFrame < 0 ? now : std::max(now, lastFrame + static_cast<std::int64_t>(std::llround(stepFrames)));
    }
    onTicks = ticks;
    stepTicks = tps;
    if (nextFrame < now - static_cast<std::int64_t>(0.05 * line.rate)) {   // after a stall
        nextFrame = now;
        if (ticks) nextStep = static_cast<std::int64_t>(std::floor(line.tickAt(now) / tps));
    }
    while (nextFrame <= horizon) {
        const int note = nextNote(seq);
        const std::uint64_t at = static_cast<std::uint64_t>(std::max<std::int64_t>(1, nextFrame));
        // whatever the last step (a slower one, before the rate was turned up) still has on ends here
        for (Pending& p : offs)
            if (!p.sent) {
                p.frame = std::min(p.frame, nextFrame);
                out.off(*this, p.note, static_cast<std::uint64_t>(std::max<std::int64_t>(1, p.frame)));
                p.sent = true;
            }
        out.on(*this, note, velocity, at);
        sounding.set(static_cast<std::size_t>(note));
        const std::int64_t end = nextFrame + std::max<std::int64_t>(1, static_cast<std::int64_t>(stepFrames * std::clamp(gate, 0.05f, 0.95f)));
        const bool due = end <= horizon;
        if (due) out.off(*this, note, static_cast<std::uint64_t>(end));
        offs.push_back({note, end, due});
        lastFrame = nextFrame;
        if (ticks) {
            ++nextStep;
            nextFrame = onLine();
        } else {
            nextFrame += static_cast<std::int64_t>(std::llround(stepFrames));
        }
    }
}

void KeyArp::silence(Out& out)
{
    for (int n = 0; n < 128; ++n)
        if (sounding.test(static_cast<std::size_t>(n))) out.off(*this, n, 0);
    sounding.reset();
    offs.clear();
    order.clear();
    nextFrame = lastFrame = -1;
}
