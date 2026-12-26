#pragma once

#include "Rack.hpp"

/// @file Scope.hpp
/// @brief SCOPE: an oscilloscope of two channels. The cell keeps the sweep, the panel draws it (cell::Trace).
///
/// A sweep is @ref columns columns, each the least and the most the signal was in its time: so what is faster than the
/// screen shows as a band, and no spike is lost. Quicker than a sample a column it is a line between the samples.
namespace rack {

class Scope final : public Module {
public:
    static constexpr int columns = cell::tracePoints / 2;
    enum Knob { pos1, pos2, level };
    enum Setting { time, volts1, volts2, source, slope, view, hold };
    enum Source { ch1, ch2, external, freely };
    static constexpr std::array<double, 13> times{0.1, 0.2, 0.5, 1, 2, 5, 10, 20, 50, 100, 200, 500, 1000};   ///< ms a division, ten of them
    static constexpr std::array<double, 7> steps{0.1, 0.2, 0.5, 1, 2, 5, 10};                                  ///< V a division, eight of them

    void prepare(double r) override { rate = r, clear(); }
    void clear() override
    {
        for (Channel& c : channels) c = {};
        trigger = {}, sweeping = false, waited = 0.0, fresh = true;
    }
    void set(const float* k, const float* s) override
    {
        const auto now = [s](int i) { return static_cast<int>(std::lround(s[i])); };
        const double was = length;
        length = times[static_cast<std::size_t>(std::clamp(now(time), 0, static_cast<int>(times.size()) - 1))] * 0.01 * rate;
        if (length != was || now(source) != from) sweeping = false, waited = 0.0;
        from = now(source), falling = now(slope) == 1, held = now(hold) == 1, at = static_cast<double>(k[level]);
    }
    void sample(int) override
    {
        for (std::size_t c = 0; c < 2; ++c) channels[c].listen(in[c], rate);
        // the trigger: through the level, from a little on its other side
        const double t = falling ? -in[static_cast<std::size_t>(std::min(from, 2))] : in[static_cast<std::size_t>(std::min(from, 2))], l = falling ? -at : at;
        const bool crossed = trigger.ready && t >= l && trigger.last < l;
        const double since = crossed ? (t - l) / (t - trigger.last) : 0.0;   // samples ago
        if (crossed) trigger.ready = false;
        if (t < l - 0.02) trigger.ready = true;
        trigger.last = t;
        if (!held) {
            if (!sweeping) {
                ++waited;
                if (from == freely || crossed || waited > std::clamp(2.0 * length, 0.25 * rate, 2.0 * rate)) sweeping = true, moment = since, column = -1, shown = 0;
            }
            if (sweeping) sweep();
        }
        for (std::size_t c = 0; c < 2; ++c) channels[c].last = in[c];
    }
    /// @brief Give the panel what is new: a whole sweep, or as far as a slow one is.
    void show(cell::Trace* to)
    {
        if (!fresh) return;
        fresh = false;
        for (std::size_t c = 0; c < 2; ++c) to[c].write(channels[c].screen.data(), cell::tracePoints);
    }
    double hertz(std::size_t c) const { return channels[c].hz; }
    bool text(bool knob, int i, float v, char* to, std::size_t size) const override
    {
        if (knob || i > volts2) return false;
        const std::size_t n = static_cast<std::size_t>(std::max(0L, std::lround(v)));
        if (i == time) {
            const double ms = times[std::min(n, times.size() - 1)];
            std::snprintf(to, size, ms < 1000.0 ? "%g ms" : "%g s", ms < 1000.0 ? ms : ms * 0.001);
        } else std::snprintf(to, size, "%g V", steps[std::min(n, steps.size() - 1)]);
        return true;
    }

private:
    struct Channel {
        double last = 0.0, low = 0.0, high = 0.0;
        std::array<float, cell::tracePoints> screen{};
        // its frequency: the times it rises through its middle, over a quarter of a second or as long as two take
        double hz = 0.0, least = 1e9, most = -1e9, middle = 0.0, swing = 0.0, clock = 0.0, first = -1.0, latest = 0.0, before = 0.0;
        int count = 0;
        bool under = false;
        void listen(double x, double rate)
        {
            least = std::min(least, x), most = std::max(most, x);
            if (x < middle - 0.1 * swing) under = true;
            if (under && x >= middle && x > before) {
                under = false, latest = clock - (x - middle) / (x - before), ++count;
                if (first < 0.0) first = latest;
            }
            before = x;
            if (++clock < 0.25 * rate || (count < 3 && clock < 4.0 * rate && !(most - least < 0.01))) return;
            hz = count >= 2 && swing > 0.01 ? (count - 1) * rate / (latest - first) : 0.0;
            middle = 0.5 * (least + most), swing = most - least;
            least = 1e9, most = -1e9, clock = 0.0, first = -1.0, count = 0;
        }
    };
    /// @brief One sample more of the sweep: @ref moment is how long after its start this one is.
    void sweep()
    {
        const double step = length / columns;
        if (step >= 1.0) {
            const int now = static_cast<int>(moment / step);
            for (std::size_t c = 0; c < 2; ++c) {
                Channel& ch = channels[c];
                if (now != column) {
                    if (column >= 0 && column < columns) put(ch, column, ch.low, ch.high);
                    ch.low = ch.high = column < 0 ? in[c] : ch.last;   // from where it was: the line has no gaps
                }
                ch.low = std::min(ch.low, in[c]), ch.high = std::max(ch.high, in[c]);
            }
            column = now;
        } else
            for (; (column + 1) * step <= moment && column + 1 < columns; ) {
                ++column;
                const double back = moment - column * step;   // samples before this one: less than one, but for the first
                for (std::size_t c = 0; c < 2; ++c) {
                    const double x = in[c] + (channels[c].last - in[c]) * std::min(1.0, back);
                    put(channels[c], column, x, x);
                }
            }
        if (column >= (step >= 1.0 ? columns : columns - 1)) sweeping = false, waited = 0.0, fresh = true;
        else if (++shown > rate / 30.0 && length > 0.1 * rate) shown = 0.0, fresh = true;
        ++moment;
    }
    static void put(Channel& c, int column, double low, double high) { c.screen[static_cast<std::size_t>(2 * column)] = static_cast<float>(low), c.screen[static_cast<std::size_t>(2 * column + 1)] = static_cast<float>(high); }

    struct Trigger {
        double last = 0.0;
        bool ready = false;
    } trigger;
    std::array<Channel, 2> channels;
    double rate = 48000.0, length = 960.0, at = 0.0, moment = 0.0, waited = 0.0, shown = 0.0;
    int from = 0, column = -1;
    bool falling = false, held = false, sweeping = false, fresh = false;
};
inline Panel scopePanel()
{
    return {"sc",
            {{"pos1", "POSITION 1", -4, 4, 0, {}, "%+.1f DIV"}, {"pos2", "POSITION 2", -4, 4, 0, {}, "%+.1f DIV"}, {"level", "LEVEL", -10, 10, 0, {}, "%+.2f V"}},
            {{"time", "TIME/DIV", 0, 12, 4}, {"volts1", "1 V/DIV", 0, 6, 4}, {"volts2", "2 V/DIV", 0, 6, 4}, {"source", "TRIGGER", 0, 3, 0, {"CH 1", "CH 2", "EXT", "FREE"}},
             {"slope", "SLOPE", 0, 1, 0, {"RISING", "FALLING"}}, {"view", "VIEW", 0, 1, 0, {"TIME", "X-Y"}}, {"hold", "SWEEP", 0, 1, 0, {"RUN", "HOLD"}}},
            {{"in1", "CH 1"}, {"in2", "CH 2"}, {"ext", "EXT"}},
            {}};
}

}  // namespace rack
