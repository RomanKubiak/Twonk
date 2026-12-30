#include "PolySeq.hpp"

#include "NOTES/KeyArp.hpp"
#include "CELLS/Synths.hpp"
#include "NOTES/SEQ1601/Seq1601.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <sstream>
#include <utility>

/// @file PolySeq.cpp
/// @brief The POLY page's step sequencer: its notes edited, played and recorded, its session record.

namespace {
std::size_t at(int i) { return static_cast<std::size_t>(i); }
template <class T, class F> void eraseIf(std::vector<T>& v, F gone) { v.erase(std::remove_if(v.begin(), v.end(), gone), v.end()); }
}  // namespace

const char* PolySeq::directionName(int d)
{
    static constexpr const char* names[directions] = {"FORWARD", "BACK", "PINGPONG", "RANDOM"};
    return names[std::clamp(d, 0, directions - 1)];
}

PolySeq& PolySeq::of(int i)
{
    static_assert(polys == synths::each && Seq1601::chip8 - Seq1601::chip1 + 1 == chips);
    static std::array<std::unique_ptr<PolySeq>, count> all;
    const std::size_t k = at(std::clamp(i, 0, count - 1));
    if (!all[k]) all[k] = std::make_unique<PolySeq>(static_cast<int>(k));
    return *all[k];
}

int PolySeq::target(int i) { return i < polys ? Seq1601::synthTarget(synths::poly, i) : Seq1601::chip1 + i - polys; }
std::string PolySeq::owner(int i) { return i < polys ? synths::owner(synths::poly, i) : "chip." + std::to_string(i - polys + 1); }

// --- the session --------------------------------------------------------------------------------------------
void PolySeq::reset()
{
    grid = {};
    run = always = false;
    division = 14, length = 16, direction = forward, transpose = 0;
    gate = 0.9f;
}
void PolySeq::resetAll()
{
    for (int i = 0; i < count; ++i) of(i).reset();
}
std::string PolySeq::settings() const
{
    char g[16];
    std::snprintf(g, sizeof g, "%g", static_cast<double>(gate));
    std::string out = std::string("run=") + (run ? "1" : "0") + " always=" + (always ? "1" : "0") + " step=" + KeyArp::divisionName(division) + " len=" + std::to_string(length) +
                      " dir=" + directionName(direction) + " gate=" + g + " shift=" + std::to_string(transpose) + " notes=";
    bool first = true;
    for (int l = 0; l < lanes; ++l)
        for (int s = 0; s < maxSteps; ++s) {
            const Note& n = grid[at(l)][at(s)];
            if (n.pitch < 0) continue;
            if (!std::exchange(first, false)) out += ',';
            out += std::to_string(l) + ":" + std::to_string(s) + ":" + std::to_string(n.pitch) + ":" + std::to_string(n.length) + ":" + std::to_string(n.velocity);
        }
    return out;
}
std::string PolySeq::capture()
{
    static const std::string defaults = PolySeq(0).settings();
    std::string out;
    for (int i = 0; i < count; ++i)
        if (const std::string s = of(i).settings(); s != defaults) out += (i < polys ? "polyseq " + std::to_string(i + 1) : "chipseq " + std::to_string(i - polys + 1)) + " " + s + "\n";
    return out;
}
void PolySeq::restore(const std::string& record, bool chip)
{
    std::istringstream in(record);
    int which = 0;
    if (!(in >> which) || which < 1 || which > (chip ? chips : polys)) return;
    std::string rest;
    std::getline(in, rest);
    of(which - 1 + (chip ? polys : 0)).apply(rest);
}
void PolySeq::apply(const std::string& fields)
{
    reset();
    std::istringstream in(fields);
    std::string field;
    while (in >> field) {
        const std::size_t equals = field.find('=');
        if (equals == std::string::npos) continue;
        const std::string name = field.substr(0, equals), value = field.substr(equals + 1);
        const int n = std::atoi(value.c_str());
        if (name == "run") run = n == 1;
        else if (name == "always") always = n == 1;
        else if (name == "len") length = std::clamp(n, 1, maxSteps);
        else if (name == "shift") transpose = std::clamp(n, -48, 48);
        else if (name == "gate") gate = std::clamp(static_cast<float>(std::atof(value.c_str())), 0.05f, 1.0f);
        else if (name == "step") {
            for (int d = 0; d < KeyArp::divisionCount; ++d)
                if (value == KeyArp::divisionName(d)) division = d;
        } else if (name == "dir") {
            for (int d = 0; d < directions; ++d)
                if (value == directionName(d)) direction = d;
        } else if (name == "notes") {
            std::istringstream list(value);
            std::string one;
            while (std::getline(list, one, ',')) {
                int l = -1, s = -1, p = -1, len = 1, v = 100;
                if (std::sscanf(one.c_str(), "%d:%d:%d:%d:%d", &l, &s, &p, &len, &v) != 5) continue;
                if (l < 0 || l >= lanes || s < 0 || s >= maxSteps || p < 0 || p > 127) continue;
                grid[at(l)][at(s)] = {p, std::clamp(len, 1, maxSteps - s), std::clamp(v, 1, 127)};
            }
        }
    }
    for (auto& lane : grid)   // a file written by hand: no two of a lane at once
        for (int s = 0, last = -1; s < maxSteps; ++s)
            if (lane[at(s)].pitch >= 0) {
                if (last >= 0) lane[at(last)].length = std::min(lane[at(last)].length, s - last);
                last = s;
            }
}

// --- the notes ------------------------------------------------------------------------------------------------
bool PolySeq::empty() const { return grid == Grid{}; }

int PolySeq::covering(int lane, int step) const
{
    for (int s = step; s >= 0; --s)
        if (const Note& n = grid[at(lane)][at(s)]; n.pitch >= 0) return s + n.length > step ? s : -1;
    return -1;
}
int PolySeq::find(int step, int pitch) const
{
    for (int l = 0; l < lanes; ++l)
        if (grid[at(l)][at(step)].pitch == pitch) return l;
    return -1;
}
std::vector<int> PolySeq::pitchesAt(int step) const
{
    std::vector<int> out;
    for (const auto& lane : grid)
        if (lane[at(step)].pitch >= 0) out.push_back(lane[at(step)].pitch);
    std::sort(out.begin(), out.end());
    return out;
}

namespace {
/// @brief How many steps from @p step are free on a lane before its next note.
int room(const std::array<PolySeq::Note, PolySeq::maxSteps>& lane, int step)
{
    for (int s = step + 1; s < PolySeq::maxSteps; ++s)
        if (lane[at(s)].pitch >= 0) return s - step;
    return PolySeq::maxSteps - step;
}
}  // namespace

int PolySeq::put(int step, int pitch, int len, int velocity)
{
    if (step < 0 || step >= maxSteps || pitch < 0 || pitch > 127) return -1;
    len = std::clamp(len, 1, maxSteps - step);
    velocity = std::clamp(velocity, 1, 127);
    if (const int l = find(step, pitch); l >= 0) {   // there: as this one
        grid[at(l)][at(step)].velocity = velocity;
        return setLength(l, step, len);
    }
    int best = -1, most = 0;
    for (int l = 0; l < lanes; ++l) {   // the first with room for all of it, else the one with the most
        if (covering(l, step) >= 0) continue;
        const int r = std::min(len, room(grid[at(l)], step));
        if (r > most) best = l, most = r;
    }
    if (best < 0)
        for (int l = 0; l < lanes && best < 0; ++l)
            if (const int s = covering(l, step); s >= 0 && s < step) grid[at(l)][at(s)].length = step - s, best = l;
    if (best < 0) return -1;
    grid[at(best)][at(step)] = {pitch, std::min(len, room(grid[at(best)], step)), velocity};
    return best;
}

void PolySeq::clearStep(int step)
{
    for (int l = 0; l < lanes; ++l)
        if (const int s = covering(l, step); s >= 0) {
            if (s == step) erase(l, s);
            else grid[at(l)][at(s)].length = step - s;
        }
}

int PolySeq::setLength(int lane, int step, int len)
{
    Note& n = grid[at(lane)][at(step)];
    if (n.pitch < 0) return -1;
    len = std::clamp(len, 1, maxSteps - step);
    if (len > room(grid[at(lane)], step))
        for (int l = 0; l < lanes; ++l)
            if (l != lane && covering(l, step) < 0 && room(grid[at(l)], step) >= len) {
                grid[at(l)][at(step)] = {n.pitch, len, n.velocity};
                n = {};
                return l;
            }
    n.length = std::min(len, room(grid[at(lane)], step));
    return lane;
}

bool PolySeq::move(int lane, int step, int toLane, int toStep)
{
    if (toLane < 0 || toLane >= lanes || toStep < 0 || toStep >= maxSteps) return false;
    if (lane == toLane && step == toStep) return true;
    const Note n = grid[at(lane)][at(step)];
    if (n.pitch < 0) return false;
    if (toStep != step && find(toStep, n.pitch) >= 0) return false;   // it is there
    erase(lane, step);
    if (covering(toLane, toStep) >= 0) {   // on another: the two change places, or another lane takes it
        const Note there = grid[at(toLane)][at(toStep)];
        if (toStep == step && there.pitch >= 0) {
            grid[at(toLane)][at(step)] = {n.pitch, std::min(n.length, room(grid[at(toLane)], step)), n.velocity};
            grid[at(lane)][at(step)] = {there.pitch, std::min(there.length, room(grid[at(lane)], step)), there.velocity};
            return true;
        }
        for (int l = 0; l < lanes; ++l)
            if (covering(l, toStep) < 0) {
                grid[at(l)][at(toStep)] = {n.pitch, std::min(n.length, room(grid[at(l)], toStep)), n.velocity};
                return true;
            }
        grid[at(lane)][at(step)] = n;
        return false;
    }
    grid[at(toLane)][at(toStep)] = {n.pitch, std::min(std::min(n.length, maxSteps - toStep), room(grid[at(toLane)], toStep)), n.velocity};
    return true;
}

void PolySeq::shiftPitch(int from, int to, int semitones)
{
    for (const auto& lane : grid)
        for (int s = from; s <= to; ++s)
            if (const int p = lane[at(s)].pitch; p >= 0 && (p + semitones < 0 || p + semitones > 127)) return;
    for (auto& lane : grid)
        for (int s = from; s <= to; ++s)
            if (lane[at(s)].pitch >= 0) lane[at(s)].pitch += semitones;
}

void PolySeq::twice()
{
    if (length * 2 > maxSteps) return;
    for (auto& lane : grid)
        for (int s = 0; s < length; ++s) {
            lane[at(s)].length = std::min(lane[at(s)].length, length - s);
            lane[at(s + length)] = lane[at(s)];
        }
    length *= 2;
}

std::vector<std::pair<int, PolySeq::Note>> PolySeq::copy(int from, int to) const
{
    std::vector<std::pair<int, Note>> out;
    for (int s = from; s <= to; ++s)
        for (const auto& lane : grid)
            if (lane[at(s)].pitch >= 0) out.emplace_back(s - from, lane[at(s)]);
    return out;
}
void PolySeq::paste(const std::vector<std::pair<int, Note>>& what, int steps, int to)
{
    for (int s = to; s < std::min(maxSteps, to + steps); ++s) clearStep(s);
    for (const auto& [s, n] : what)
        if (to + s < maxSteps) put(to + s, n.pitch, n.length, n.velocity);
}

// --- playing ----------------------------------------------------------------------------------------------------
int PolySeq::position(std::int64_t n) const
{
    const std::int64_t len = std::clamp(length, 1, maxSteps);
    const auto in = [](std::int64_t v, std::int64_t m) { return (v % m + m) % m; };
    switch (direction) {
    case back: return static_cast<int>(len - 1 - in(n, len));
    case pingPong: {   // both ends twice: a note as long as the pattern sounds each way
        const std::int64_t k = in(n, 2 * len);
        return static_cast<int>(k < len ? k : 2 * len - 1 - k);
    }
    case random: {
        std::uint64_t x = static_cast<std::uint64_t>(n) * 0x9E3779B97F4A7C15ull;
        x ^= x >> 31, x *= 0xBF58476D1CE4E5B9ull, x ^= x >> 29;
        return static_cast<int>(x % static_cast<std::uint64_t>(len));
    }
    default: return static_cast<int>(in(n, len));
    }
}

double PolySeq::endOf(const Sounding& s, double tps) const
{
    const Note& n = grid[at(s.lane)][at(s.step)];
    if (n.pitch != s.pitch) return -1e18;   // deleted under it
    return s.from + (static_cast<double>(std::min(n.length, std::max(1, length - s.step)) - 1) + static_cast<double>(std::clamp(gate, 0.05f, 1.0f))) * tps;
}

std::bitset<128> PolySeq::sounding() const
{
    std::bitset<128> b;
    for (const Sounding& s : on) b.set(at(s.sent));
    return b;
}

void PolySeq::silence(Out& out, std::uint64_t frame)
{
    for (const Sounding& s : on) out.off(index, s.sent, frame);
    on.clear();
    going = false;
    playing = -1.0;
}

void PolySeq::pump(Out& out, std::int64_t now, std::int64_t horizon, const TransportLine::Snapshot& transport)
{
    if (!run || !(transport.running || always)) {
        if (going || !on.empty()) silence(out);
        return;
    }
    // the transport's line, or its own from the step it was started on
    if (going && onLine != transport.running) silence(out);
    if (!transport.running) {
        if (!going) free = {true, now, 0.0, transport.bpm, transport.rate};
        else if (free.bpm != transport.bpm || free.rate != transport.rate) free = {true, now, free.tickAt(now), transport.bpm, transport.rate};
    }
    const TransportLine::Snapshot& line = transport.running ? transport : free;
    const double tps = KeyArp::divisionTicks(division), nowTick = line.tickAt(now), until = line.tickAt(horizon), slack = 0.1 * line.rate * line.ticksPerFrame();
    if (going && (tps != ticksPerStep || doneTo > until + slack || doneTo < nowTick - slack)) silence(out);   // another step, a jump, a stall
    if (!going) doneTo = nowTick - 1e-5;
    going = true, onLine = transport.running, ticksPerStep = tps;
    secondsPerStep = tps / std::max(1e-9, line.ticksPerFrame()) / line.rate;

    const auto frameOf = [&](double tick) { return static_cast<std::uint64_t>(std::max(1.0, std::round(line.frameAt(tick)))); };
    const auto endUpTo = [&](double tick) {   // a note's end, a hair before a next one that starts there
        eraseIf(on, [&](const Sounding& s) {
            const double end = endOf(s, tps);
            if (end > tick + 1e-6) return false;
            const double hair = 0.001 * line.rate;
            out.off(index, s.sent, end < nowTick ? 0 : static_cast<std::uint64_t>(std::max(1.0, std::round(line.frameAt(end) - hair))));
            return true;
        });
    };
    for (std::int64_t n = static_cast<std::int64_t>(std::floor(doneTo / tps + 1e-9)) + 1; static_cast<double>(n) * tps <= until; ++n) {
        if (n < 0) continue;
        const double tick = static_cast<double>(n) * tps;
        endUpTo(tick);
        const int p = position(n);
        const bool backwards = direction == back || (direction == pingPong && n / std::max(1, length) % 2 == 1);
        for (int l = 0; l < lanes; ++l) {
            int s = p;
            if (backwards) {   // it is come upon from its end
                s = covering(l, p);
                if (s >= 0 && std::min(length, s + grid[at(l)][at(s)].length) - 1 != p) s = -1;
            }
            if (s < 0 || grid[at(l)][at(s)].pitch < 0) continue;
            const Note& note = grid[at(l)][at(s)];
            const int sent = std::clamp(note.pitch + transpose, 0, 127);
            eraseIf(on, [&](const Sounding& o) {   // its lane's last, and the same key on another
                if (o.lane != l && o.sent != sent) return false;
                out.off(index, o.sent, static_cast<std::uint64_t>(std::max(1.0, std::round(line.frameAt(tick) - 0.001 * line.rate))));
                return true;
            });
            out.on(index, sent, note.velocity, frameOf(tick));
            on.push_back({l, s, note.pitch, sent, tick});
        }
    }
    endUpTo(until);
    doneTo = std::max(doneTo, until);
    if (nowTick < 0.0) { playing = -1.0; return; }
    const double steps = nowTick / tps, whole = std::floor(steps);
    playing = static_cast<double>(position(static_cast<std::int64_t>(whole))) + steps - whole;
}

// --- recording ------------------------------------------------------------------------------------------------------
std::array<PolySeqTarget::Kept, rec::Recorder::most> PolySeqTarget::kept{};

void PolySeqTarget::setPoly(bool on)
{
    static bool was = false;
    if (std::exchange(was, on) != on) kept = {};   // a chord's notes are not the two voices'
    poly = on;
}

void PolySeqTarget::write(int lane, int step, int note, int velocity)
{
    Kept& mine = kept[at(std::clamp(lane, 0, rec::Recorder::most - 1))];
    if (!poly) {   // one voice or two: what was there goes, but the other voice's
        const Kept other = kept[at(1 - std::clamp(lane, 0, 1))];
        for (int l = 0; l < PolySeq::lanes; ++l) {
            const int s = seq.covering(l, step);
            if (s < 0 || (s == other.step && seq.notes()[at(l)][at(s)].pitch == other.pitch && other.pitch != note)) continue;
            if (s == step) seq.erase(l, s);
            else seq.setLength(l, s, step - s);
        }
    }
    if (seq.put(step, note, 1, velocity) >= 0) mine = {step, note};
}
void PolySeqTarget::rest(int, int step) { seq.clearStep(step); }
void PolySeqTarget::setLength(int lane, int step, int length)
{
    const Kept& mine = kept[at(std::clamp(lane, 0, rec::Recorder::most - 1))];
    if (mine.step != step || mine.pitch < 0) return;
    if (const int l = seq.find(step, mine.pitch); l >= 0) seq.setLength(l, step, std::min(length, std::max(1, seq.length - step)));
}
void PolySeqTarget::clear(int, bool)
{
    seq.setNotes({});
    kept = {};
}
