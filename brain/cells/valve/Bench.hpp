#pragma once

/// @file Bench.hpp
/// @brief The synth's sockets with their tubes and op-amps in, and the parts around them: made on a thread of its own, as
///        a pair's table takes some tens of milliseconds, and handed to the sound whole.
#include <atomic>
#include <chrono>
#include <memory>
#include <thread>

#include <pthread.h>

#include "Design.hpp"
#include "Shelf.hpp"

namespace valve {

enum Socket { sOsc1, sOsc2, sShaper, sRingAmp, sRing, sFilter, sResonance, sVca, sMixer, sOutput, sIron, sockets };
constexpr const char* socketNames[sockets] = {"OSC 1", "OSC 2", "PULSE SUB FOLD", "RING AMP", "RING", "FILTER", "RESONANCE", "VCA", "MIXER", "OUTPUT", "RING IRON"};
constexpr int socketTubes[sockets] = {0, 0, 2, 2, 1, 1, 2, 3, 10, 10, 14};   ///< what the circuit was drawn for (ownTubes)
constexpr int socketHalves[sockets] = {1, 1, 26, 1, 4, 8, 2, 2, 0, 0, 0};  ///< tubes, or halves of twins, in each
constexpr int socketFloats[sockets] = {0, 0, 13, 0, 2, 8, 1, 1, 0, 0, 0};  ///< cathodes that do not stand on the ground

/// @brief An oscillator's core: a capacitor emptied by a transistor's current and filled in one stroke by its tube.
struct Core {
    bool gas = true;
    double stroke = 10e-6;    ///< seconds the stroke takes
    double highest = 4000.0;  ///< hertz: there the tube has no time left
    double jitter = 0.001;    ///< of the period
    double bend = 0.03;       ///< the ramp's: the current sags as the volts fall
    Stage out;                ///< a triode's wave goes out through its own plate
    Parts parts;
};

struct Bench {
    std::shared_ptr<const Shelf::Tubes> tubes;
    std::array<int, sockets> wanted{}, used{};
    bool matched = true;
    bool whole = true;        ///< for every supply; else only for the usual one, which is made sooner
    std::array<std::string, sockets> name, parts, warning;
    struct Load { double volts = 0.0, watts = 0.0, mostVolts = 1.0, mostWatts = 1.0; };
    std::array<Load, sockets> load;       ///< a plate's, at the usual supply, where that can be turned; 0 volts: it cannot
    std::array<bool, sockets> direct{};   ///< its heater is its cathode, and as quick
    Core osc[2];
    std::shared_ptr<const Pair> shaper, ring, resonance, vca;
    std::shared_ptr<const Folder> fold;   ///< of the shaper's tubes
    float sineDrive = 1.0f;   ///< how far the sub's triangle drives the shaper
    Stage ringAmp;
    std::shared_ptr<const Followers> filter;
    OpAmp mixer, output;
    std::shared_ptr<const Ring> diodes;   ///< the ring modulator where it is no tube, else null
    bool cleanAmp = false;                ///< an op-amp in front of it
    OpAmp ringOp;
    Transformer iron;
    double heaterWatts = 0.0, bulbs = 0.0;
};

inline std::string engineering(double x, const char* unit)
{
    static constexpr const char* names[] = {"P", "N", "U", "M", "", "K", "MEG"};   // capitals: the panel's letters have no others
    int k = 4;
    while (x < 0.9995 && k > 0) x *= 1000.0, --k;
    while (x >= 999.5 && k < 6) x *= 0.001, ++k;
    char t[32];
    std::snprintf(t, sizeof t, x < 9.95 && std::fabs(x - std::round(x)) > 0.05 ? "%.1f%s%s" : "%.0f%s%s", x, names[k], unit);
    return t;
}

/// @brief Whether @p t can stand in socket @p s: the ring modulator takes most kinds, each with a circuit of its own.
inline bool fits(const Tube& t, int s)
{
    if (!t.error.empty()) return false;
    switch (s) {
    case sOsc1: case sOsc2: return t.vacuum() || t.gas();
    case sMixer: case sOutput: return t.opAmp();
    case sIron: return t.is<Transformer>();
    case sRing: return t.vacuum() || t.is<Diode>() || t.is<Multiplier>();
    case sRingAmp: return t.vacuum() || t.opAmp();
    default: return t.vacuum();
    }
}

/// @brief One socket's tube, with the parts of its own or of the tube the circuit was drawn for.
inline void fill(Bench& b, int s, const Bench* before)
{
    const auto i = static_cast<std::size_t>(s);
    const Shelf::Tubes& all = *b.tubes;
    const int want = std::clamp(b.wanted[i], 0, shelfSize - 1);
    const Tube& asked = all[static_cast<std::size_t>(want)];
    const bool osc = s == sOsc1 || s == sOsc2;
    std::string refused = asked.name.empty() ? "EMPTY SOCKET" : !asked.error.empty() ? asked.error : fits(asked, s) ? "" : s == sIron ? "ONLY A TRANSFORMER" : s >= sMixer ? "ONLY AN OP-AMP" : asked.gas() ? "GAS: ONLY OSCILLATORS" : "DOES NOT FIT HERE";
    b.used[i] = refused.empty() ? want : socketTubes[s];
    const Tube& t = all[static_cast<std::size_t>(b.used[i])].error.empty() ? all[static_cast<std::size_t>(b.used[i])] : asked;
    const Tube& drawn = all[static_cast<std::size_t>(osc && !t.gas() ? 1 : socketTubes[s])];
    const Tube& made = b.matched || !drawn.grids() ? t : drawn;   // whose parts are there
    const auto same = [&] {
        return before && before->tubes == b.tubes && before->matched == b.matched && before->whole == b.whole && before->used[i] == b.used[i];
    };
    b.name[i] = asked.name.empty() ? "NO " + std::to_string(want) : asked.name;
    Parts p;
    double volts = 0.0, watts = 0.0;
    if (s == sIron) {
        b.iron = t.is<Transformer>() ? std::get<Transformer>(t.model) : Transformer{};
        b.parts[i] = b.iron.low <= 0.0 ? "NO TRANSFORMERS" : engineering(b.iron.low, "HZ") + " " + engineering(b.iron.high, "HZ") + " " + engineering(b.iron.full, "V");
    } else if (s == sRing && !t.vacuum()) {
        if (same()) b.diodes = before->diodes;
        else {
            auto r = std::make_shared<Ring>();
            if (t.is<Diode>()) r->diodes(std::get<Diode>(t.model));
            else r->chip(std::get<Multiplier>(t.model));
            b.diodes = r;
        }
        b.ring = nullptr;
        b.parts[i] = t.is<Diode>() ? "4 IN A RING" : "+-15V";
    } else if (s == sRingAmp && t.opAmp()) {
        b.cleanAmp = true, b.ringOp = std::get<OpAmp>(t.model);
        b.parts[i] = "+-15V " + engineering(b.ringOp.slew * 1e-6, "V/US");
    } else if (s >= sMixer) {
        const OpAmp o = t.opAmp() ? std::get<OpAmp>(t.model) : OpAmp{};
        (s == sMixer ? b.mixer : b.output) = o;
        b.parts[i] = "+-15V " + engineering(o.slew * 1e-6, "V/US");
    } else if (osc) {
        Core& c = b.osc[s];
        c.gas = t.gas();
        if (c.gas) {
            const Gas& g = std::get<Gas>(t.model);
            c.stroke = 12e-6 + 0.2 * g.deionise;
            c.highest = 0.12 / g.deionise;
            c.jitter = g.jitter;
            c.bend = 0.03;
            volts = 100.0;
            b.parts[i] = "100V 4.7NF 330R";
        } else {
            p = stageParts(made);
            const double over = 0.4 * p.supply;   // the volts it swings
            const auto filling = [&](const Tube& x) { return std::max(1e-7, x.at(std::max(0.0, x.bias(x.current, 0.5 * x.supply)), 0.6 * p.supply, p.screen).k); };
            p.cap = e12(std::max(100e-12, filling(made) * 8e-6 / over));
            c.stroke = p.cap * over / filling(t);
            c.highest = 0.3 / c.stroke;
            c.jitter = 0.0002;
            c.bend = 0.10;
            c.out.make(t, p);
            c.parts = p;
            volts = p.supply, watts = 0.3 * p.supply * p.current;
            b.parts[i] = engineering(p.supply, "V") + " " + engineering(p.load, "") + " " + engineering(p.cap, "F");
        }
    } else if (s == sRingAmp) {
        p = stageParts(made);
        b.ringAmp.make(t, p);
        volts = p.supply, watts = 0.3 * p.supply * p.current;
        b.parts[i] = engineering(p.supply, "V") + " " + engineering(p.current, "A") + " " + engineering(p.load, "");
    } else if (s == sFilter) {
        p = ladderParts(made);
        if (same()) b.filter = before->filter;
        else {
            auto f = std::make_shared<Followers>();
            f->make(t, p);
            if (!b.matched) f->measure(made, p);   // the currents stay what they were set for
            b.filter = f;
        }
        volts = p.supply, watts = p.supply * p.current;
        b.parts[i] = engineering(p.supply, "V") + " " + engineering(p.current, "A") + " " + engineering(p.cap, "F");
    } else {
        p = pairParts(made);
        auto& to = s == sShaper ? b.shaper : s == sRing ? b.ring : s == sResonance ? b.resonance : b.vca;
        const auto& from = !before ? to : s == sShaper ? before->shaper : s == sRing ? before->ring : s == sResonance ? before->resonance : before->vca;
        if (same()) {
            to = from;
            if (s == sShaper) b.sineDrive = before->sineDrive, b.fold = before->fold;
        } else {
            auto n = std::make_shared<Pair>();
            n->make(t, p, 0.03, b.whole);
            if (!b.matched && &made != &t) {   // what comes after it was set for the tube that was there
                Pair was;
                was.make(made, p, 0.03, false);
                n->gain = was.gain;
                if (s == sShaper) b.sineDrive = was.sineDrive();
            } else if (s == sShaper) b.sineDrive = n->sineDrive();
            to = n;
            if (s == sShaper) {
                auto f = std::make_shared<Folder>();
                f->make(*n);
                b.fold = f;
            }
        }
        volts = p.supply, watts = 0.9 * p.supply * to->most;
        b.parts[i] = engineering(p.supply, "V") + " " + engineering(p.current, "A") + " " + engineering(p.load, "");
    }
    if (!t.vacuum() && !t.gas()) { b.warning[i] = refused; return; }
    b.direct[i] = t.direct;
    if (!t.gas()) b.load[i] = {volts, watts, t.maxVolts, t.maxWatts};
    const int heaters = t.direct ? socketFloats[s] : 0;
    b.warning[i] = !refused.empty() ? refused
                   : volts > t.maxVolts * 1.001 ? "OVER ITS " + engineering(t.maxVolts, "V")
                   : watts > t.maxWatts * 1.05 ? "OVER ITS " + engineering(t.maxWatts, "W")
                   : heaters > 0 ? std::to_string(heaters) + (heaters == 1 ? " FLOATING HEATER" : " FLOATING HEATERS") : "";
    const double bulbs = std::ceil(socketHalves[s] / t.sections);
    b.bulbs += bulbs, b.heaterWatts += bulbs * t.heaterVolts * t.heaterAmps;
}

inline std::unique_ptr<Bench> build(std::shared_ptr<const Shelf::Tubes> tubes, const std::array<int, sockets>& wanted, bool matched, const Bench* before, bool whole = true)
{
    auto b = std::make_unique<Bench>();
    b->tubes = std::move(tubes);
    b->wanted = wanted, b->matched = matched, b->whole = whole;
    for (int s = 0; s < sockets; ++s) fill(*b, s, before);
    return b;
}

/// @brief The thread that looks at the folder and does the soldering. The sound asks with @ref want and takes what is
///        ready with @ref take; it hands the last back with @ref giveBack, for this thread to clear away.
class Bencher {
public:
    explicit Bencher(const std::array<int, sockets>& first, bool matched) : shelf(Shelf::place())
    {
        for (int s = 0; s < sockets; ++s) wanted[static_cast<std::size_t>(s)].store(first[static_cast<std::size_t>(s)]);
        wantMatched.store(matched);
        stock = std::make_shared<const Shelf::Tubes>(shelf.all());
        made = build(stock, first, matched, nullptr, false);   // the synth is there sooner; the thread makes the rest
        ready.store(new Bench(*made));
        pthread_attr_t attr;   // a small stack: a cell's memory is locked, and the usual 8 MB would all be kept
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, 512 * 1024);
        running = pthread_create(&thread, &attr, [](void* self) -> void* { static_cast<Bencher*>(self)->work(); return nullptr; }, this) == 0;
        pthread_attr_destroy(&attr);
        if (!running) std::fprintf(stderr, "cell valve: no thread to change tubes with\n");
    }
    ~Bencher()
    {
        leaving.store(true);
        if (running) pthread_join(thread, nullptr);
        delete ready.exchange(nullptr);
        delete back.exchange(nullptr);
    }
    void want(int s, int tube) { wanted[static_cast<std::size_t>(s)].store(tube, std::memory_order_relaxed); }
    void match(bool on) { wantMatched.store(on, std::memory_order_relaxed); }
    /// @brief A new bench, or null. Only when the last one given back is gone.
    Bench* take() { return back.load(std::memory_order_acquire) ? nullptr : ready.exchange(nullptr, std::memory_order_acq_rel); }
    void giveBack(Bench* b) { back.store(b, std::memory_order_release); }

private:
    void work()
    {
        for (int turn = 1; !leaving.load(); ++turn) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            delete back.exchange(nullptr, std::memory_order_acq_rel);
            bool fresh = false;
            if (turn % 100 == 0 && shelf.look()) stock = std::make_shared<const Shelf::Tubes>(shelf.all()), fresh = true;
            std::array<int, sockets> now;
            for (std::size_t s = 0; s < now.size(); ++s) now[s] = wanted[s].load(std::memory_order_relaxed);
            const bool matched = wantMatched.load(std::memory_order_relaxed);
            if (!fresh && now == made->wanted && matched == made->matched && made->whole) continue;
            auto next = build(stock, now, matched, made.get());
            delete ready.exchange(new Bench(*next), std::memory_order_acq_rel);
            made = std::move(next);
        }
    }
    Shelf shelf;
    std::shared_ptr<const Shelf::Tubes> stock;
    std::unique_ptr<Bench> made;
    std::array<std::atomic<int>, sockets> wanted{};
    std::atomic<bool> wantMatched{true}, leaving{false};
    std::atomic<Bench*> ready{nullptr}, back{nullptr};
    pthread_t thread{};
    bool running = false;
};

}  // namespace valve
