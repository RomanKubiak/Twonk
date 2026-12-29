#include "KeyTrigger.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>

/// @file KeyTrigger.cpp
/// @brief Sequencers played from the keyboard.

namespace {
constexpr int quantizeOf[KeyTrigger::quantizeCount] = {0, 6, 12, 24, 48, 96, 192};
constexpr const char* quantizeNames[KeyTrigger::quantizeCount] = {"OFF", "1/16", "1/8", "1/4", "1/2", "1 BAR", "2 BARS"};
constexpr const char* modeNames[KeyTrigger::modeCount] = {"OFF", "GATE", "LATCH", "ONCE"};
}  // namespace

const char* KeyTrigger::modeName(int m) { return modeNames[std::clamp(m, 0, modeCount - 1)]; }
const char* KeyTrigger::quantizeName(int q) { return quantizeNames[std::clamp(q, 0, quantizeCount - 1)]; }
int KeyTrigger::quantizeTicks(int q) { return quantizeOf[std::clamp(q, 0, quantizeCount - 1)]; }

std::string KeyTrigger::save() const
{
    std::ostringstream o;
    o << mode << ' ' << quantize << ' ' << runOn << ' ' << each << ' ' << transpose << ' ' << zero << ' ' << first << ' ' << channel << ' ' << always;
    return o.str();
}

void KeyTrigger::load(const std::string& line)
{
    std::istringstream in(line);
    const auto next = [&in](int now, int lo, int hi) {
        int v = now;
        return in >> v ? std::clamp(v, lo, hi) : now;
    };
    mode = next(mode, 0, modeCount - 1);
    quantize = next(quantize, 0, quantizeCount - 1);
    runOn = next(runOn, 0, 1) != 0;
    each = next(each, 0, 1) != 0;
    transpose = next(transpose, 0, 1) != 0;
    zero = next(zero, 0, 127);
    first = next(first, 0, 127);
    channel = next(channel, 0, 16);
    always = next(always, 0, 1) != 0;
    letGo();
}

void KeyTrigger::letGo()
{
    // what plays is stopped by the next tick, not forgotten: its notes are still to be let go of
    for (int k = 0; k < maxLanes; ++k) {
        Lane& l = lane_[static_cast<std::size_t>(k)];
        l = Lane{};
        if (on & laneBit(k)) l.stop = 0;
    }
    held.clear();
    shift = 0;
}

std::int64_t KeyTrigger::boundary(double at, std::int64_t next) const
{
    const int q = quantizeTicks(quantize);
    if (q == 0) return next;
    const std::int64_t b = static_cast<std::int64_t>(std::floor(at / q)) * q;
    const double grace = std::min(static_cast<double>(q) / 4.0, 6.0);
    return at - static_cast<double>(b) <= grace ? b : b + q;
}

void KeyTrigger::strike(std::uint32_t lanes, int note, double at, std::int64_t next)
{
    const std::int64_t when = standing ? withTransport : boundary(at, next);
    for (int k = 0; k < maxLanes; ++k) {
        if (!(lanes & laneBit(k))) continue;
        Lane& l = lane_[static_cast<std::size_t>(k)];
        l.start = when;
        l.key = note;
    }
}

void KeyTrigger::lift(std::uint32_t lanes, std::int64_t next)
{
    for (int k = 0; k < maxLanes; ++k) {
        if (!(lanes & laneBit(k))) continue;
        Lane& l = lane_[static_cast<std::size_t>(k)];
        l.start = never;
        l.key = -1;
        if (on & laneBit(k)) l.stop = std::min(l.stop, next);
    }
}

void KeyTrigger::key(bool down, int note, double at, std::int64_t next, int lanes)
{
    if (!active()) return;
    if (each) {
        const int k = note - first;
        if (k < 0 || k >= std::min(lanes, maxLanes)) {   // no lane's: it transposes
            if (down && transpose) shift = note - zero;
            return;
        }
        const std::uint32_t bit = laneBit(k);
        const bool going = (on & bit) || pending(k);
        if (down) {
            if (mode == latch && going) lift(bit, standing ? 0 : std::max(next, boundary(at, next)));
            else strike(bit, note, at, next);
        } else if (mode == gate) {
            lift(bit, next);
        }
        return;
    }
    const std::uint32_t all = (std::uint32_t{1} << std::min(lanes, maxLanes)) - 1u;
    const bool going = (on & all) || pending(0);
    int* const was = std::find(held.begin(), held.end(), note);
    if (down) {
        if (was != held.end()) held.erase(was);
        held.push_back(note);
        if (mode == latch && going && lane_[0].key == note) {   // the same key again
            lift(all, standing ? 0 : std::max(next, boundary(at, next)));
            return;
        }
        if (transpose) shift = note - zero;
        // while it plays another key only transposes; without TRANSPOSE it starts it again
        if (!going || !transpose || mode == once) strike(all, note, at, next);
        else for (Lane& l : lane_) l.key = note;
        return;
    }
    if (was != held.end()) held.erase(was);
    if (mode != gate) return;
    if (held.empty()) lift(all, next);
    else if (transpose) shift = held.back() - zero;   // back to the key still down
}

void KeyTrigger::rewind()
{
    for (int k = 0; k < maxLanes; ++k) {
        Lane& l = lane_[static_cast<std::size_t>(k)];
        const bool again = ((on & laneBit(k)) || l.start != never) && mode != once && l.key >= 0;
        l.start = again ? withTransport : never;
        l.stop = never;
    }
    on = 0;
    standing = true;
}

void KeyTrigger::ready(std::int64_t tick)
{
    standing = false;
    for (Lane& l : lane_)
        if (l.start == withTransport) l.start = tick;
}

KeyTrigger::Change KeyTrigger::at(std::int64_t tick)
{
    Change c;
    for (int k = 0; k < maxLanes; ++k) {
        Lane& l = lane_[static_cast<std::size_t>(k)];
        const std::uint32_t bit = laneBit(k);
        if ((on & bit) && tick >= l.stop) {
            on &= ~bit;
            c.stopped |= bit;
        }
        if (l.stop != never && tick >= l.stop) l.stop = never;
        if (tick >= l.start) {
            if (on & bit) c.stopped |= bit;
            on |= bit;
            c.started |= bit;
            c.origin[static_cast<std::size_t>(k)] = l.start;
            l.start = never;
            l.stop = never;
        }
    }
    return c;
}

// ---------------------------------------------------------------- the sink

void LaneSink::noteOnAt(int target, int note, int velocity, std::uint64_t frame)
{
    if (silent()) return;
    const int sent = std::clamp(note + shift, 0, 127);
    sounding.push_back({target, note, sent, current});
    to.lane(current);
    to.noteOnAt(target, sent, velocity, frame);
}

void LaneSink::noteOffAt(int target, int note, std::uint64_t frame)
{
    // the one struck first: a note tied into the same one again has two
    for (SoundingNote& s : sounding)
        if (s.target == target && s.note == note && s.lane == current) {
            const int sent = s.sent;
            sounding.erase(&s);
            to.noteOffAt(target, sent, frame);
            return;
        }
}

void LaneSink::shortAt(int target, int status, int data1, int data2, std::uint64_t frame)
{
    if (!silent()) to.shortAt(target, status, data1, data2, frame);
}

void LaneSink::hit(const Hit& h)
{
    if (silent()) return;
    Hit moved = h;
    moved.lane = current;
    moved.note = std::clamp(h.note + shift, 0, 127);
    to.hit(moved);
}

void LaneSink::release(std::uint32_t lanes, std::uint64_t frame)
{
    for (std::size_t k = 0; k < sounding.size();) {
        const SoundingNote s = sounding[k];
        if (!((lanes >> s.lane) & 1u)) {
            ++k;
            continue;
        }
        to.noteOffAt(s.target, s.sent, frame);
        sounding.erase(&sounding[k]);
    }
}
