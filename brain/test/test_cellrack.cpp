// CellRack: a cell per slot whose effect is one, started and stopped with the slot's type; the
// slot's values registered from what the cell describes (a session's waiting in the stash), its
// panel made from its program's sections, and all of it retired after it.
#include "CellRack.hpp"
#include "Effects.hpp"
#include "Parameters.hpp"

#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

namespace {

int failures = 0;
#define CHECK(c)                                                              \
    do {                                                                      \
        if (!(c)) {                                                           \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);          \
            ++failures;                                                       \
        }                                                                     \
    } while (0)

/// @brief Poll the rack until @p f holds (or 3 s pass).
template <class F>
bool pollUntil(CellRack& rack, F f)
{
    for (int i = 0; i < 300; ++i) {
        rack.poll(48000);
        if (f())
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return f();
}

}  // namespace

int main()
{
    Parameters params;
    std::vector<std::string> names;
    for (int t = 0; t < fx::typeCount; ++t) names.push_back(fx::typeInfo(t).name);
    Parameter& a = params.add("track.0.fx1.type", "FX", ParamKind::option, 0, fx::typeCount - 1, 1, 0, ParamRole::fxType, 5, names);
    Parameter& b = params.add("track.0.fx2.type", "FX", ParamKind::option, 0, fx::typeCount - 1, 1, 0, ParamRole::fxType, 6, names);
    {
        CellRack rack(params);
        // the rack looks for its cells next to the running program: here, the test's copy
        setenv("TWONK_CELLS", "./cells", 1);
        rack.addSlot(5, "track.0.fx1", &a);
        rack.addSlot(6, "track.0.fx2", &b);

        // no STARDUST anywhere: no cell, no values
        rack.poll(48000);
        CHECK(rack.status().empty());
        CHECK(params.find("track.0.fx1.sd.bass.phase") == nullptr);
        CHECK(rack.panel("track.0.fx1").ui == nullptr);

        // a session's value for a slot that has no cell yet waits; the cell's start takes it
        params.stash("track.0.fx1.sd.mb.ratio", 0.6f);
        a.set(fx::stardust);
        rack.poll(48000);
        CHECK(rack.status().size() == 1);
        // its values once it has said what it has
        CHECK(pollUntil(rack, [&] { return params.find("track.0.fx1.sd.mb.ratio") != nullptr; }));
        Parameter* ratio = params.find("track.0.fx1.sd.mb.ratio");
        CHECK(ratio && ratio->value() == 0.6f && ratio->defaultValue() == 0.0f && ratio->role() == ParamRole::cellParam);
        const Parameter* phase = params.find("track.0.fx1.sd.bass.phase");
        CHECK(phase && phase->options().size() == 4 && phase->value() == 2.0f);   // "Pumping House"
        CHECK(params.find("track.0.fx2.sd.mb.ratio") == nullptr);   // one cell, for the one slot that has one

        // its panel: the program's JSON and Lua, the cell's texts through it
        CellRack::Panel panel = rack.panel("track.0.fx1");
        CHECK(panel.ui && panel.host && panel.live);
        if (panel.ui && panel.host) {
            CellUi& ui = *panel.ui;
            CHECK(ui.fromJson() && ui.hasLua() && ui.error().empty());
            const int r = ui.find("mb.ratio");
            std::string text;
            CHECK(pollUntil(rack, [&] { return (text = panel.host->text(r)) == "2.50:1"; }));
            std::printf("track.0.fx1 mb.ratio reads \"%s\"\n", text.c_str());
            panel.host->setValue(r, 0.75f);   // as a knob would: the parameter, then App's dispatch
            CHECK(ratio && ratio->value() == 0.75f);
            rack.setParam(5, ratio ? ratio->index() % cell::maxParams : 0, 0.75f);
            CHECK(pollUntil(rack, [&] { return panel.host->text(r) == "4.00:1"; }));
            // the Lua dims a compressor at rest (THRESH at the top), from the value as it changes
            Parameter* thresh = params.find("track.0.fx1.sd.mb.thresh");
            CHECK(thresh && thresh->value() == 1.0f);
            rack.poll(48000);
            CHECK(ui.dimmed("mb.ratio"));
            thresh->set(0.5f);
            rack.setParam(5, thresh->index() % cell::maxParams, 0.5f);
            rack.poll(48000);
            CHECK(!ui.dimmed("mb.ratio"));
            CHECK(panel.host->setCoreValue("track.0.fx1.sd.mb.input", 0.4f) && !panel.host->setCoreValue("track.0.fx2.type", 1.0f));
        }
        const auto st = rack.status();
        CHECK(st.size() == 1 && st[0].live && st[0].slot == "track.0.fx1" && st[0].pid > 0);

        // the audio side, through the effects' hook: one block late
        fx::Slot slot;
        slot.setIndex(5);
        slot.setType(fx::stardust);
        std::vector<float> l(256, 0.25f), r(256, 0.25f);
        slot.process(l.data(), r.data(), 256);
        CHECK(l[100] == 0.25f);   // the first block goes straight through
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        std::fill(l.begin(), l.end(), 0.25f);
        std::fill(r.begin(), r.end(), 0.25f);
        slot.process(l.data(), r.data(), 256);
        CHECK(l[100] != 0.25f);   // the cell's output for the first block

        // a second slot: a second cell
        b.set(fx::stardust);
        rack.poll(48000);
        CHECK(rack.status().size() == 2);

        // the effect changed: its cell stops, its values go
        const int pid = st[0].pid;
        a.set(fx::reverb);
        rack.poll(48000);
        CHECK(rack.status().size() == 1);
        const Parameter* gone = params.find("track.0.fx1.sd.mb.ratio");
        CHECK(gone == nullptr || gone->retired());
        std::this_thread::sleep_for(std::chrono::milliseconds(2500));
        rack.poll(48000);   // destroyed after its grace
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        CHECK(kill(pid, 0) != 0);   // the process is gone
        b.set(fx::none);
        rack.poll(48000);
        CHECK(rack.status().empty());
    }
    if (failures == 0)
        std::printf("test_cellrack: all passed\n");
    return failures == 0 ? 0 : 1;
}
