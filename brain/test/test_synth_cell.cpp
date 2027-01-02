// The ACID page's synths as cells (src/ACID/PROONE, wasp, pif, laika) through the core's stand-ins
// (SynthCell): each one sample for sample the synth run here, with notes, bend and its step
// sequencer on the transport; what it shows; the Pro-One's memory there and back, and kept over a
// restart; stopped when it is off.
#include "CELLS/SynthCell.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <thread>
#include <vector>

#include <signal.h>

namespace {

int failures = 0;
void ck(const char* who, const char* what, bool ok)
{
    std::printf("%-8s %-56s %s\n", who, what, ok ? "ok" : "FAIL");
    if (!ok) ++failures;
}

constexpr unsigned int frames = 256, rate = 48000;

bool waitFor(InstrumentCell& s, const std::function<bool()>& f, int ms)
{
    for (int i = 0; i < ms && !f(); ++i) {
        s.poll(rate);
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return f();
}

cell::Transport at(unsigned block)
{
    cell::Transport t{};
    t.beatsPerFrame = 120.0 / 60.0 / rate;
    t.beat = t.beatsPerFrame * frames * block;
    t.tempo = 120.0;
    t.frame = static_cast<std::uint64_t>(frames) * block;
    t.flags = cell::transportRunning;
    return t;
}

bool block(InstrumentCell& s, unsigned n, float* l, float* r)
{
    s.begin(frames, at(n));
    return s.end(l, r, frames, CellHost::nowNs() + 1000000000);
}

/// @brief What the cell does to the Pro-One's clock, done to the one run here.
void clockOf(ProOne& s) { s.transportRunning.store(true); s.transportTempo.store(120.0f); }
template <class S> void clockOf(S&) {}
void bendOf(ProOne& s, float v) { s.bend.store(v); }
void bendOf(Wasp& s, float v) { s.midiBend.store(v); }
void bendOf(Laika& s, float v) { s.midiBend.store(v); }
void bendOf(Lama& s, float v) { s.midiBend.store(v); }
void bendOf(Vcs3& s, float v) { s.midiBend.store(v); }
void bendOf(Mangler& s, float v) { s.midiBend.store(v); }
void bendOf(Avr& s, float v) { s.midiBend.store(v); }
void bendOf(Pif&, float) {}

template <class S, class C> void same(C& there, const char* who)
{
    const auto local = std::make_unique<S>();
    S& here = *local;
    here.prepare(rate);
    here.on.store(true);
    there.on.store(true);
    ck(who, "starts when it is on", waitFor(there, [&] { return there.cell() && there.cell()->live(); }, 5000));
    there.poll(rate);

    std::vector<float> l(frames), r(frames), hl(frames), hr(frames);
    float worst = 0.0f, loudest = 0.0f;
    bool shown = true, gated = false, stepped = false;
    for (unsigned b = 0; b < 600; ++b) {
        const auto both = [&](const auto& f) { f(here); f(there); };
        if (b == 10) both([](auto& s) { s.noteOn(60, 100); });
        if (b == 60) both([](auto& s) { s.noteOn(67, 90); });
        if (b == 100) { bendOf(here, 0.5f); there.midiBend.store(0.5f); }
        if (b == 120) both([](auto& s) { s.noteOff(67); });
        if (b == 160) both([](auto& s) { s.noteOff(60); });
        if (b == 200) {   // the step sequencer: A on the pitch, on the beat, every step a gate
            both([](auto& s) {
                for (int i = 0; i < 16; ++i) {
                    s.set(S::sqGate(i), 2.0f);
                    s.set(S::sqKnob(0, i), static_cast<float>(i) / 16.0f);
                }
                s.set(S::sqDest, 1.0f);
                s.set(S::sqAmount, 1.0f);
                s.set(S::sqSync, 1.0f);
                s.set(S::sqRun, 1.0f);
            });
        }
        if (b == 350) both([](auto& s) { s.sqReset(); });
        if (b == 380) both([](auto& s) { s.sqAdvance(); s.sqAdvance(); });
        if (b == 400) both([](auto& s) { s.sqJump(7); });
        if (b == 500) both([](auto& s) { s.set(S::sqRun, 0.0f); s.allNotesOff(); });
        clockOf(here);
        const cell::Transport t = at(b);
        here.setTransport(t.beat, t.beatsPerFrame, true);
        if (!here.render(hl.data(), hr.data(), frames)) {
            std::fill(hl.begin(), hl.end(), 0.0f);
            std::fill(hr.begin(), hr.end(), 0.0f);
        }
        if (!block(there, b, l.data(), r.data())) {
            std::fill(l.begin(), l.end(), 0.0f);
            std::fill(r.begin(), r.end(), 0.0f);
        }
        for (unsigned i = 0; i < frames; ++i) {
            worst = std::max({worst, std::fabs(l[i] - hl[i]), std::fabs(r[i] - hr[i])});
            loudest = std::max(loudest, std::fabs(hl[i]));
        }
        shown = shown && there.gateShown() == here.gateShown() && there.sqStepShown() == here.sqStepShown() && there.sqHaltedShown() == here.sqHaltedShown();
        gated = gated || here.gateShown();
        stepped = stepped || here.sqStepShown() > 0;
    }
    std::printf("%-8s loudest %.3f, worst difference %g\n", who, static_cast<double>(loudest), static_cast<double>(worst));
    ck(who, "it sounds", loudest > 0.01f);
    ck(who, "sample for sample the synth run here", worst == 0.0f);
    ck(who, "its gate and its sequencer's step shown as they are", shown && gated && stepped);
    ck(who, "no block missed", there.cell()->lateBlocks() == 0);

    // a block behind instead: heard, without waiting
    there.setPipelined(true);
    there.noteOn(60, 100);
    bool heard = false;
    for (unsigned b = 600; b < 660; ++b) {
        if (block(there, b, l.data(), r.data()) && b > 610)
            heard = heard || std::any_of(l.begin(), l.end(), [](float v) { return std::fabs(v) > 0.01f; });
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    ck(who, "heard when run a block behind", heard);
    there.setPipelined(false);

    // off: its release, then silence, then the process goes
    there.allNotesOff();
    there.on.store(false);
    bool silent = false;
    for (unsigned b = 660; b < 660 + 8000 && !silent; ++b) silent = !block(there, b, l.data(), r.data());
    ck(who, "off: silent in the end", silent);
    ck(who, "... and its process stopped", waitFor(there, [&] { return there.cell() == nullptr; }, 8000));
    ck(who, "no note, no step shown then", !there.gateShown() && there.sqStepShown() == -1);
}

void memory()
{
    const char* who = "memory";
    ProOneCell p;
    const auto ref = std::make_unique<ProOne>();
    std::array<int, ProOne::memorySize> a{}, b{};
    int a1 = 0, a2 = 0, b1 = 0, b2 = 0;
    const auto equal = [&] { p.memory(b, b1, b2); return a == b && a1 == b1 && a2 == b2; };
    ref->memory(a, a1, a2);
    ck(who, "the factory's before anything runs", equal());

    p.on.store(true);
    waitFor(p, [&] { return p.cell() && p.cell()->live(); }, 5000);
    p.poll(rate);
    std::vector<float> l(frames), r(frames);
    unsigned n = 0;
    const auto run = [&](int blocks) { for (int i = 0; i < blocks; ++i) block(p, n++, l.data(), r.data()); };
    run(5);
    ck(who, "nothing recorded by starting", p.memoryVersion() == 0 && equal());

    // a session's, then a key recorded
    a.fill(ProOne::rest);
    a[0] = 48, a[1] = 50, a[2] = 52;
    a1 = 3, a2 = 0;
    p.setMemory(a, a1, a2);
    run(5);
    ck(who, "set from the core: not a recording", p.memoryVersion() == 0 && equal());
    p.set(ProOne::arpMode, 1.0f);
    p.set(ProOne::seqBank, 0.0f);
    p.set(ProOne::seqRecord, 1.0f);
    run(3);
    const unsigned before = p.memoryVersion();
    p.noteOn(60, 100);
    run(20);
    p.noteOff(60);
    run(20);
    p.memory(b, b1, b2);
    ck(who, "a key recorded comes back", p.memoryVersion() != before && b1 >= 1 && b[static_cast<std::size_t>(b1 - 1)] == 60);

    // the cell killed: started again with what was recorded, and that is not a recording
    const unsigned version = p.memoryVersion();
    a = b, a1 = b1, a2 = b2;
    const int pid = p.cell()->pid();
    ck(who, "it has a process to kill", pid > 1);
    if (pid <= 1) return;   // 0 or -1 would be this test, or everything
    ::kill(pid, SIGKILL);
    waitFor(p, [&] { return !p.cell()->live(); }, 2000);
    ck(who, "silent while it is down", !block(p, n++, l.data(), r.data()));
    ck(who, "started again", waitFor(p, [&] { return p.cell()->live() && p.cell()->pid() != pid; }, 5000));
    run(10);
    ck(who, "its memory kept", equal() && p.memoryVersion() == version);
    p.noteOn(62, 100);
    run(20);
    p.memory(b, b1, b2);
    ck(who, "and it goes on recording", p.memoryVersion() != version && b1 >= 1 && b[static_cast<std::size_t>(b1 - 1)] == 62);
}

}  // namespace

int main()
{
    { ProOneCell s; same<ProOne>(s, "proone"); }
    { SynthCell<Wasp> s("wasp", "wasp"); same<Wasp>(s, "wasp"); }
    { SynthCell<Pif> s("pif", "pif"); same<Pif>(s, "pif"); }
    { SynthCell<Laika> s("laika", "laika"); same<Laika>(s, "laika"); }
    { SynthCell<Lama> s("lama", "lama"); same<Lama>(s, "lama"); }
    { SynthCell<Vcs3> s("vcs3", "vcs3"); same<Vcs3>(s, "vcs3"); }
    { SynthCell<Mangler> s("mangler", "mangler", sizeof(Mangler::View)); same<Mangler>(s, "mangler"); }
    { SynthCell<Avr> s("avr", "avr", sizeof(Avr::View)); same<Avr>(s, "avr"); }
    memory();
    std::printf("%s\n", failures ? "FAILED" : "all ok");
    return failures ? 1 : 0;
}
