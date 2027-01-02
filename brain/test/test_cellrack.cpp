// CellRack: a cell per slot whose effect is one, started and stopped with the slot's type; the
// slot's values registered from what the cell describes (a session's waiting in the stash), its
// panel made from its program's sections, and all of it retired after it.
#include "CELLS/CellMidi.hpp"
#include "CELLS/CellRack.hpp"
#include "LOOP/LoopCell.hpp"
#include "MIXER/Effects.hpp"
#include "CORE/Parameters.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <thread>
#include <array>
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
    // The raw output splitter: a byte stream into whole messages, as a cell writes it.
    {
        CellMidi::Splitter split;
        std::vector<std::vector<unsigned char>> got;
        auto send = [&](const unsigned char* m, size_t n) { got.emplace_back(m, m + n); };
        const unsigned char stream[] = {
            0x90, 60, 100, 62, 90,        // note on, then one more by running status
            0xF8,                         // a clock between them
            0xC1, 5,                      // program change
            0xF0, 0x7D, 1, 0xF8, 2, 0xF7, // sysex with a clock inside
            0x45,                         // a data byte: running status is program change
            0xF0, 1, 2, 0xB0, 7, 127,     // a status cuts the sysex, the CC goes out
            0xF7, 0xF4, 9,                // a stray EOX, an undefined status, a stray byte
            0xE0, 0, 64};                 // pitch bend
        for (unsigned char b : stream) split.feed(b, send);
        using M = std::vector<unsigned char>;
        const std::vector<M> want = {{0x90, 60, 100}, {0x90, 62, 90}, {0xF8}, {0xC1, 5}, {0xF8},
                                     {0xF0, 0x7D, 1, 2, 0xF7}, {0xC1, 0x45}, {0xB0, 7, 127}, {0xE0, 0, 64}};
        CHECK(got == want);
        CHECK(midiLength(0xF2) == 3 && midiLength(0xF6) == 1 && midiLength(0xD3) == 2 && midiLength(0x40) == 0);
    }

    // the catalog: each cell asked with --describe (no shared memory), grouped by category
    {
        CellCatalog catalog;
        catalog.scan("cells");
        CHECK(catalog.entries().size() == 31u + (std::ifstream("./cells/jd990") ? 1u : 0u) + (std::ifstream("./cells/korgm1") ? 1u : 0u) + (std::ifstream("./cells/virusc") ? 1u : 0u) + (std::ifstream("./cells/ppg") ? 1u : 0u));
        CHECK(catalog.find("spring") && catalog.find("spring")->category == "reverb");
        CHECK(catalog.find("plate") && catalog.find("plate")->category == "reverb" && catalog.find("plate")->params == 6);
        CHECK(catalog.find("filter") && catalog.find("filter")->category == "filter");
        CHECK(catalog.find("eq") && catalog.find("eq")->category == "eq" && catalog.find("eq")->params == 6);
        const CellCatalog::Entry* cp = catalog.find("comp");
        CHECK(cp && cp->error.empty() && cp->category == "compressor" && cp->audioIn == 4 && cp->params == 7);
        CHECK(catalog.find("drive") && catalog.find("drive")->category == "distortion" && catalog.find("drive")->params == 8);
        CHECK(catalog.find("drop") && catalog.find("drop")->category == "pitch" && catalog.find("drop")->params == 11);
        CHECK(catalog.find("grains") && catalog.find("grains")->category == "granular" && catalog.find("grains")->params == 22);
        CHECK(catalog.find("tresonator") && catalog.find("tresonator")->category == "filter" && catalog.find("tresonator")->params == 24 && catalog.find("tresonator")->meters == 5);
        CHECK(catalog.find("glitch") && catalog.find("glitch")->category == "glitch" && catalog.find("glitch")->params == 74 && catalog.find("glitch")->meters == 4);
        CHECK(catalog.find("openrig") && catalog.find("openrig")->category == "distortion" && catalog.find("openrig")->params == 19 && catalog.find("openrig")->meters == 2);
        const CellCatalog::Entry* tn = catalog.find("tuner");
        CHECK(tn && tn->error.empty() && tn->category == "tuner" && tn->params == 4 && tn->meters == 3);
        const CellCatalog::Entry* sh = catalog.find("sher");
        CHECK(sh && sh->error.empty() && sh->category == "filter" && sh->audioIn == 4 && sh->pairsIn == 2 && sh->params == 75 && sh->meters == 7);
        CHECK(catalog.find("bbd") && catalog.find("bbd")->category == "delay");
        const CellCatalog::Entry* tb = catalog.find("tube2k2m");
        CHECK(tb && tb->error.empty() && tb->category == "compressor" && tb->audioIn == 4 && tb->pairsIn == 2 && tb->params == 12);
        const CellCatalog::Entry* vm = catalog.find("vacmod");
        CHECK(vm && vm->error.empty() && vm->category == "ring modulator" && (vm->midiIn & cell::midiNote) && vm->params == 14);
        const CellCatalog::Entry* al = catalog.find("alienator");
        CHECK(al && al->error.empty() && al->category == "distortion" && al->params == 15 && al->meters == 16);
        CHECK(catalog.byCategory().count("distortion") == 1 && catalog.byCategory().at("distortion").size() == 4);   // the ALIENATOR, the DRIVE, the OPENRIG and the 2K2DRIVE
        const CellCatalog::Entry* sd = catalog.find("stardust_lpd");
        CHECK(sd && sd->error.empty() && sd->category == "mastering" && !sd->deduced);
        CHECK(sd && sd->audioIn == 2 && sd->audioOut == 2 && sd->pairsIn == 1 && sd->pairsOut == 1 && sd->params == 22 && sd->meters == 13);
        CHECK(catalog.byCategory().count("mastering") == 1);
        // no category: the deduced one; another ABI: refused
        CellCatalog::Entry e;
        std::string error;
        CHECK(CellCatalog::parse("{\"abi\":" + std::to_string(cell::abiVersion) +
                                     ",\"name\":\"arp\",\"category\":\"\",\"deduced\":\"midi effect\",\"midi\":{\"in\":1,\"out\":1}}",
                                 e, error));
        CHECK(e.deduced && e.category == "midi effect" && e.midiIn == cell::midiNote);
        CHECK(!CellCatalog::parse("{\"abi\":1,\"name\":\"old\"}", e, error) && error.find("rebuild") != std::string::npos);
        CHECK(!CellCatalog::parse("not json", e, error));
        CHECK(CellCatalog::midiKinds(cell::midiNote | cell::midiPitchBend) == "NOTE BEND" && CellCatalog::midiKinds(0) == "-");
        cell::Descriptor d{};
        d.channelsOut = 2;
        d.midiIn = cell::midiNote;
        CHECK(std::string(cell::deducedCategory(d)) == "audio synth");
        d.channelsOut = 0;
        d.midiOut = cell::midiControl;
        CHECK(std::string(cell::deducedCategory(d)) == "midi effect");
        d.rawMidiIn = 1;
        CHECK(std::string(cell::deducedCategory(d)) == "midi controller");
    }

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

        // the audio side, through the effects' hook: waited for (the default), the block itself
        // comes back processed, no delay
        CHECK(st[0].synchronous && !rack.pipelined("stardust_lpd"));
        fx::Slot slot;
        slot.setIndex(5);
        slot.setType(fx::stardust);
        std::vector<float> l(256, 0.25f), r(256, 0.25f);
        slot.process(l.data(), r.data(), 256);
        CHECK(l[100] != 0.25f);   // this block, through the cell
        const float processed = l[100];
        // the core's modulation rides on the block: the multiband's OUTPUT pushed down to its
        // bottom for one block changes it; the next, without, is as before
        {
            const std::vector<std::string> names = rack.modNames(5);
            CHECK(names.size() == 22 && names[11] == "MB OUTPUT");
            std::vector<float> down(256, -1.0f);
            for (int round = 0; round < 3; ++round) {   // the compressors settle on the steady input
                std::fill(l.begin(), l.end(), 0.25f);
                std::fill(r.begin(), r.end(), 0.25f);
                slot.process(l.data(), r.data(), 256);
            }
            const float plain = l[100];
            std::fill(l.begin(), l.end(), 0.25f);
            std::fill(r.begin(), r.end(), 0.25f);
            slot.setMod(11, 1.0f, down.data());
            slot.process(l.data(), r.data(), 256);
            const float moved = l[100];
            std::fill(l.begin(), l.end(), 0.25f);
            std::fill(r.begin(), r.end(), 0.25f);
            slot.process(l.data(), r.data(), 256);
            std::printf("mod: plain %.4f, modulated %.4f, after %.4f\n", static_cast<double>(plain), static_cast<double>(moved), static_cast<double>(l[100]));
            CHECK(std::fabs(moved) < std::fabs(plain) * 0.5f);
            CHECK(std::fabs(l[100]) > std::fabs(moved) * 4.0f);   // for that block only (the input is DC, which the 20 Hz high-pass keeps moving)
        }
        (void)processed;
        // a block behind: the first block after the change goes straight through, then each comes
        // back a block late
        rack.setPipelined("stardust_lpd", true);
        CHECK(rack.pipelinedList() == "stardust_lpd" && !rack.status()[0].synchronous);
        std::fill(l.begin(), l.end(), 0.25f);
        std::fill(r.begin(), r.end(), 0.25f);
        slot.process(l.data(), r.data(), 256);
        CHECK(l[100] == 0.25f);   // straight through, once
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        std::fill(l.begin(), l.end(), 0.25f);
        std::fill(r.begin(), r.end(), 0.25f);
        slot.process(l.data(), r.data(), 256);
        CHECK(l[100] != 0.25f);   // the cell's output for the block before
        rack.setPipelinedList("");
        CHECK(rack.status()[0].synchronous);

        // a second slot: a second cell
        b.set(fx::stardust);
        rack.poll(48000);
        CHECK(rack.status().size() == 2);

        // the effect changed: its cell stops, its values go
        const int pid = st[0].pid;
        a.set(fx::none);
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
    // VACMOD in a slot: what the hub sends the VACMOD destination reaches it (CellRack::midiIn),
    // and it plays on the channel it picks - the APC, opened by a note
    {
        Parameter& c = params.add("track.1.fx1.type", "FX", ParamKind::option, 0, fx::typeCount - 1, 1, 0, ParamRole::fxType, 9, names);
        CellRack rack(params);
        rack.addSlot(9, "track.1.fx1", &c);
        c.set(fx::vacmod);
        rack.poll(48000);
        CHECK(pollUntil(rack, [&] { return params.find("track.1.fx1.vm.midi") != nullptr; }));
        const auto set = [&](const char* id, float v) {
            Parameter* q = params.find(std::string("track.1.fx1.vm.") + id);
            CHECK(q != nullptr);
            if (!q) return;
            q->set(v);
            rack.setParam(9, q->index() % cell::maxParams, v);
        };
        set("modulator", 1.0f);   // APC
        set("carrier", 1.0f);     // SINE
        set("car.level", 0.0f);
        set("drive", 0.15f);
        set("apc.pulse", 0.0f);
        set("midi", 1.0f);        // PLAYED
        rack.poll(48000);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        fx::Slot slot;
        slot.setIndex(9);
        slot.setType(fx::vacmod);
        const auto level = [&](int blocks) {
            double sum = 0.0;
            for (int b = 0; b < blocks; ++b) {
                std::vector<float> l(256, 0.0f), r(256, 0.0f);
                slot.process(l.data(), r.data(), 256);
                for (float v : l) sum += static_cast<double>(v) * v;
            }
            return 10.0 * std::log10(std::max(sum / (blocks * 256.0), 1e-18));
        };
        level(40);
        const double quiet = level(60);
        const unsigned char on[] = {0x90, 81, 100};
        rack.midiIn(on, 3);
        level(40);
        const double played = level(60);
        std::printf("vacmod slot: no note %.1f dB, a note from the hub %.1f dB\n", quiet, played);
        CHECK(played > quiet + 30.0);
        const unsigned char off[] = {0x80, 81, 0}, high[] = {0x9B, 81, 100}, highOff[] = {0x8B, 81, 0};
        rack.midiIn(off, 3);

        // its own line (FxLines.hpp): the first, named after it; what goes there is its alone, on any channel
        Parameter* line = params.find("track.1.fx1.vm.midi.line");
        CHECK(line && line->intValue() == 1 && rack.panel("track.1.fx1").line == line && std::string(fxlines::name(0)) == "FX 1 VACMOD");
        rack.midiLine(1, high, 3);
        level(200);
        const double other = level(60);
        rack.midiLine(0, high, 3);
        level(40);
        const double own = level(60);
        rack.midiLine(0, highOff, 3);
        std::printf("vacmod slot: line 2 %.1f dB, its line %.1f dB\n", other, own);
        CHECK(own > other + 30.0);
        // a second effect takes the next; a copied slot's line, taken already, gives way; the page's list
        Parameter& c2 = params.add("track.1.fx2.type", "FX", ParamKind::option, 0, fx::typeCount - 1, 1, 0, ParamRole::fxType, 10, names);
        rack.addSlot(10, "track.1.fx2", &c2);
        params.stash("track.1.fx2.vm.midi.line", 1.0f);
        const unsigned before = rack.linesVersion();
        c2.set(fx::vacmod);
        CHECK(pollUntil(rack, [&] { return fxlines::used(1); }));
        Parameter* second = params.find("track.1.fx2.vm.midi.line");
        CHECK(second && second->intValue() == 2 && line->intValue() == 1 && rack.linesVersion() != before);
        CHECK(rack.ports().size() == 2 && rack.ports()[1].prefix == "track.1.fx2" && rack.ports()[1].line == second && !rack.ports()[1].sidechain);
        CHECK(CellRack::isRouting(line->id()) && CellRack::isRouting("track.2.fx1.tb.sc.track") && !CellRack::isRouting("track.2.fx1.tb.sidechain"));
        c.set(fx::none);
        rack.poll(48000);
        CHECK(!fxlines::used(0) && fxlines::used(1) && second->intValue() == 2);   // the other stays where it is
        c2.set(fx::none);
        rack.poll(48000);
        CHECK(!fxlines::used(1) && rack.ports().empty());
    }
    // DELAY: control changes on its line turn its knobs, and nothing else does (cell::midiKnobs)
    {
        Parameter& c = params.add("track.1.fx1.type", "FX", ParamKind::option, 0, fx::typeCount - 1, 1, 0, ParamRole::fxType, 9, names);
        CellRack rack(params);
        rack.addSlot(9, "track.1.fx1", &c);
        c.set(fx::delay);
        CHECK(pollUntil(rack, [&] { return params.find("track.1.fx1.dd.mix") != nullptr && fxlines::used(0); }));
        const auto value = [&](const char* id) { const Parameter* q = params.find(std::string("track.1.fx1.dd.") + id); return q ? q->value() : -9.0f; };
        const auto turn = [&](int controller, int to) { const unsigned char b[] = {0xB5, static_cast<unsigned char>(controller), static_cast<unsigned char>(to)}; rack.midiLine(0, b, 3); };
        CHECK(std::string(fxlines::name(0)) == "FX 1 DELAY");
        turn(21, 0);     // the second value: tap 1's TIME
        turn(23, 127);   // PAN, from -1 to 1
        turn(25, 32);    // the filter's kind: the second of five
        turn(64, 127), turn(61, 127), turn(77, 127);
        CHECK(value("t1_time") == 0.0f && value("t1_pan") == 1.0f && value("t1_type") == 1.0f && value("freeze") == 1.0f && value("feedback") == 1.2f && value("mix") == 1.0f);
        turn(23, 0), turn(64, 0), turn(25, 127);
        CHECK(value("t1_pan") == -1.0f && value("freeze") == 0.0f && value("t1_type") == 4.0f);
        const unsigned char other[] = {0xB0, 77, 0}, note[] = {0x90, 60, 100};
        rack.midiIn(other, 3), rack.midiLine(1, other, 3), rack.midiLine(0, note, 3), turn(78, 0), turn(19, 0);
        CHECK(value("mix") == 1.0f);
        c.set(fx::none);
        rack.poll(48000);
        turn(77, 0);   // no one there
        CHECK(!fxlines::used(0));
    }
    // the POLY page's synth, when its ROM was here to build it: in a slot of its own past the inserts', its sound taken
    // in two halves, its notes from polyMidi and not from the inserts' destination
    if (std::ifstream("./cells/jd990")) {
        const std::vector<std::string> synths = CellRack::polyNames();
        CHECK(synths.size() == 8 && synths[6] == "DEXED" && synths[7] == "PPG WAVE" && CellRack::isCell(CellRack::polyType(7)) && CellRack::isCell(CellRack::polyType(6)) && synths[4] == "VALVE" && synths[5] == "PRO-600" && CellRack::isCell(CellRack::polyType(5)) && CellRack::isCell(CellRack::polyType(4)) && synths[0] == "OFF" && synths[2] == "M1" && synths[3] == "VIRUS C" && CellRack::isCell(CellRack::polyType(3)) && CellRack::isCell(CellRack::polyType(2)) && !fx::isCell(CellRack::polyType(2)) && CellRack::polyType(1) == fx::jd990 && CellRack::polyType(0) == fx::none && CellRack::polyType(9) == fx::none);
        Parameter& synth = params.add("poly.1.synth", "Synth", ParamKind::option, 0, 1, 1, 0, ParamRole::droneMix, 201, synths);
        CellRack rack(params);
        rack.addPoly(0, "poly.1", &synth);
        Parameter& other = params.add("poly.3.synth", "Synth", ParamKind::option, 0, 1, 1, 0, ParamRole::droneMix, 203, synths);
        rack.addPoly(2, "poly.3", &other);
        std::vector<float> l(512, 0.0f), r(512, 0.0f);
        rack.poll(48000);
        rack.polyBegin(0, 512, {});
        CHECK(!rack.polyEnd(0, l.data(), r.data(), 512, CellHost::nowNs() + 1000000));   // off: none
        synth.set(1.0f);
        rack.poll(48000);
        CHECK(pollUntil(rack, [&] { return params.find("poly.1.jd.a.flt.cutoff") != nullptr; }));
        rack.setPipelined("jd990", false);   // too slow to be waited for: a block behind whatever is asked
        CHECK(rack.pipelined("jd990") && rack.pipelinedList().empty() && rack.status().size() == 1 && !rack.status()[0].synchronous);
        CHECK(rack.panel("poly.1").ui != nullptr && !rack.modNames(CellRack::polySlot(0)).empty());
        const std::vector<float> lfo(512, -1.0f);
        const int level = params.find("poly.1.jd.level")->index() % cell::maxParams;
        const auto loud = [&](int blocks, float mod) {
            float peak = 0.0f;
            for (int b = 0; b < blocks; ++b) {
                if (mod > 0.0f) rack.polyMod(0, level, mod, lfo.data(), 512);
                rack.polyBegin(0, 512, {});
                std::this_thread::sleep_for(std::chrono::milliseconds(11));   // a block behind: in its own time
                if (!rack.polyEnd(0, l.data(), r.data(), 512, CellHost::nowNs() + 2000000000)) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(40));   // a busy machine: let it catch up
                    continue;
                }
                for (float v : l) peak = std::max(peak, std::fabs(v));
            }
            return peak;
        };
        loud(100, 0.0f);
        const unsigned char on[] = {0x90, 60, 110}, off[] = {0x80, 60, 0};
        rack.midiIn(on, 3);   // the inserts' destination: not for it
        const float quiet = loud(60, 0.0f);
        rack.polyMidi(0, on, 3);
        const float played = loud(120, 0.0f);
        loud(20, 1.0f);
        const float turned = loud(60, 1.0f);   // its LEVEL modulated all the way down
        rack.polyMidi(0, off, 3);
        std::printf("poly: silent %.5f, a note %.4f, its level modulated down %.4f\n", static_cast<double>(quiet), static_cast<double>(played), static_cast<double>(turned));
        CHECK(quiet < 0.001f && played > 0.01f && turned < played * 0.5f && turned > 0.0f);
        // another one at the same time: a cell and values of its own, played by its own messages
        other.set(1.0f);
        rack.poll(48000);
        CHECK(pollUntil(rack, [&] { return params.find("poly.3.jd.a.flt.cutoff") != nullptr; }));
        CHECK(rack.status().size() == 2 && !rack.modNames(CellRack::polySlot(2)).empty() && rack.modNames(CellRack::polySlot(1)).empty());
        const auto both = [&](int blocks) {
            std::array<float, 2> peak{};
            for (int b = 0; b < blocks; ++b) {
                rack.polyBegin(0, 512, {});
                rack.polyBegin(2, 512, {});
                std::this_thread::sleep_for(std::chrono::milliseconds(11));
                for (int k = 0; k < 2; ++k)
                    if (rack.polyEnd(k * 2, l.data(), r.data(), 512, CellHost::nowNs() + 2000000000))
                        for (float v : l) peak[static_cast<std::size_t>(k)] = std::max(peak[static_cast<std::size_t>(k)], std::fabs(v));
            }
            return peak;
        };
        both(300);   // the first one's release, the second one's start
        rack.polyMidi(2, on, 3);
        const auto two = both(120);
        rack.polyMidi(2, off, 3);
        std::printf("two: the first %.4f, the second played %.4f\n", static_cast<double>(two[0]), static_cast<double>(two[1]));
        CHECK(two[0] < 0.01f && two[1] > 0.01f);
        synth.set(0.0f);
        rack.poll(48000);
        CHECK(rack.status().size() == 1);
        other.set(0.0f);
        rack.poll(48000);
        CHECK(rack.status().empty());
    }
    // the 99€ page's rack: a mixer strip into its AUDIO I/O and out of the third output, waited for; notes in become CV
    // and gates, and notes again; it is there while its switch is on
    {
        static std::vector<float> strip(256, 0.25f);
        static std::set<int> asked;
        fx::setSidechain([](void*, int track) -> const float* { asked.insert(track); return strip.data(); }, nullptr);
        Parameter& here = params.add("e99.here", "99", ParamKind::boolean, 0, 1, 1, 0, ParamRole::droneMix, 205);
        std::array<Parameter*, e99::ins> feeds{};
        for (int i = 0; i < e99::ins; ++i) feeds[static_cast<std::size_t>(i)] = &params.add(std::string("e99.in.") + e99::inLetter(i) + ".sc.track", "In", ParamKind::option, 0, 50, 1, 0, ParamRole::droneMix, 206 + i);
        CellRack rack(params);
        rack.addRack("e99", &here, feeds);
        std::vector<float> l(256), r(256);
        const auto block = [&] {
            rack.polyBegin(CellRack::rack99, 256, {});
            return rack.polyEnd(CellRack::rack99, l.data(), r.data(), 256, CellHost::nowNs() + 500000000);
        };
        rack.poll(48000);
        CHECK(!block() && rack.status().empty());
        here.set(1.0f), feeds[1]->set(8.0f);
        rack.poll(48000);
        CHECK(pollUntil(rack, [&] { return params.find("e99.md.co2.phase") == nullptr && params.find("e99.md.co2.q.from") != nullptr; }));
        CHECK(rack.status().size() == 1 && rack.status()[0].synchronous && rack.panel("e99").ui != nullptr);
        const auto set = [&](const char* id, float x) {
            Parameter* p = params.find(std::string("e99.md.") + id);
            CHECK(p != nullptr);
            if (!p) return;
            p->set(x);
            rack.setParam(CellRack::polySlot(CellRack::rack99), p->index() % cell::maxParams, x);
        };
        const auto place = [](const char* id) {
            static const std::array<const char*, 10> all{"co1", "co2", "mc1", "mc2", "mu1", "mu2", "mu3", "mu4", "io1", "cm1"};
            return static_cast<float>(1 + 16 * (std::find_if(all.begin(), all.end(), [&](const char* x) { return std::string(x) == id; }) - all.begin()));
        };
        set("io1.at", 1), set("io1.dc3", 1), set("io1.o3l.from", place("io1") + 1);   // IN B
        rack.poll(48000);
        int in = 0;
        for (int b = 0; b < 40; ++b) in += block();
        CHECK(in >= 38 && asked == std::set<int>{7});
        const float* third = rack.rackOut(4);
        CHECK(third && std::fabs(third[255] - 0.25f) < 0.001f && std::fabs(l[255]) < 1e-6f);
        // a note in, and out of its converter
        set("mc1.at", 2), set("cm1.at", 3), set("cm1.cv1.from", place("mc1")), set("cm1.gate1.from", place("mc1") + 4), set("cm1.vel1.from", place("mc1") + 8);
        rack.poll(48000);
        for (int b = 0; b < 4; ++b) block();
        const unsigned char on[] = {0x90, 57, 99};
        rack.polyMidi(CellRack::rack99, on, 3);
        for (int b = 0; b < 8; ++b) block();
        cell::MidiEvent e{};
        CHECK(rack.rackMidi(e) && e.bytes[0] == 0x90 && e.bytes[1] == 57 && e.bytes[2] == 99 && !rack.rackMidi(e));
        here.set(0.0f);
        rack.poll(48000);
        CHECK(rack.status().empty() && !block() && !rack.rackMidi(e));
        std::puts("the 99 rack: a strip through it, a note through it");
    }
    // the 2K2M in a slot: a cell that takes a sidechain gets the slot's SC TRACK (OFF, then the
    // mixer's tracks), and the track it names reaches the cell's inputs 2-3 (fx::sidechainOf)
    {
        static std::vector<float> loud(256);
        for (std::size_t i = 0; i < loud.size(); ++i) loud[i] = static_cast<float>(2.0 * std::sin(2 * M_PI * i / 256.0));   // 187.5 Hz, whole in a block
        static int asked = -1;
        fx::setSidechain([](void*, int track) -> const float* { asked = track; return loud.data(); }, nullptr);
        Parameter& c = params.add("track.2.fx1.type", "FX", ParamKind::option, 0, fx::typeCount - 1, 1, 0, ParamRole::fxType, 12, names);
        CellRack rack(params);
        rack.addSlot(12, "track.2.fx1", &c);
        c.set(fx::tube2k2m);
        rack.poll(48000);
        CHECK(pollUntil(rack, [&] { return params.find("track.2.fx1.tb.sc.track") != nullptr; }));
        Parameter* sc = params.find("track.2.fx1.tb.sc.track");
        CHECK(sc && sc->options().size() == static_cast<std::size_t>(ChannelMixer::trackCount + 1) && sc->options()[0] == "OFF");
        CHECK(rack.panel("track.2.fx1").sidechain == sc);
        Parameter* ext = params.find("track.2.fx1.tb.sidechain");
        CHECK(ext != nullptr);
        if (ext) {
            ext->set(1.0f);   // EXTERNAL
            rack.setParam(12, ext->index() % cell::maxParams, 1.0f);
        }
        fx::Slot slot;
        slot.setIndex(12);
        slot.setType(fx::tube2k2m);
        const auto level = [&](int blocks) {
            double sum = 0.0;
            for (int b = 0; b < blocks; ++b) {
                std::vector<float> l(256), r(256);
                for (int i = 0; i < 256; ++i) l[static_cast<std::size_t>(i)] = r[static_cast<std::size_t>(i)] = static_cast<float>(0.05 * std::sin(2 * M_PI * 2.0 * i / 256.0));
                slot.process(l.data(), r.data(), 256);
                for (float v : l) sum += static_cast<double>(v) * v;
            }
            return 10.0 * std::log10(std::max(sum / (blocks * 256.0), 1e-18));
        };
        rack.poll(48000);
        level(100);
        const double open = level(60);
        const int before = asked;
        if (sc) sc->set(4.0f);   // the fourth track
        rack.poll(48000);
        level(100);
        const double ducked = level(60);
        std::printf("2k2m slot: SC TRACK OFF %.1f dB, a loud track %.1f dB (asked for %d)\n", open, ducked, asked);
        CHECK(before == -1 && asked == 3);
        CHECK(ducked < open - 3.0);
        c.set(fx::none);
        rack.poll(48000);
        CHECK(params.find("track.2.fx1.tb.sc.track") == nullptr && sc && sc->retired());   // retired with the cell
        fx::setSidechain(nullptr, nullptr);
    }

    // the looper's effect: a cell of its own (LoopCell), heard live and rendered by APPLY FX - the
    // same as the cell run block by block, its values mapped from the knobs' 0..1
    {
        setenv("TWONK_CELLS", "./cells", 1);
        CHECK(LoopCell::supports(fx::alienator));
        CHECK(!LoopCell::supports(fx::stardust));
        CHECK(!LoopCell::supports(fx::none));
        const std::size_t n = 4800;
        std::vector<float> l(n), r(n);
        for (std::size_t i = 0; i < n; ++i) {
            l[i] = static_cast<float>(0.6 * std::sin(2 * M_PI * 220 * i / 48000.0));
            r[i] = static_cast<float>(0.5 * std::sin(2 * M_PI * 330 * i / 48000.0));
        }
        // the cell by hand: synchronous, 256-frame blocks, MODE as given
        const auto byHand = [&](float mode, std::vector<float>& ol, std::vector<float>& orr) {
            CellHost h("alienator", "./cells/alienator", 0);
            for (int i = 0; i < 3000 && !h.live(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            CHECK(h.live());
            h.setSynchronous(true);
            h.setParam(0, h.paramIndex("mode"), mode);
            ol = l, orr = r;
            for (std::size_t i = 0; i < n; i += 256) {
                CellHost::BlockOptions o;
                o.deadlineNs = CellHost::nowNs() + 1000000000;
                h.process(0, ol.data() + i, orr.data() + i, static_cast<unsigned int>(std::min<std::size_t>(256, n - i)), {}, o);
            }
        };
        std::vector<float> dl = l, dr = r, hl, hr;
        std::string error;
        CHECK(LoopCell::render(fx::alienator, 48000, {}, dl.data(), dr.data(), n, error));
        byHand(0.0f, hl, hr);
        float worst = 0.0f, moved = 0.0f;
        for (std::size_t i = 0; i < n; ++i) {
            worst = std::max({worst, std::fabs(dl[i] - hl[i]), std::fabs(dr[i] - hr[i])});
            moved = std::max(moved, std::fabs(dl[i] - l[i]));
        }
        std::printf("loop cell: render vs by hand %.2g, effect %.2f %s\n", static_cast<double>(worst), static_cast<double>(moved), error.c_str());
        CHECK(worst < 1e-6f);
        CHECK(moved > 0.01f);

        // the editor's knobs: MODE at 1/7 is BINARY, its text the cell's; APPLY FX gives the cell 1
        LoopCell lc(fx::alienator, 48000);
        for (int i = 0; i < 3000 && !lc.ready(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        CHECK(lc.ready());
        CHECK(lc.count() == 15);
        int mode = -1;
        for (int i = 0; i < lc.count(); ++i)
            if (std::string(lc.info(i).id) == "mode") mode = i;
        CHECK(mode >= 0);
        lc.setValue(mode, 1.0f / 7.0f);
        for (int i = 0; i < 2000 && lc.text(mode) != "BINARY"; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        CHECK(lc.text(mode) == "BINARY");
        dl = l, dr = r;
        CHECK(LoopCell::render(fx::alienator, 48000, lc.allValues(), dl.data(), dr.data(), n, error));
        byHand(1.0f, hl, hr);
        worst = 0.0f;
        for (std::size_t i = 0; i < n; ++i) worst = std::max({worst, std::fabs(dl[i] - hl[i]), std::fabs(dr[i] - hr[i])});
        CHECK(worst < 1e-6f);
        // live, as the looper plays it: processed in the call (a looper block longer than a cell's)
        std::vector<float> bl(l.begin(), l.begin() + 2048), br(r.begin(), r.begin() + 2048);
        lc.process(bl.data(), br.data(), 2048);
        float live = 0.0f;
        for (std::size_t i = 0; i < 2048; ++i) live = std::max(live, std::fabs(bl[i] - l[i]));
        CHECK(live > 0.01f);
    }
    if (failures == 0)
        std::printf("test_cellrack: all passed\n");
    return failures == 0 ? 0 : 1;
}
