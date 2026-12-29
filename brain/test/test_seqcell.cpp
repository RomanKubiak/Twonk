// The NOTES page's sequencers as cells (src/NOTES/SEQ1601, schaltwerk, hive, darktime) through the
// core's side of them (SeqCell): what the cell plays is what the core would, event for event; a
// cell that is late or not up yet costs nothing; a crashed one lets go of its notes and comes back.
#include "NOTES/DARKTIME/DarkTime.hpp"
#include "NOTES/HIVE/HivePlayer.hpp"
#include "CORE/Parameters.hpp"
#include "NOTES/SCHALTWERK/Schaltwerk.hpp"
#include "NOTES/SeqCell.hpp"

#include <chrono>
#include <cstdio>
#include <functional>
#include <thread>
#include <tuple>
#include <vector>

#include <signal.h>

namespace {
int fails = 0;
void ck(const char* who, const char* what, bool ok)
{
    std::printf("%-11s %-60s %s\n", who, what, ok ? "ok" : "FAIL");
    if (!ok) ++fails;
}

struct Log final : Seq1601::NoteSink {
    std::vector<std::tuple<std::uint64_t, int, int, int>> all;
    int held = 0;
    void noteOn(int t, int n, int v) override { noteOnAt(t, n, v, 0); }
    void noteOff(int t, int n) override { noteOffAt(t, n, 0); }
    void noteOnAt(int t, int n, int v, std::uint64_t f) override { all.push_back({f, t, n, v}); ++held; }
    void noteOffAt(int t, int n, std::uint64_t f) override { all.push_back({f, t, n, 0}); --held; }
    void hit(const Hit& h) override { all.push_back({h.frame, h.target, h.note, h.velocity}); }
};

bool waitFor(const std::function<bool()>& f, int ms)
{
    for (int k = 0; k < ms && !f(); ++k) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    return f();
}

template <class T, class... A> void check(const char* program, const std::function<void(T&)>& set, A... a)
{
    SeqCell<T> cell(program, a...);
    Keyed<T> here(a...);
    set(cell.seq);
    set(here);
    Log one, two;
    SeqWindow w;
    w.line.running = true;
    std::int64_t frame = 0;
    const auto window = [&](std::int64_t patience) {
        w.now = frame;
        w.horizon = frame + 5760;
        cell.begin(w);
        cell.finish(CellHost::nowNs() + patience, one);
        playWindow(here, w, two);
        w.keys.clear();
        frame += 800;
    };
    window(4000000);   // not up yet, most likely
    ck(program, "comes up", waitFor([&] { return cell.host->live(); }, 5000));
    const std::uint64_t base = cell.played;
    for (int k = 0; k < 200; ++k) window(200000000);
    ck(program, "its cell plays it", cell.played - base == 200);
    ck(program, "the same as here, event for event", one.all == two.all && one.all.size() > 20);
    // started from the keyboard, the keys going with the windows
    for (Keyed<T>* s : {&cell.seq, &here}) {
        s->keys.mode = KeyTrigger::latch;
        s->keys.quantize = 3;
    }
    for (int k = 0; k < 40; ++k) window(200000000);
    w.keys.push_back({true, 63, w.line.tickAt(frame)});
    const std::size_t before = one.all.size();
    for (int k = 0; k < 200; ++k) window(200000000);
    ck(program, "from the keyboard too", one.all == two.all && one.all.size() > before + 10);
    // no time for it at all: the core plays what the cell did not get to
    for (int k = 0; k < 100; ++k) window(0);
    ck(program, "a cell that is late loses nothing", one.all == two.all);
    // crashed
    if (cell.host->pid() > 0) kill(cell.host->pid(), SIGKILL);
    waitFor([&] { return !cell.host->live(); }, 2000);
    const bool down = !cell.host->live();
    if (down) window(1000000);
    ck(program, "killed: its notes are let go of", down && one.held == 0);
    ck(program, "... and it comes back", waitFor([&] { return cell.host->live(); }, 5000));
    const std::size_t was = one.all.size();
    for (int k = 0; k < 100; ++k) window(200000000);
    ck(program, "... playing", one.all.size() > was);
    std::printf("%-11s %zu bytes, %llu stretches there, %llu here\n", program, sizeof(Keyed<T>), static_cast<unsigned long long>(cell.played),
                static_cast<unsigned long long>(cell.playedHere));
}
}  // namespace

int main()
{
    check<Seq1601>("seq1601", [](Seq1601& s) {
        s.load("row 0 1 0 36 24");
        s.load("row 1 2 1 36 24");
        for (int k = 0; k < 8; ++k) {
            s.setNote(0, k, 40 + k);
            s.setNote(1, k, 50 + k);
            s.setGate(0, k, true);
            s.setGate(1, k + 8, k % 2 == 0);
        }
    });
    check<Schaltwerk>("schaltwerk", [](Schaltwerk& s) {
        s.pressStart();
        for (std::size_t t = 0; t < 3; ++t) s.editPattern().track[t].target = static_cast<int>(t) + 1;
        for (int t = 0; t < 3; ++t)
            for (int k = 0; k < 16; k += t + 1) s.recordStep(t, k, 48 + 12 * t + k % 5, 90);
    });
    check<HivePlayer>("hive", [](HivePlayer& p) {
        HiveSettings h;
        for (std::size_t o = 0; o < 3; ++o) {
            h.layout[o].on = true;
            h.layout[o].col = static_cast<int>(o);
            h.gens[o].fill = 5;
            h.voices[o].target = static_cast<int>(o) + 1;
        }
        h.voices[2].clock = hive::clockFree;
        p.set(h);
    });
    Parameters params;
    const DarkTime::Settings at = DarkTime::registerParameters(params, 0);
    at[DarkTime::sTargetA]->set(1);
    at[DarkTime::sTargetB]->set(2);
    at[DarkTime::sKnob + 3]->set(0.7f);
    check<DarkTime>("darktime", [&](DarkTime& d) { d.read(at); }, 0);
    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}
