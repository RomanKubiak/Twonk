#pragma once

/// @file Player.hpp
/// @brief Who plays the six voices: the keys, the pedal, the arpeggiator, UNISON and the chord.
#include <algorithm>
#include <array>
#include <cstdint>

#include "Voices.hpp"

namespace p6 {

class Player {
public:
    enum Mode { poly, unison, chord };
    enum Arp { arpOff, arpUp, arpUpDown, arpAssign };
    struct Setting {
        int mode = poly, arp = arpOff, octaves = 1;
        bool hold = false;
        double every = 0.25;                   ///< Quarter notes a step.
        float detune = 0.0f;                   ///< UNISON, 0..1.
        std::array<int, 5> intervals{};        ///< CHORD: over the key; 0 none.
    };

    explicit Player(Voices& v) : voices(v) {}

    void allOff()
    {
        keys = held = {};
        depth = 0, stacked = 0, down = 0, arpNote = -1, arpAt = -1;
        pedal = false;
        for (int v = 0; v < Voices::count; ++v) voices.stop(v), notes[v] = -1;
    }
    void set(const Setting& s)
    {
        if (s.mode != now.mode || (s.arp != arpOff) != (now.arp != arpOff)) allOff();
        if (now.hold && !s.hold) letGo();
        now = s;
        for (int v = 0; v < Voices::count; ++v)
            voices.detune(v, now.mode == unison ? (static_cast<float>(v) - 2.5f) / 2.5f * now.detune * now.detune * 0.5f / 12.0f : 0.0f);
    }
    void key(int note, float velocity)
    {
        const bool first = down == 0;
        if (!keys[note]) ++down;
        keys[note] = true;
        touch[note] = velocity;
        if (now.arp != arpOff) {
            if (first && now.hold) held = {}, depth = 0;   // new fingers: a new chord to hold
            if (depth == 0) began = true;
            add(note);
        } else held[note] = false, sound(note, velocity);
    }
    void release(int note)
    {
        if (!keys[note]) return;
        keys[note] = false, --down;
        if (pedal || (now.arp != arpOff && now.hold)) { held[note] = true; return; }
        end(note);
    }
    void sustain(bool on)
    {
        pedal = on;
        if (!on && !(now.arp != arpOff && now.hold)) letGo();
    }
    /// @brief The arpeggiator, asked every few samples: @p beat now, @p running the transport is.
    void clock(double beat, bool running)
    {
        if (now.arp == arpOff) return;
        if (depth == 0) {
            if (arpNote >= 0) quiet(arpNote), arpNote = -1;
            arpAt = -1;
            return;
        }
        if (began) {   // stopped, its clock starts with the first key; running, it keeps the song's
            began = false;
            from = running ? 0.0 : beat;
            step = running ? static_cast<std::int64_t>(std::floor(beat / now.every)) : -1;
        }
        const double at = (beat - from) / now.every;
        const auto n = static_cast<std::int64_t>(std::floor(at));
        if (n != step) {
            step = n;
            if (arpNote >= 0) quiet(arpNote);
            arpNote = next();
            sound(arpNote, touch[static_cast<std::size_t>(arpKey)]);
        } else if (arpNote >= 0 && at - static_cast<double>(n) > 0.5) quiet(arpNote), arpNote = -1;
    }
    bool resting() const { return down == 0 && depth == 0; }
    /// @brief The note voice @p v holds, -1 for none.
    int noteOf(int v) const { return voices.gated(v) ? notes[static_cast<std::size_t>(v)] : -1; }

private:
    void add(int note)
    {
        for (int i = 0; i < depth; ++i)
            if (order[static_cast<std::size_t>(i)] == note) return;
        if (depth < static_cast<int>(order.size())) order[static_cast<std::size_t>(depth++)] = note;
    }
    void end(int note)
    {
        held[note] = false;
        if (now.arp != arpOff) {
            const auto last = std::remove(order.begin(), order.begin() + depth, note);
            depth = static_cast<int>(last - order.begin());
        } else quiet(note);
    }
    void letGo()
    {
        for (int n = 0; n < 128; ++n)
            if (held[n] && !keys[n]) end(n);
    }
    int next()
    {
        std::array<int, 32> line = order;
        if (now.arp != arpAssign) std::sort(line.begin(), line.begin() + depth);
        const int all = depth * std::max(1, now.octaves), turn = now.arp == arpUpDown && all > 1 ? 2 * all - 2 : all;
        arpAt = (arpAt + 1) % turn;
        const int i = arpAt < all ? arpAt : turn - arpAt;
        arpKey = line[static_cast<std::size_t>(i % depth)];
        return std::min(127, arpKey + 12 * (i / depth));
    }
    /// @brief One note on the voices, as UNISON and the chord have it.
    void sound(int note, float velocity)
    {
        if (now.mode != poly) {
            for (int i = 0; i < stacked; ++i)
                if (stack[static_cast<std::size_t>(i)] == note) std::copy(stack.begin() + i + 1, stack.begin() + stacked, stack.begin() + i), --stacked;
            if (stacked == static_cast<int>(stack.size())) std::copy(stack.begin() + 1, stack.end(), stack.begin()), --stacked;
            stack[static_cast<std::size_t>(stacked++)] = note;
            together(note, velocity, true);
            return;
        }
        int v = -1;
        for (int i = 0; i < Voices::count; ++i)
            if (notes[i] == note) v = i;                        // the voice that last had it
        for (int i = 1; v < 0 && i <= Voices::count; ++i)
            if (const int w = (last + i) % Voices::count; !voices.gated(w)) v = w;   // the next one free, all in turn
        if (v < 0) v = static_cast<int>(std::min_element(since.begin(), since.end()) - since.begin());   // the oldest
        last = v, notes[v] = note, since[v] = ++count;
        voices.start(v, note, velocity);
    }
    void quiet(int note)
    {
        if (now.mode != poly) {
            const bool top = stacked > 0 && stack[static_cast<std::size_t>(stacked - 1)] == note;
            stacked = static_cast<int>(std::remove(stack.begin(), stack.begin() + stacked, note) - stack.begin());
            if (stacked == 0) for (int v = 0; v < Voices::count; ++v) voices.stop(v);
            else if (top) together(stack[static_cast<std::size_t>(stacked - 1)], 0.0f, false);
            return;
        }
        for (int v = 0; v < Voices::count; ++v)
            if (notes[v] == note) voices.stop(v);
    }
    void together(int note, float velocity, bool begin)
    {
        for (int v = 0; v < Voices::count; ++v) {
            int n = note;
            if (now.mode == chord && v > 0) {
                const int over = now.intervals[static_cast<std::size_t>(v - 1)];
                if (over == 0) { voices.stop(v), notes[v] = -1; continue; }
                n = std::clamp(note + over, 0, 127);
            }
            notes[v] = n;
            if (begin) voices.start(v, n, velocity);
            else voices.move(v, static_cast<float>(n));
        }
    }

    Voices& voices;
    Setting now;
    std::array<bool, 128> keys{}, held{};      // under a finger; under the pedal or HOLD only
    std::array<float, 128> touch{};
    std::array<int, 32> order{};               // the arpeggiator's notes, as they came
    std::array<int, 16> stack{};               // UNISON's and the chord's keys, the newest last
    std::array<int, Voices::count> notes{-1, -1, -1, -1, -1, -1};
    std::array<std::uint64_t, Voices::count> since{};
    std::uint64_t count = 0;
    int depth = 0, stacked = 0, down = 0, last = -1, arpNote = -1, arpKey = 0, arpAt = -1;
    double from = 0.0;
    std::int64_t step = 0;
    bool pedal = false, began = false;
};

}  // namespace p6
