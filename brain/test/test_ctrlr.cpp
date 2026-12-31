// The ctrlr6 device files: every one in the repo loads, and the messages they build are the
// ones the devices' manuals give. Plus the loader's checks, on files made up here.
#include "ctrlr/ctrlr.hpp"
#include "ParamInfo.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {
int failures = 0;
#define CHECK(c)                                                         \
    do {                                                                 \
        if (!(c)) {                                                      \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);     \
            ++failures;                                                  \
        }                                                                \
    } while (0)

using Bytes = std::vector<unsigned char>;
using Messages = std::vector<Bytes>;

Messages build(const ctrlr::Device& d, const std::string& id, int value, int channel)
{
    Messages out;
    std::string error;
    const int p = d.find(id);
    CHECK(p >= 0);
    const bool ok = d.messages(p, value, channel, out, &error);
    if (!ok) std::printf("  %s: %s\n", id.c_str(), error.c_str());
    CHECK(ok);
    return out;
}

/// @brief A panel that remembers what hooks did to it.
struct FakeHost : ctrlr::HookHost {
    const ctrlr::Device& d;
    std::map<std::string, int> vars, values;
    std::map<std::string, std::string> labels, binds, colours;
    std::map<std::string, bool> shown;
    std::string lines[2];
    Messages sent;
    explicit FakeHost(const ctrlr::Device& d) : d(d), vars(d.vars)
    {
        for (const ctrlr::Param& p : d.params) values[p.id] = p.def;
        values["program"] = 0;
    }
    int var(const std::string& n) override { return vars[n]; }
    void setVar(const std::string& n, int v) override
    {
        if (vars[n] == v) return;
        vars[n] = v;
        if (const auto h = d.onVar.find(n); h != d.onVar.end()) d.run(h->second, *this, v);
    }
    int param(const std::string& id) override { return values.count(id) ? values[id] : -1; }
    void setParam(const std::string& id, int v) override { values[id] = v; }
    std::map<std::string, int> updated;   // param.update: the device's own values
    void updateParam(const std::string& id, int v) override { values[id] = v, updated[id] = v; }
    std::map<std::string, bool> dims;
    std::string lookName = "BLUE";
    void dim(const std::string& e, bool on) override { dims[e] = on; }
    std::string look() override { return lookName; }
    void show(const std::string& e, bool on) override { shown[e] = on; }
    void label(const std::string& e, const std::string& t) override { labels[e] = t; }
    void bind(const std::string& e, const std::string& p) override { binds[e] = p; }
    void colour(const std::string& e, const std::string& c) override { colours[e] = c; }
    void display(int line, const std::string& t) override { lines[line - 1] = t; }
    void page(const std::string&) override {}
    void send(const std::vector<unsigned char>& b) override { sent.push_back(b); }
    int on = 1;   // the instance's channel
    int channel() override { return on; }
    void setChannel(int c) override { on = c; }
    bool clocked = false;
    void clock(bool on) override { clocked = on; }
    long long ticks() override { return clocked ? 0 : -1; }
    std::string instance() override { return "test_1"; }
};

std::unique_ptr<ctrlr::Device> loadText(const std::string& name, const std::string& text, std::string& error)
{
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "twonk-test-ctrlr" / name;
    std::filesystem::create_directories(dir);
    const std::filesystem::path file = dir / (name + ".json");
    std::ofstream(file) << text;
    return ctrlr::load(file.string(), error);
}
}  // namespace

int main()
{
    const std::vector<std::string> files = ctrlr::catalogue("../ctrlr6");
    CHECK(files.size() >= 3);
    for (const std::string& f : files) {
        std::string error;
        const auto d = ctrlr::load(f, error);
        if (!d) std::printf("  %s\n", error.c_str());
        CHECK(d != nullptr);
        if (d) {
            std::printf("%-24s %3zu parameters, %zu pages, %s\n", d->name.c_str(), d->params.size(), d->pages.size(),
                        d->resources.count("icon") ? "icon" : "no icon");
            // every parameter, at every end, builds something - but an action (a script parameter
            // whose minimum is "at rest", like the XIAO's STORE) may build nothing there, and a
            // sheet (a script parameter the panel only keeps, like a Doepfer's knobs) nothing at all
            for (std::size_t p = 0; p < d->params.size(); ++p) {
                Messages low, high;
                CHECK(d->messages(static_cast<int>(p), d->params[p].min, d->channel, low));
                CHECK(d->messages(static_cast<int>(p), d->params[p].max, d->channel, high));
                const bool script = d->params[p].scriptRef >= 0;
                CHECK(!high.empty() || (script && low.empty()));
                CHECK(!low.empty() || script);
            }
        }
    }

    std::string error;
    // the Evolver: Program Parameter, F0 01 20 01 01 pp vl vh F7 (manual v3.2a)
    if (const auto evo = ctrlr::load("../ctrlr6/evolver/evolver.json", error)) {
        CHECK(evo->params.size() == 194);   // 128, the Lua control, 64 sequencer steps, the poly chain switch
        // the poly chain switch: CC 102 to instance A (0 off, 1 on)
        CHECK((build(*evo, "poly_chain", 1, 1) == Messages{{0xB0, 102, 1}}));
        CHECK((build(*evo, "poly_chain", 0, 1) == Messages{{0xB0, 102, 0}}));
        CHECK((build(*evo, "seq_2_step_3", 101, 1) == Messages{{0xF0, 0x01, 0x20, 0x01, 0x08, 18, 0x05, 0x06, 0xF7}}));
        CHECK((build(*evo, "osc_2_fine_tune", 200, 1) == Messages{{0xF0, 0x01, 0x20, 0x01, 0x01, 0x05, 0x04, 0x06, 0xF7}}));   // clamped to 100: 0x64
        CHECK((build(*evo, "filter_frequency", 164, 1) == Messages{{0xF0, 0x01, 0x20, 0x01, 0x01, 0x10, 0x04, 0x0A, 0xF7}}));
        CHECK(evo->params[static_cast<std::size_t>(evo->find("lfo_1_shape"))].text(3) == "Square");
        CHECK(evo->params[static_cast<std::size_t>(evo->find("filter_env_amount"))].text(99) == "+0");
        // its front panel's hooks
        FakeHost host(*evo);
        std::string err;
        evo->run(evo->onLoad, host, 0, &err);
        if (!err.empty()) std::printf("  onLoad: %s\n", err.c_str());
        CHECK(err.empty());
        CHECK(host.labels["osc_shape"] == "Shape/PW" && host.binds["mod_src"] == "mod_1_source" && host.binds["misc_value"] == "voice_volume");
        CHECK(host.labels["lpf"] == "LOW PASS FILTER - 4 POLE");
        host.setVar("osc", 4);
        CHECK(host.labels["osc_shape"] == "Shape" && host.labels["osc_kind"] == "Digital" && host.binds["osc_fm"] == "fm_3_4");
        host.setVar("route", 3);   // a fixed route picked: the modulators show it
        CHECK(host.vars["mod"] == 5 && host.labels["route_name"] == "Breath" && host.binds["mod_amt"] == "breath_amount");
        host.setVar("transpose", 1);   // main parameter 3: 48
        CHECK((host.sent.size() == 1 && host.sent[0] == Bytes{0xF0, 0x01, 0x20, 0x01, 0x09, 3, 0x00, 0x03, 0xF7}));
        CHECK(host.lines[1] == "Transpose +1 oct");
        // the Key Sync key: lit when the LFO's amount is past 100, a tap moves it across
        const ctrlr::Page& front = evo->pages.front();
        CHECK(front.absolute && front.name == "PANEL");
        const auto keySync = std::find_if(front.elements.begin(), front.elements.end(), [](const ctrlr::Element& e) { return e.litRef >= 0 && e.tapRef >= 0 && e.id.empty(); });
        CHECK(keySync != front.elements.end());
        if (keySync != front.elements.end()) {
            host.values["lfo_1_amount"] = 40;
            CHECK(!evo->run(keySync->litRef, host, 0));
            evo->run(keySync->tapRef, host, 0);
            CHECK(host.values["lfo_1_amount"] == 140 && evo->run(keySync->litRef, host, 0));
        }
        // MIDI Sync: main parameter 7 to 2 (MIDI clock in), and the Core's clock on
        host.sent.clear();
        host.setVar("sync", 1);
        CHECK(host.clocked && (host.sent.size() == 1 && host.sent[0] == Bytes{0xF0, 0x01, 0x20, 0x01, 0x09, 7, 0x02, 0x00, 0xF7}));
        // the playing step: 16ths (6 clocks), so tick 36 is step 7; sequence 2 restarts at its 5th step
        host.values["program_clock_divide"] = 6;
        host.values["seq_2_step_5"] = 101;
        evo->run(evo->onTick, host, 36, &err);
        CHECK(err.empty() && host.colours["s1_7"] == "#ffc85a" && host.colours["s2_3"] == "#ffc85a");
        evo->run(evo->onTick, host, 42, &err);
        CHECK(host.colours["s1_7"].empty() && host.colours["s1_8"] == "#ffc85a" && host.colours["s2_4"] == "#ffc85a");
        evo->run(evo->onTick, host, -1, &err);   // stopped: nothing lit
        CHECK(host.colours["s1_8"].empty() && host.colours["s2_4"].empty());
        // the Lua control: oscillators 1 and 2 at once
        CHECK((build(*evo, "osc12_frequency", 48, 1) ==
               Messages{{0xF0, 0x01, 0x20, 0x01, 0x01, 0x00, 0x00, 0x03, 0xF7}, {0xF0, 0x01, 0x20, 0x01, 0x01, 0x04, 0x00, 0x03, 0xF7}}));
    } else {
        std::printf("  %s\n", error.c_str());
        CHECK(false);
    }
    // the D Station: controllers on its channel
    if (const auto ds = ctrlr::load("../ctrlr6/dstation/dstation.json", error)) {
        CHECK(ds->channel == 10 && ds->programs == 40);
        CHECK((build(*ds, "tr808_bass_drum_decay", 100, 10) == Messages{{0xB9, 25, 100}}));
        CHECK((build(*ds, "tr909_ride_decay", 7, 1) == Messages{{0xB0, 119, 7}}));
        CHECK(ds->params[static_cast<std::size_t>(ds->find("tr808_snare_drum_pan"))].text(64) == "+0");
        CHECK(ds->noteMaps.size() == 2);
    } else {
        CHECK(false);
    }
    // the XIAO MIDI Synthesizer (SAM2695): the datasheet's own message examples
    if (const auto x = ctrlr::load("../ctrlr6/xiao-synth/xiao-synth.json", error)) {
        CHECK(x->programs == 128);
        // NRPN 0120h (TVF cutoff): CC99 = 1, CC98 = 20h, CC6 = vv
        CHECK((build(*x, "cutoff", 80, 2) == Messages{{0xB1, 99, 0x01}, {0xB1, 98, 0x20}, {0xB1, 6, 80}}));
        // NRPN 3707h master volume
        CHECK((build(*x, "master_volume", 100, 1) == Messages{{0xB0, 99, 0x37}, {0xB0, 98, 0x07}, {0xB0, 6, 100}}));
        // RPN 0000h bend range
        CHECK((build(*x, "bend_range", 12, 1) == Messages{{0xB0, 101, 0}, {0xB0, 100, 0}, {0xB0, 6, 12}}));
        // GS reverb master level 40 01 33, Roland checksum: (40h + 01h + 33h + 64) -> 128 - 52 = 76 (4Ch)
        CHECK((build(*x, "reverb_level", 64, 1) == Messages{{0xF0, 0x41, 0x00, 0x42, 0x12, 0x40, 0x01, 0x33, 64, 0x4C, 0xF7}}));
        // NRPN 375Fh: the switches share one byte. Power-up is 3Bh; reverb off leaves 1Bh, then echo on 5Bh
        CHECK((build(*x, "fx_rev", 0, 1) == Messages{{0xB0, 99, 0x37}, {0xB0, 98, 0x5F}, {0xB0, 6, 0x1B}}));
        CHECK((build(*x, "fx_ech", 1, 1) == Messages{{0xB0, 99, 0x37}, {0xB0, 98, 0x5F}, {0xB0, 6, 0x5B}}));
        CHECK((build(*x, "mono", 1, 3) == Messages{{0xB2, 126, 0}}));
        CHECK(x->params[static_cast<std::size_t>(x->find("eq_bass"))].center == 64);
    } else {
        CHECK(false);
    }
    CHECK((ctrlr::Device::programChange(5, 3) == Bytes{0xC2, 5}));

    // the other message types, and the loader's complaints
    const std::string head = R"({"format":"ctrlr6","version":1,"device":{"id":"t","name":"T"},"midi":{"parameters":[)";
    const std::string tail = R"(]},"ui":{"pages":[{"name":"P","panels":[{"title":"X","groups":[{"title":"G","controls":[{"param":"a"}]}]}]}]}})";
    if (const auto t = loadText("types", head + R"({"id":"a","type":"nrpn","number":300,"max":1000},
        {"id":"b","type":"cc14","number":1,"max":16383},{"id":"c","type":"pitchbend"},
        {"id":"d","type":"sysex","sysex":["F0","7E","ch","pph","ppl","v7h","v7l","F7"],"number":200,"max":300},
        {"id":"e","type":"sysex","script":"local s = 0 for i = 1, value do s = s + i end return {0xF0, channel, s % 128, 0xF7}"})" + tail, error)) {
        CHECK((build(*t, "a", 700, 2) == Messages{{0xB1, 99, 2}, {0xB1, 98, 44}, {0xB1, 6, 5}, {0xB1, 38, 60}}));
        CHECK((build(*t, "b", 300, 1) == Messages{{0xB0, 1, 2}, {0xB0, 33, 44}}));
        CHECK((build(*t, "c", 8192, 1) == Messages{{0xE0, 0, 64}}));
        CHECK((build(*t, "d", 300, 4) == Messages{{0xF0, 0x7E, 3, 1, 72, 2, 44, 0xF7}}));
        CHECK((build(*t, "e", 10, 16) == Messages{{0xF0, 15, 55, 0xF7}}));
    } else {
        std::printf("  %s\n", error.c_str());
        CHECK(false);
    }
    CHECK(!loadText("token", head + R"({"id":"a","type":"sysex","sysex":["F0","zz","F7"]})" + tail, error));
    CHECK(error.find("zz") != std::string::npos);
    CHECK(!loadText("lua", head + R"({"id":"a","type":"sysex","script":"return {"})" + tail, error));
    CHECK(!loadText("param", head + R"({"id":"b"})" + tail, error));
    CHECK(error.find("no such parameter") != std::string::npos);
    CHECK(!loadText("escape", R"({"format":"ctrlr6","device":{},"midi":{"parameters":[{"id":"a"}]},"ui":{"resources":{"icon":"../../x.png"},)"
                              R"("pages":[{"panels":[{"groups":[{"controls":[{"param":"a"}]}]}]}]}})", error));
    CHECK(error.find("outside") != std::string::npos);
    // a script reaches nothing outside: no io, no os
    if (const auto t = loadText("sandbox", head + R"({"id":"a","type":"sysex","script":"io.open('/tmp/x','w') return {}"})" + tail, error)) {
        Messages m;
        CHECK(!t->messages(0, 1, 1, m, &error));
    }

    // a hook that never ends is stopped, and the panel goes on
    if (const auto t = loadText("forever", R"J({"format":"ctrlr6","device":{},"midi":{"parameters":[{"id":"a"}]},"vars":{"v":0},
        "hooks":{"onLoad":"while true do end","onVar":{"v":"ui.label('x', 'ok ' .. value)"}},
        "ui":{"pages":[{"name":"P","layout":"absolute","design":[100,100],"elements":[{"type":"knob","pos":[0,0],"param":"a"}]}]}})J", error)) {
        FakeHost host(*t);
        std::string err;
        t->run(t->onLoad, host, 0, &err);
        CHECK(err.find("too long") != std::string::npos);
        host.setVar("v", 7);
        CHECK(host.labels["x"] == "ok 7");
    } else {
        std::printf("  %s\n", error.c_str());
        CHECK(false);
    }
    CHECK(!loadText("badvar", R"({"format":"ctrlr6","device":{},"midi":{"parameters":[{"id":"a"}]},
        "ui":{"pages":[{"layout":"absolute","elements":[{"type":"knob","pos":[0,0],"param":"x_{nope}"}]}]}})", error));
    CHECK(error.find("names no var") != std::string::npos);

    // the Evolver's sequencer steps read as their track's destination takes them
    if (const auto evo = ctrlr::load("../ctrlr6/evolver/evolver.json", error)) {
        FakeHost host(*evo);
        const int step = evo->find("seq_1_step_1");
        host.values["seq_1_destination"] = 1;    // Osc1 Freq: a note
        CHECK(evo->text(step, 25, &host) == "C#2");
        host.values["seq_1_destination"] = 25;   // Pan: either side of the middle
        CHECK(evo->text(step, 40, &host) == "L10" && evo->text(step, 50, &host) == "C");
        host.values["seq_1_destination"] = 6;    // Osc1 Level: a percentage
        CHECK(evo->text(step, 40, &host) == "40%");
        CHECK(evo->text(step, 101, &host) == "RST" && evo->text(step, 102, &host) == "OFF");
        CHECK(evo->looks.size() == 2 && evo->looks[0].name == "BLUE");

        // its MIDI IN: a Program Change asks for the edit buffer, and the dump that comes back
        // (here the factory set's bank 1 program 1, as an edit buffer) lands on every parameter
        CHECK(evo->onProgramIn >= 0 && evo->onSysex >= 0);
        CHECK(evo->banks == 4 && evo->bankCc == 32);   // Bank Select: CC 32, banks 1 - 4
        evo->run(evo->onProgramIn, host, 0);
        CHECK(!host.sent.empty() && (host.sent.back() == Bytes{0xF0, 0x01, 0x20, 0x01, 0x06, 0xF7}));
        std::ifstream f("../../limbs/evolver/resources/Evolver_Programs_All_3-0.syx", std::ios::binary);
        const Bytes all((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        CHECK(all.size() >= 228 && all[4] == 0x02);
        if (all.size() >= 228) {
            Bytes edit = {0xF0, 0x01, 0x20, 0x01, 0x03};                  // kind 03: no bank or program
            edit.insert(edit.end(), all.begin() + 7, all.begin() + 227);   // the 220 packed bytes
            edit.push_back(0xF7);
            Bytes plain;                                                   // unpacked here, to compare
            for (std::size_t i = 7; i + 1 < 228; i += 8)
                for (std::size_t j = 0; j < 7 && i + 1 + j < 227; ++j) plain.push_back(static_cast<unsigned char>(all[i + 1 + j] | (((all[i] >> j) & 1) << 7)));
            host.updated.clear();
            std::string why;
            evo->run(evo->onSysex, host, edit, &why);
            if (!why.empty()) std::printf("  %s\n", why.c_str());
            CHECK(plain.size() == 192 && host.updated.size() == 192);
            bool same = plain.size() == 192;
            for (const ctrlr::Param& p : evo->params) {
                const int kind = p.sysex.size() > 4 ? std::stoi(p.sysex[4], nullptr, 16) : -1;
                const std::size_t at = kind == 1 ? static_cast<std::size_t>(p.number) : kind == 8 ? 128 + static_cast<std::size_t>(p.number) : 999;
                if (at < plain.size()) same = same && host.updated.count(p.id) && host.updated[p.id] == plain[at];
            }
            CHECK(same);
            // a knob turned on the Evolver: Program Parameter 3 (Osc 1 Level) = 0x5A
            host.updated.clear();
            evo->run(evo->onSysex, host, Bytes{0xF0, 0x01, 0x20, 0x01, 0x01, 3, 0x0A, 0x05, 0xF7});
            int p3 = -1;
            for (const ctrlr::Param& p : evo->params)
                if (p.number == 3 && p.sysex.size() > 4 && p.sysex[4] == "01") p3 = host.updated.count(p.id) ? host.updated[p.id] : -1;
            CHECK(p3 == 0x5A);
        }
    } else {
        std::printf("  %s\n", error.c_str());
        CHECK(false);
    }

    // the prophet module (limbs/prophet/): every VS parameter's NRPN gives back its value through the
    // firmware's slider rule, and an edit-buffer dump lands on every parameter. The vector is
    // written with the panel by limbs/prophet/tools/vs_ctrlr.cpp, from upstream's own dump code.
    if (const auto vs = ctrlr::load("../ctrlr6/prophet-vs/prophet-vs.json", error)) {
        CHECK(vs->port == "prophet" && vs->banks == 2 && vs->bankCc == 32 && vs->programs == 100);
        CHECK((build(*vs, "set_volume", 100, 3) == Messages{{0xB2, 99, 16}, {0xB2, 98, 0}, {0xB2, 6, 100}}));
        std::ifstream f("prophet-vs-dump.txt");
        Bytes dump;
        std::string line;
        std::getline(f, line);
        for (std::size_t i = 0; i + 1 < line.size(); i += 3) dump.push_back(static_cast<unsigned char>(std::stoi(line.substr(i, 2), nullptr, 16)));
        CHECK(dump.size() == 169 && dump[0] == 0xF0 && dump.back() == 0xF7);
        FakeHost host(*vs);
        std::string why;
        vs->run(vs->onSysex, host, dump, &why);
        if (!why.empty()) std::printf("  %s\n", why.c_str());
        CHECK(host.values["program"] == dump[3] && !host.lines[0].empty());
        int params = 0, wrongDump = 0, wrongSend = 0;
        std::string id;
        int want = 0, number = 0, n = 0;
        while (f >> id >> want >> number >> n) {
            ++params;
            if (!host.updated.count(id) || host.updated[id] != want) {
                if (++wrongDump < 5) std::printf("  prophet-vs %s: dump gives %d, want %d\n", id.c_str(), host.updated.count(id) ? host.updated[id] : -1, want);
            }
            for (int v = 0; v < n; ++v) {
                const Messages m = build(*vs, id, v, 1);
                const bool shape = m.size() == 4 && m[0] == Bytes{0xB0, 99, static_cast<unsigned char>(number >> 7)} &&
                                   m[1] == Bytes{0xB0, 98, static_cast<unsigned char>(number & 127)} && m[2].size() == 3 && m[2][1] == 38 &&
                                   m[3].size() == 3 && m[3][1] == 6;
                const int pos = shape ? (m[3][2] << 1) | (m[2][2] >> 6) : -1;
                if (!shape || ((pos * n) >> 8) != v)   // the firmware: value = minimum + position * n / 256
                    if (++wrongSend < 5) std::printf("  prophet-vs %s = %d sends position %d\n", id.c_str(), v, pos);
            }
        }
        std::printf("prophet-vs: %d parameters, %d read wrong from the dump, %d sent wrong\n", params, wrongDump, wrongSend);
        CHECK(params >= 140 && wrongDump == 0 && wrongSend == 0);
        host.sent.clear();
        vs->run(vs->onLoad, host, 0);   // asks the module to send its changes, then for its edit buffer
        CHECK((host.sent == Messages{{0xB0, 99, 16}, {0xB0, 98, 10}, {0xB0, 6, 3}, {0xF0, 0x01, 0x00, 0x7E, 0xF7}}));
    } else {
        std::printf("  %s\n", error.c_str());
        CHECK(false);
    }

    // the odyssey board: every value of every parameter goes as the firmware's own sysexSet
    // builds it - so the device file cannot drift from Proto.hpp and ParamInfo.hpp
    if (const auto oddy = ctrlr::load("../ctrlr6/oddy/oddy.json", error)) {
        int checked = 0, wrong = 0;
        for (int voice = 1; voice <= 3; ++voice)
            for (int i = 0; i < static_cast<int>(oddy->params.size()); ++i) {
                const ctrlr::Param& p = oddy->params[static_cast<std::size_t>(i)];
                const auto id = static_cast<odyssey::Param>(p.number);
                const odyssey::ParamInfo* info = odyssey::paramInfo(id);
                CHECK(info != nullptr);
                if (!info) continue;
                const bool global = p.number >= 0x100;
                for (int v = p.min; v <= p.max; v += std::max(1, (p.max - p.min) / 97)) {
                    std::uint16_t raw = 0;
                    if (info->kind == odyssey::ParamKind::continuous) raw = static_cast<std::uint16_t>(v << 2);
                    else raw = odyssey::paramFromValue(*info, static_cast<float>(v));
                    unsigned char want[odyssey::sysexSetLength];
                    odyssey::sysexSet(want, global ? odyssey::globalVoice : static_cast<std::uint8_t>(voice - 1), static_cast<std::uint16_t>(p.number), raw);
                    Messages got;
                    oddy->messages(i, v, voice, got);
                    ++checked;
                    if (got != Messages{Bytes(want, want + odyssey::sysexSetLength)}) {
                        if (++wrong < 5) std::printf("  oddy %s = %d on voice %d differs\n", p.id.c_str(), v, voice);
                    }
                }
                // and a slider shows a value in its own units, the switches their names
                if (info->kind == odyssey::ParamKind::continuous) CHECK(!oddy->text(i, p.def, nullptr).empty());
            }
        std::printf("oddy: %d messages checked against sysexSet, %d differ\n", checked, wrong);
        CHECK(wrong == 0 && checked > 1000);
        CHECK(oddy->presets.size() >= 8 && !oddy->presets[0].whole);
        CHECK(oddy->text(oddy->find("cutoff"), 16383, nullptr) == "18000Hz");
        CHECK(oddy->channelPerInstance && oddy->port == "oddy");
        FakeHost host(*oddy);   // the LFO's slider becomes a note value when it follows the clock
        host.values["lfo_sync"] = 1;
        oddy->run(oddy->onLoad, host, 0);
        CHECK(host.binds["lfo_rate"] == "lfo_division" && host.dims["sh_rate"] && host.dims["rt_rate"]);
    } else {
        std::printf("  %s\n", error.c_str());
        CHECK(false);
    }

    // the XIAO synth (SAM2695, limbs/xiaosynth/firmware): GS part addresses, the firmware's own
    // NRPNs and commands, and what the firmware reports back landing on the panel
    if (const auto xs = ctrlr::load("../ctrlr6/xiao-synth/xiao-synth.json", error)) {
        CHECK(xs->port == "XIAO");
        // channel 10 is GS part 0, channel 1 part 1, channel 11 part 10 (40 1p 15: part mode)
        CHECK((build(*xs, "rhythm", 1, 10) == Messages{{0xF0, 0x41, 0x00, 0x42, 0x12, 0x40, 0x10, 0x15, 1, 0x1A, 0xF7}}));
        CHECK((build(*xs, "rhythm", 1, 1) == Messages{{0xF0, 0x41, 0x00, 0x42, 0x12, 0x40, 0x11, 0x15, 1, 0x19, 0xF7}}));
        CHECK((build(*xs, "caf_amp", 100, 11) == Messages{{0xF0, 0x41, 0x00, 0x42, 0x12, 0x40, 0x2A, 0x22, 100, 0x10, 0xF7}}));
        CHECK((build(*xs, "layer_mode", 1, 1) == Messages{{0xB0, 99, 0x70}, {0xB0, 98, 0}, {0xB0, 6, 1}}));
        CHECK((build(*xs, "master_tune", 150, 1) == Messages{{0xF0, 0x41, 0x00, 0x42, 0x12, 0x40, 0x00, 0x00, 0, 5, 0x0F, 4, 0x28, 0xF7}}));
        CHECK((build(*xs, "fw_store", 1, 1) == Messages{{0xF0, 0x7D, 0x58, 0x10, 0, 0xF7}}));
        CHECK(build(*xs, "fw_store", 0, 1).empty());
        CHECK((build(*xs, "drum_pitch", 70, 10) == Messages{{0xB9, 99, 0x18}, {0xB9, 98, 36}, {0xB9, 6, 70}}));
        FakeHost host(*xs);
        std::string why;
        xs->run(xs->onLoad, host, 0, &why);
        // a dump's pieces: an effect byte, a GS reverb time, channel 1's part mode, the part's switches
        xs->run(xs->onNrpn, host, Bytes{0x37, 0x5F, 0x62, 0}, &why);   // echo, reverb, 2-band EQ
        xs->run(xs->onSysex, host, Bytes{0xF0, 0x41, 0x00, 0x42, 0x12, 0x40, 0x01, 0x34, 90, 0x00, 0xF7}, &why);
        xs->run(xs->onSysex, host, Bytes{0xF0, 0x41, 0x00, 0x42, 0x12, 0x40, 0x11, 0x15, 1, 0x00, 0xF7}, &why);
        xs->run(xs->onSysex, host, Bytes{0xF0, 0x41, 0x00, 0x42, 0x12, 0x40, 0x12, 0x15, 0, 0x00, 0xF7}, &why);   // another part's: not this one
        xs->run(xs->onSysex, host, Bytes{0xF0, 0x7D, 0x58, 0x04, 0, 127, 1, 0, 0xF7}, &why);
        xs->run(xs->onNrpn, host, Bytes{0x1A, 36, 50, 0}, &why);   // the drum note shown: its level
        if (!why.empty()) std::printf("  xiao-synth: %s\n", why.c_str());
        CHECK(host.updated["fx_ech"] == 1 && host.updated["fx_rev"] == 1 && host.updated["fx_chr"] == 0 && host.updated["fx_eq"] == 1);
        CHECK(host.updated["reverb_time"] == 90);
        CHECK(host.updated["rhythm"] == 1);
        CHECK(host.updated["bank"] == 1 && host.updated["mono"] == 1 && host.updated["porta"] == 0);
        CHECK(host.updated["drum_level"] == 50);
        // another drum note shows its own values; this one's come back with it
        xs->run(xs->onParam.at("drum_note"), host, 38, &why);
        CHECK(host.updated["drum_level"] == 127);
        xs->run(xs->onParam.at("drum_note"), host, 36, &why);
        CHECK(host.updated["drum_level"] == 50);
        CHECK(why.empty());
    } else {
        std::printf("  %s\n", error.c_str());
        CHECK(false);
    }

    // the Doepfer panels: set up by program changes, notes and controllers in learn mode, or by remote
    if (const auto m = ctrlr::load("../ctrlr6/mcv4/mcv4.json", error)) {
        CHECK(m->keyboard);
        CHECK((build(*m, "curve", 1, 1) == Messages{{0xC0, 19}}));   // program change #20: Hz/V
        CHECK((build(*m, "assign", 3, 2) == Messages{{0xC1, 17}}));   // #18: stack
        CHECK((build(*m, "ref_note", 48, 3) == Messages{{0x92, 48, 100}, {0x82, 48, 0}}));
        CHECK((build(*m, "cv4_cc", 32, 1).empty()));   // not a controller it takes
        CHECK((build(*m, "cv2", 90, 1) == Messages{{0xD0, 90}}));
        FakeHost host(*m);
        std::string why;
        m->run(m->onParam.at("cv4_cc"), host, 74, &why);
        CHECK((build(*m, "cv4", 64, 5) == Messages{{0xB4, 74, 64}}));
        CHECK(why.empty());
    } else {
        std::printf("  %s\n", error.c_str());
        CHECK(false);
    }
    // the MiniBrute: its settings by the controllers of Arturia's manual, its own SysEx only to a synth that said it is one
    if (const auto mb = ctrlr::load("../ctrlr6/minibrute/minibrute.json", error)) {
        CHECK((build(*mb, "note_priority", 2, 1) == Messages{{0xB0, 111, 106}}));   // 84 to 127 = High
        CHECK((build(*mb, "aftertouch_curve", 0, 3) == Messages{{0xB2, 116, 20}}));  // 0 to 41 = Exponential
        CHECK((build(*mb, "local", 1, 1) == Messages{{0xB0, 122, 127}}));
        CHECK((build(*mb, "send_channel", 16, 1) == Messages{{0xB0, 103, 16}}));
        CHECK((build(*mb, "seq_step", 1, 1) == Messages{{0xB0, 107, 45}}));   // 30 to 59 = 1/8
        CHECK((build(*mb, "aftertouch", 77, 2) == Messages{{0xD1, 77}}));
        CHECK((build(*mb, "cutoff", 70, 1).empty() && build(*mb, "step_9", 60, 1).empty()));   // the sheet and the pattern: never by themselves
        FakeHost host(*mb);
        std::string why;
        const auto lua = [&](int ref, int v = 0) { mb->run(ref, host, v, &why); };
        const auto key = [&](const char* label) {   // tap the key with this name
            for (const ctrlr::Element& e : mb->pages[0].elements)
                if (e.type == "key" && e.label == label) { lua(e.tapRef); return; }
            CHECK(!"no such key");
        };
        const auto in = [&](const Bytes& b) { mb->run(mb->onSysex, host, b, &why); };
        const Bytes who{0xF0, 0x7E, 0x7F, 0x06, 0x01, 0xF7}, mini{0xF0, 0x7E, 0x01, 0x06, 0x02, 0x00, 0x20, 0x6B, 0x04, 0x00, 0x01, 0x01, 0x01, 0x00, 0x03, 0x02, 0xF7};
        lua(mb->onLoad);
        CHECK(host.sent.empty());   // nothing goes out by itself
        key("5");   // the channel it listens on: told on the old one, then the panel goes there
        CHECK((host.sent == Messages{{0xB0, 102, 5}}) && host.on == 5 && host.vars["rx"] == 5);
        key("All");
        CHECK((host.sent.back() == Bytes{0xB4, 102, 17}) && host.on == 5);
        host.sent.clear();
        // reading: who is it, then one question after the other
        key("Read");
        CHECK((host.sent == Messages{who}));
        Bytes micro = mini;
        micro[10] = 0x02;   // a MicroBrute: nothing of ours goes to it
        in(micro);
        CHECK(host.sent.size() == 1);
        key("Read");
        host.sent.clear();
        in(mini);
        const auto reply = [&](int number, int value) {
            in({0xF0, 0x00, 0x20, 0x6B, 0x04, 0x01, 0x00, 0x01, static_cast<unsigned char>(number), static_cast<unsigned char>(value), 0, 0, 0, 0, 0, 0, 0, 0, 0xF7});
        };
        const int numbers[] = {0x05, 0x07, 0x0B, 0x0F, 0x11}, values[] = {2, 9, 1, 1, 2};
        for (int i = 0; i < 5; ++i) {
            CHECK(host.sent.size() == static_cast<std::size_t>(i + 1));
            CHECK(host.sent.back().size() == 10 && host.sent.back()[7] == 0x00 && host.sent.back()[8] == numbers[i] + 1);
            reply(numbers[i], values[i]);
        }
        CHECK(host.sent.size() == 5 && host.on == 3 && host.vars["rx"] == 3 && host.updated["send_channel"] == 10 && host.updated["note_priority"] == 1);
        CHECK(host.updated["lfo_retrig"] == 1 && host.updated["velocity_curve"] == 2);
        // storing takes two taps, and each setting is read back
        host.sent.clear();
        key("Store");
        CHECK(host.sent.empty() && host.vars["arm"] == 1);
        key("Store");
        CHECK((host.sent == Messages{who}));
        in(mini);
        CHECK(host.sent.size() == 3 && host.sent[1].size() == 11 && host.sent[1][7] == 0x01 && host.sent[1][8] == 0x05 && host.sent[1][9] == 2);
        for (int i = 0; i < 5; ++i) reply(numbers[i], values[i]);
        CHECK(host.sent.size() == 11 && host.lines[1] == "Stored, and read back the same");
        // a pattern of the SE: 36 steps go as 32 and 4, a rest as 7F, zeros after the end
        host.values["pattern_length"] = 36;
        host.values["step_2"] = 0;
        host.values["step_36"] = 60;
        host.setVar("pattern", 5);
        host.sent.clear();
        key("Store it");
        key("Store it");
        in(mini);
        CHECK(host.sent.size() == 4);
        const Bytes a = host.sent[1], b = host.sent[2];
        CHECK(a.size() == 45 && a[7] == 0x23 && a[8] == 0x3A && a[9] == 4 && a[10] == 0 && a[11] == 32 && a[12] == 48 && a[13] == 0x7F && a[44] == 0xF7);
        CHECK(b.size() == 45 && b[10] == 32 && b[11] == 4 && b[15] == 60 && b[16] == 0 && b[43] == 0);
        CHECK((Bytes(host.sent[3].begin() + 7, host.sent[3].end()) == Bytes{0x03, 0x3B, 4, 0, 32, 0xF7}));
        in(a), in(b);   // it answers with what it holds
        CHECK(host.lines[1] == "Stored, and read back the same");
        key("Read it");
        in(mini);
        in(a), in(b);
        CHECK(host.updated["pattern_length"] == 36 && host.updated["step_2"] == 0 && host.updated["step_36"] == 60);
        // the change to an SE: two taps, then the very message Arturia gave
        host.sent.clear();
        key("Turn it into an SE: sequencer");
        host.setVar("view", 1);   // looking elsewhere disarms it
        key("Turn it into an SE: sequencer");
        CHECK(host.sent.empty());
        key("Turn it into an SE: sequencer");
        in(mini);
        CHECK((host.sent.back() == Bytes{0xF0, 0x00, 0x20, 0x6B, 0x04, 0x01, 0x75, 0x01, 0x3E, 0x01, 0xF7}) && host.vars["model"] == 1);
        CHECK(host.binds["arpseq1"] == "seq");
        if (!why.empty()) std::printf("  minibrute: %s\n", why.c_str());
        CHECK(why.empty());
    } else {
        std::printf("  %s\n", error.c_str());
        CHECK(false);
    }
    if (const auto de = ctrlr::load("../ctrlr6/dark-energy-2/dark-energy-2.json", error)) {
        CHECK((build(*de, "assign", 5, 1) == Messages{{0xC0, 19}}));   // arpeggiator, hold
        CHECK((build(*de, "arp_sync", 1, 1) == Messages{{0xC0, 22}}));
        CHECK((build(*de, "arp_tempo", 0, 1) == Messages{{0xB0, 1, 0}}));
        CHECK((build(*de, "vcf_freq", 70, 1).empty()));   // the front panel: kept, never sent
    } else {
        std::printf("  %s\n", error.c_str());
        CHECK(false);
    }
    if (const auto a5 = ctrlr::load("../ctrlr6/a190-5/a190-5.json", error)) {
        CHECK((build(*a5, "mode", 3, 1).empty()));
        FakeHost host(*a5);
        std::string why;
        a5->run(a5->onParam.at("v3_channel"), host, 9, &why);
        CHECK((build(*a5, "v3_cv3", 50, 1) == Messages{{0xB8, 1, 50}}));   // on voice 3's channel, CC 1
        a5->run(a5->onParam.at("v3_cv3src"), host, 128, &why);
        CHECK((build(*a5, "v3_cv3", 50, 1) == Messages{{0xD8, 50}}));   // aftertouch
        CHECK(why.empty());
    } else {
        std::printf("  %s\n", error.c_str());
        CHECK(false);
    }
    if (const auto q = ctrlr::load("../ctrlr6/maq16-3/maq16-3.json", error)) {
        // remote on channel 16 by default: the row chosen first, then what changes
        CHECK((build(*q, "r2_mode", 3, 1) == Messages{{0xCF, 1}, {0xCF, 11}}));   // row 2, random
        CHECK((build(*q, "r1_last", 8, 1) == Messages{{0xCF, 0}, {0xCF, 71}}));
        CHECK((build(*q, "r3_s16", 0, 1) == Messages{{0x8F, 83, 0}}));
        CHECK((build(*q, "r1_gate", 40, 1) == Messages{{0xBF, 7, 40}}));
        CHECK((build(*q, "dump", 1, 1) == Messages{{0xF0, 0x00, 0x20, 0x20, 0x10, 0x00, 0x23, 0x00, 0x00, 0xF7}}));
        FakeHost host(*q);
        std::string why;
        q->run(q->onParam.at("remote_ch"), host, 5, &why);
        CHECK((build(*q, "tempo", 100, 1) == Messages{{0xB4, 3, 100}}));
        CHECK(why.empty());
    } else {
        std::printf("  %s\n", error.c_str());
        CHECK(false);
    }

    // presets the user saved: written beside the instances, read back as theirs
    if (auto dev = ctrlr::load("../ctrlr6/oddy/oddy.json", error)) {
        ctrlr::Preset mine;
        mine.name = "MINE";
        mine.user = true;
        mine.values["cutoff"] = 1234;
        const std::size_t factory = dev->presets.size();
        dev->presets.push_back(mine);
        const std::string path = "/tmp/twonk-test-ctrlr/oddy.json";
        CHECK(ctrlr::savePresets(*dev, path));
        auto again = ctrlr::load("../ctrlr6/oddy/oddy.json", error);
        CHECK(again && ctrlr::loadPresets(*again, path, error));
        CHECK(again && again->presets.size() == factory + 1 && again->presets.back().user && again->presets.back().values["cutoff"] == 1234);
    }

    std::printf(failures ? "test_ctrlr: %d FAILED\n" : "test_ctrlr: ok\n", failures);
    return failures ? 1 : 0;
}
