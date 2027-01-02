// CellUi: a cell's panel sections read back from its program, the panel the core makes from
// the parameters' widget types, and the Lua's hooks and drawing.
#include "CELLS/CellUi.hpp"
#include "runtime/Cell.hpp"
#include "MIXER/QUADRAVERB/Describe.hpp"
#include "POLY/JD990/Describe.hpp"
#include "POLY/KORGM1/Describe.hpp"
#include "POLY/PPG/Describe.hpp"
#include "POLY/VIRUSC/Describe.hpp"
#include "POLY/PRO600/Describe.hpp"
#include "POLY/DEXED/Describe.hpp"
#include "99E/MODULAR/Describe.hpp"
#include "POLY/VALVE/Describe.hpp"
#include "json.hpp"

#include <algorithm>
#include <atomic>
#include <thread>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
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

struct FakeHost final : CellUi::Host {
    std::map<int, float> values;
    std::map<int, float> meters;
    std::map<int, std::string> texts;   ///< Those that say more than their number.
    std::map<std::string, float> core;
    int sets = 0;
    std::set<int> read;   ///< Whose values were asked for.
    std::vector<Preset> mine;   ///< The user's presets.
    unsigned int version = 1;
    unsigned int presetsVersion() override { return version; }
    std::vector<Preset> presets() override { return mine; }
    bool savePreset(const std::string& name, std::vector<std::pair<std::string, float>> v) override
    {
        removePreset(name);
        mine.push_back({name, std::move(v)});
        return true;
    }
    void removePreset(const std::string& name) override { mine.erase(std::remove_if(mine.begin(), mine.end(), [&](const Preset& p) { return p.name == name; }), mine.end()), ++version; }
    float value(int index) override
    {
        read.insert(index);
        return values[index];
    }
    void setValue(int index, float v) override
    {
        values[index] = v;
        ++sets;
    }
    std::string text(int index) override { return read.insert(index), texts.count(index) ? texts[index] : std::to_string(values[index]); }
    float traceStart = 0.0f;   ///< the first trace's first point
    int trace(int index, float* out, int capacity) override   // the first has a wave, the second a flat line, the third nothing yet, the fourth is being written
    {
        for (int i = 0; i < capacity && index < 2; ++i) out[i] = index == 0 ? 4.0f * std::sin(0.1f * static_cast<float>(i / 2)) : 1.0f;
        if (index == 0 && capacity > 0) out[0] += traceStart;
        return index < 2 ? capacity : index == 2 ? 0 : -1;
    }
    float meter(int index) override { return meters.count(index) ? meters[index] : 1.0f; }
    bool coreValue(const std::string& id, float& v) override
    {
        if (!core.count(id)) return false;
        v = core[id];
        return true;
    }
    bool setCoreValue(const std::string& id, float v) override
    {
        if (id.rfind(own, 0) != 0) return false;
        core[id] = v;
        if (own != "track.1.fx1.") ++sets;   // a rack's panel, whose pages set little else
        return true;
    }
    std::string own = "track.1.fx1.";   ///< The core's values its panel may set.
    std::vector<std::pair<int, std::string>> choices(const std::string&) override { return {{0, "OFF"}, {2, "ONE"}, {5, "TWO"}, {9, "99€ OUT 1"}}; }
    double tempo() override { return 120.0; }
    double beat() override { return 2.5; }
    bool running() override { return true; }
    std::string slot() override { return "track.1.fx1"; }
    std::vector<int> played;
    std::vector<std::pair<int, int>> notes;   ///< All of them, in turn.
    void play(int note, int velocity) override { played = {note, velocity}, notes.emplace_back(note, velocity); }
};

/// @brief STARDUST's parameters and meters as stardust_lpd says them (the ids its panel names).
cell::Descriptor stardustLike()
{
    const auto dRoom = std::make_unique<cell::Descriptor>(); cell::Descriptor& d = *dRoom;
    std::snprintf(d.name, sizeof d.name, "stardust_lpd");
    d.instances = 1;
    const char* groups[][7] = {{"BASS ENHANCER", "bass.phase", "bass.freq", "bass.q", "bass.gain", nullptr},
                               {"STEREO ENHANCER", "stereo.wide", "stereo.delay", nullptr},
                               {"MULTIBAND COMPRESSOR", "mb.input", "mb.thresh", "mb.ratio", "mb.attack", "mb.release", "mb.output"},
                               {"WIDEBAND COMPRESSOR", "wb.input", "wb.thresh", "wb.ratio", "wb.attack", "wb.release", "wb.output"},
                               {"TREBLE ENHANCER", "treble.phase", "treble.freq", "treble.q", "treble.gain", nullptr}};
    for (auto& g : groups)
        for (int i = 1; i < 7 && g[i]; ++i) {
            if (std::strstr(g[i], ".phase")) cell::addOption(d, g[i], "PHASE ROT", g[0], {"OFF", "2 POLE", "4 POLE", "8 POLE"}, 0, cell::radio);
            else cell::addParam(d, g[i], "X", g[0], 0, 1, 0.5f);
        }
    for (const char* m : {"in.l", "in.r"}) cell::addMeter(d, m, cell::level);
    for (const char* m : {"gr.1", "gr.2", "gr.3", "gr.4", "gr.5", "gr.6", "gr.7", "gr.8", "gr.wide"}) cell::addMeter(d, m, cell::gain);
    for (const char* m : {"out.l", "out.r"}) cell::addMeter(d, m, cell::level);
    return d;
}


/// @brief ALIENATOR's parameters and meters as the alienator cell says them (its panel.lua names them).
cell::Descriptor alienatorLike()
{
    const auto dRoom = std::make_unique<cell::Descriptor>(); cell::Descriptor& d = *dRoom;
    std::snprintf(d.name, sizeof d.name, "alienator");
    d.instances = 1;
    // 0 drive, 1 rate, 2 mode, 3 bits, 4 cutoff, 5 reso, 6 filter, 7 output, 8 mix, 9 rhythm, 10 period,
    // 11 lfo.depth, 12 lfo.target, 13 lfo.shape, 14 lfo.length
    cell::addParam(d, "drive", "INPUT DRIVE", "PEDAL", 0, 1, 0.3f);
    cell::addParam(d, "rate", "SAMPLE RATE", "PEDAL", 0, 1, 0.85f);
    cell::addOption(d, "mode", "MODE", "PEDAL", {"MAGNITUDE", "BINARY", "FOLD I", "FOLD II", "FOLD III", "FOLD IV", "SWAP I", "SWAP II"}, 0);
    cell::addParam(d, "bits", "BITS", "PEDAL", 1, 12, 8);
    cell::addParam(d, "cutoff", "CUTOFF", "PEDAL", 0, 1, 1);
    cell::addParam(d, "reso", "RESO", "PEDAL", 0, 1, 0.2f);
    cell::addOption(d, "filter", "ORIENTATION", "PEDAL", {"PRE", "POST"}, 1, cell::toggle);
    cell::addParam(d, "output", "OUTPUT", "PEDAL", 0, 1, 0.67f);
    cell::addParam(d, "mix", "MIX", "PEDAL", 0, 1, 1);
    cell::addOption(d, "rhythm", "RHYTHM", "PEDAL", {"STEADY", "BLINK"}, 0, cell::toggle);
    cell::addOption(d, "period", "PERIOD", "PEDAL", {"1/32", "1/16", "1/8T", "1/8", "1/4", "1/2", "1 BAR", "2 BARS"}, 3);
    cell::addParam(d, "lfo.depth", "DEPTH", "LFO", 0, 1, 0);
    cell::addOption(d, "lfo.target", "TARGET", "LFO", {"RATE", "CUTOFF", "BITS", "DRIVE"}, 0, cell::radio);
    cell::addOption(d, "lfo.shape", "SHAPE", "LFO", {"SINE", "TRI", "SAW", "SQUARE", "S&H"}, 0, cell::radio);
    cell::addOption(d, "lfo.length", "LENGTH", "LFO", {"PERIOD", "1/16", "1/8", "1/4", "1/2", "1 BAR", "2 BARS", "4 BARS"}, 5);
    for (const char* m : {"bit.0", "bit.1", "bit.2", "bit.3", "bit.4", "bit.5", "bit.6", "bit.7", "bit.8", "bit.9", "bit.10", "bit.11", "gate", "lfo", "in", "out"})
        cell::addMeter(d, m, cell::level);
    return d;
}

/// @brief T-RESONATOR's parameters and meters as its cell says them (its panel.lua names them).
cell::Descriptor tresonatorLike()
{
    const auto dRoom = std::make_unique<cell::Descriptor>(); cell::Descriptor& d = *dRoom;
    std::snprintf(d.name, sizeof d.name, "tresonator");
    d.instances = 1;
    for (const char* id : {"gain", "intensity", "lfo.rate", "env.1", "env.2", "cutoff.1", "cutoff.2", "feedback.1", "feedback.2", "mix.21", "mix.12", "fm.21", "fm.12"})
        cell::addParam(d, id, "X", "IN", -1, 1, 0);
    cell::addOption(d, "program", "PROGRAM", "DELAY", {"1", "2", "3", "4", "5", "6", "7", "8"}, 5, cell::list);   // 13
    for (const char* id : {"para.1", "para.2", "delay.in.1", "delay.in.2", "delay.fb.1", "delay.fb.2"}) cell::addParam(d, id, "X", "DELAY", -1, 1, 0);
    cell::addOption(d, "on", "ON", "OUT", {}, 1, cell::toggle);   // 20
    for (const char* id : {"comp", "level", "mix"}) cell::addParam(d, id, "X", "OUT", 0, 1, 0);
    for (const char* m : {"in", "out", "reduction", "mod.up", "mod.down"}) cell::addMeter(d, m, cell::level);
    return d;
}

/// @brief A tap on the strip ("rack") or the full view (""), at the size where a unit of the rack kit is a pixel.
void tapUnits(CellUi& ui, const char* view, float x, float y)
{
    const float h = *view ? 250.0f : 762.0f;
    CellUi::Pointer p;
    p.inside = p.down = p.pressed = true, p.x = x, p.y = y;
    ui.draw(view, 1734.0f, h, p);
    ui.draw(view, 1734.0f, h, {});
}

/// @brief What the cell @p program says of itself (--describe): its values with their ranges, its meters.
std::unique_ptr<cell::Descriptor> described(const std::string& program)
{
    auto d = std::make_unique<cell::Descriptor>();
    std::string all;
    if (FILE* p = popen((program + " --describe").c_str(), "r")) {
        char buffer[4096];
        for (std::size_t n; (n = fread(buffer, 1, sizeof buffer, p)) > 0;) all.append(buffer, n);
        pclose(p);
    }
    const nlohmann::json j = nlohmann::json::parse(all, nullptr, false);
    if (j.is_discarded()) return d;
    std::snprintf(d->name, sizeof d->name, "%s", j["name"].get<std::string>().c_str());
    d->instances = 1;
    for (const auto& q : j["params"]) {
        const std::string id = q["id"], label = q["label"], group = q["group"];
        if (q.contains("options")) {
            cell::addOption(*d, id.c_str(), label.c_str(), group.c_str(), {"A", "B"}, 0);
            cell::ParamInfo& p = d->params[d->paramCount - 1];
            p.options = 0;
            for (const auto& o : q["options"]) std::snprintf(p.optionNames[p.options++], sizeof p.optionNames[0], "%s", o.get<std::string>().c_str());
        } else {
            cell::addParam(*d, id.c_str(), label.c_str(), group.c_str(), 0, 1, 0);
        }
        cell::ParamInfo& p = d->params[d->paramCount - 1];
        p.min = q["min"], p.max = q["max"], p.def = q["default"];
    }
    for (const auto& m : j["meters"]) cell::addMeter(*d, m.get<std::string>().c_str(), cell::level);
    return d;
}

}  // namespace

/// @brief The address checker keeps freed memory back, 256 MB of it by default: in each of the processes that sweep, too much.
extern "C" const char* __asan_default_options();
extern "C" const char* __asan_default_options() { return "quarantine_size_mb=16"; }

int main(int, char** argv)
{
    // the sections, read back from the cell's program file
    cellui::Sections sd;
    std::string error;
    CHECK(cellui::readSections("./stardust_lpd_test", sd, error));
    CHECK(sd.json.find("\"ctrlr6\"") != std::string::npos);
    CHECK(sd.lua.find("function onDraw") != std::string::npos);
    cellui::Sections none;
    CHECK(cellui::readSections(argv[0], none, error) && none.json.empty() && none.lua.empty());   // a program without
    CHECK(!cellui::readSections("test_cellui.cpp", none, error) && error.find("ELF") != std::string::npos);

    // STARDUST: the JSON's page, and the Lua's mechanics
    {
        FakeHost host;
        const cell::Descriptor d = stardustLike();
        CellUi ui(d, sd, host, "stardust_lpd");
        CHECK(ui.error().empty());
        if (!ui.error().empty()) std::printf("  %s\n", ui.error().c_str());
        CHECK(ui.fromJson() && ui.hasLua() && !ui.luaPanel());
        CHECK(ui.pages().size() == 1 && ui.pages()[0].panels.size() == 6);
        CHECK(ui.widgetOf(ui.find("bass.phase"), "knob") == cell::knob);   // the panel's choice over the cell's radio
        CHECK(ui.widgetOf(ui.find("bass.phase"), "") == cell::radio);
        const int thresh = ui.find("mb.thresh");
        host.values[thresh] = 1.0f;
        ui.changed(thresh);
        ui.tick();
        CHECK(ui.dimmed("mb.ratio") && ui.dimmed("mb.release") && !ui.dimmed("wb.ratio"));
        host.values[thresh] = 0.5f;
        ui.changed(thresh);
        ui.tick();
        CHECK(!ui.dimmed("mb.ratio"));
        // LEVELS: the two meter pairs uncaptioned (a caption under each pair), the reduction's
        // well, one bar (gr.3 6 dB down) and a name per band
        host.meters[ui.findMeter("gr.3")] = 0.5f;
        const std::vector<CellUi::Command> cmds = ui.draw("levels", 200.0f, 110.0f, {});
        int meters = 0, bars = 0, wells = 0;
        bool captions = false;
        for (const CellUi::Command& c : cmds) {
            if (c.kind == CellUi::Command::Kind::meter) {
                ++meters;
                CHECK(c.text.empty());
            }
            if (c.kind == CellUi::Command::Kind::text && c.text == "OUT") captions = true;
            if (c.kind == CellUi::Command::Kind::rect && c.colour.theme == CellUi::Colour::well) ++wells;
            if (c.kind == CellUi::Command::Kind::rect && c.colour.theme == CellUi::Colour::literal) {
                ++bars;
                CHECK(std::fabs(c.h - 96.0f * (-20.0f * std::log10(0.5f)) / 24.0f) < 0.1f);
            }
        }
        CHECK(meters == 4 && captions && wells == 1 && bars == 1);
        // a label with no override is the fallback, kept (not a reference to a temporary)
        const std::string fallback = ui.label("bass.q", std::string("Q") + "!");
        CHECK(fallback == "Q!");
        CHECK(ui.draw("other", 10, 10, {}).empty());
        CHECK(ui.error().empty());
    }

    // neither section: the panel the core makes, a box per group by widget type, and the meters
    {
        const auto dRoom = std::make_unique<cell::Descriptor>(); cell::Descriptor& d = *dRoom;
        std::snprintf(d.name, sizeof d.name, "plain");
        cell::addParam(d, "drive", "DRIVE", "TONE", 0, 10, 2);
        cell::addParam(d, "mix", "MIX", "TONE", 0, 1, 1, cell::slider);
        cell::addOption(d, "mode", "MODE", "MODE", {"A", "B", "C"}, 1);
        cell::addOption(d, "bank", "BANK", "MODE", {"1", "2", "3", "4"}, 0, cell::radio);
        cell::addOption(d, "hold", "HOLD", "MODE", {}, 0, cell::button);
        cell::addOption(d, "range", "RANGE", "MODE", {"LO", "MID", "HI"}, 0, cell::toggle);
        cell::addOption(d, "odd", "ODD", "MODE", {"X"}, 0, cell::knob);   // an option asking to be turned: a list
        cell::addMeter(d, "out", cell::level);
        FakeHost host;
        CellUi ui(d, {}, host, "plain");
        CHECK(!ui.fromJson() && !ui.hasLua() && ui.error().empty());
        const auto& page = ui.pages().at(0);
        CHECK(page.panels.size() == 3 && page.panels[0].title == "TONE" && page.panels[1].title == "MODE" && page.panels[2].title == "METERS");
        CHECK(page.panels[1].groups[0].controls.size() == 5);
        const int want[] = {cell::knob, cell::slider, cell::list, cell::radio, cell::button, cell::toggle, cell::list};
        for (int i = 0; i < 7; ++i) CHECK(ui.widgetOf(i, "") == want[i]);
        CHECK(d.params[4].options == 2 && std::strcmp(d.params[4].optionNames[1], "ON") == 0);   // a button with no names: OFF, ON
    }

    // Lua alone: it draws the whole panel, reaches the values and the slot, and a failing hook stops
    {
        const auto dRoom = std::make_unique<cell::Descriptor>(); cell::Descriptor& d = *dRoom;
        std::snprintf(d.name, sizeof d.name, "luaonly");
        cell::addParam(d, "gain", "GAIN", "", 0, 1, 0.5f);
        cellui::Sections s;
        s.lua = R"(
            local taps = 0
            function onLoad() ui.set("loaded", 1) end
            function onDraw(w, h)
              draw.rect(0, 0, w, h, { colour = "#102030", fill = true })
              draw.widget("gain", 10, 10, 80, 80, { widget = "slider", label = "LEVEL" })
              if draw.button("PUSH", 100, 10, 50, 30) then
                taps = taps + 1
                param.set("gain", 0.25)
                core.set("track.1.fx1.send", 0.5)
                core.play(38, 90)
                core.play(400)   -- no such note: nothing
              end
              draw.text(tostring(taps), 0, 0)
            end
            function onTap(id) core.set("track.2.fx1.send", 1) end
            function onTick() if ui.get("spin") == 1 then while true do end end end
        )";
        FakeHost host;
        CellUi ui(d, s, host, "luaonly");
        CHECK(ui.error().empty() && ui.luaPanel() && ui.var("loaded") == 1);
        CellUi::Pointer p;
        auto cmds = ui.draw("", 200, 100, p);
        CHECK(cmds.size() == 4 && cmds[0].colour.theme == CellUi::Colour::literal && cmds[0].colour.rgba == 0x102030FF);
        CHECK(cmds[1].kind == CellUi::Command::Kind::widget && cmds[1].widget == cell::slider && cmds[1].text == "LEVEL");
        CHECK(host.sets == 0 && cmds[3].text == "0" && host.played.empty());
        p.inside = p.down = p.pressed = true;
        p.x = 120, p.y = 20;   // on PUSH
        cmds = ui.draw("", 200, 100, p);
        CHECK(host.sets == 1 && host.values[0] == 0.25f && host.core["track.1.fx1.send"] == 0.5f && cmds[3].text == "1");
        CHECK((host.played == std::vector<int>{38, 90}));
        // another slot's value is out of reach: the hook fails, and is not called again
        ui.tap("x");
        CHECK(ui.error().find("not this slot's") != std::string::npos);
        // a script that runs away is stopped
        ui.setVar("spin", 1);
        ui.tick();
        ui.tick();
        CHECK(ui.draw("", 200, 100, {}).size() == 4);   // the rest still runs
    }
    // draw.keep: what a function draws is drawn again without calling it, while the key and the size are the same
    {
        const auto dRoom = std::make_unique<cell::Descriptor>(); cell::Descriptor& d = *dRoom;
        cell::addParam(d, "gain", "GAIN", "", 0, 1, 0.5f);
        cellui::Sections s;
        s.lua = R"(
            local calls = 0
            local function still() calls = calls + 1 draw.rect(1, 2, 3, 4, { colour = "#102030", fill = true }) draw.text("K", 5, 6) end
            function onDraw(w, h)
              draw.keep("a" .. param.get("gain"), still)
              draw.text(tostring(calls), 0, 0)
              if w == 77 then draw.keep("many", function() for i = 1, 9000 do draw.rect(0, 0, 1, 1) end end) draw.keep("many", still) end
            end
        )";
        FakeHost host;
        CellUi ui(d, s, host, "keep");
        const auto calls = [&](float w) { const auto c = ui.draw("", w, 100, {}); return c.size() == 3 && c[0].h == 4.0f && c[1].text == "K" ? c[2].text : std::string("?"); };
        CHECK(calls(200) == "1" && calls(200) == "1");
        host.values[0] = 0.75f;
        CHECK(calls(200) == "2" && calls(200) == "2");
        host.values[0] = 0.0f;
        for (const auto& [w, want] : std::vector<std::pair<float, std::string>>{{200, "2"}, {300, "3"}, {200, "3"}}) {   // the first key again: known; another size: not
            const std::string got = calls(w);
            if (got != want) std::printf("  keep at %g: %s, not %s (%s)\n", static_cast<double>(w), got.c_str(), want.c_str(), ui.error().c_str());
            CHECK(got == want);
        }
        std::vector<CellUi::Command> list;
        for (int i = 0; i < 2; ++i) {   // kept as one thing, with what is in it
            ui.draw("", 200, 100, {}, list);
            CHECK(list.size() == 2 && list[0].kept && list[0].kept->list.size() == 2 && list[1].text == "3");
        }
        ui.draw("", 77, 100, {});   // more than a canvas may draw, the second time from what was kept
        CHECK(ui.error().find("too much drawn") != std::string::npos);
    }
    {
        const auto dRoom = std::make_unique<cell::Descriptor>(); cell::Descriptor& d = *dRoom;
        cell::addParam(d, "gain", "GAIN", "", 0, 1, 0.5f);
        cellui::Sections s;
        s.lua = "function onTick() while true do end end";
        FakeHost host;
        CellUi ui(d, s, host, "spin");
        ui.tick();
        CHECK(ui.error().find("too long") != std::string::npos);
        ui.tick();   // not again (it would take as long)
    }

    // a JSON that names what the cell has not: the made panel, and why
    {
        const auto dRoom = std::make_unique<cell::Descriptor>(); cell::Descriptor& d = *dRoom;
        cell::addParam(d, "gain", "GAIN", "G", 0, 1, 0.5f);
        cellui::Sections s;
        s.json = R"({"format": "ctrlr6", "ui": {"pages": [{"name": "P", "panels": [{"title": "T", "groups": [{"controls": [{"param": "nope"}]}]}]}]}})";
        FakeHost host;
        CellUi ui(d, s, host, "bad");
        CHECK(!ui.fromJson() && ui.error().find("nope") != std::string::npos && ui.pages().at(0).panels.size() == 1);
        s.json = R"J({"format": "ctrlr6", "hooks": {"onLoad": "x()"}, "ui": {"pages": []}})J";
        CellUi ui2(d, s, host, "hooks");
        CHECK(!ui2.fromJson() && ui2.error().find("hooks") != std::string::npos);
    }


    // ALIENATOR and T-RESONATOR, on the rack kit at its own size (a unit a pixel): the bits' lamps, the choices and
    // the switches of their strips and full views go to their values
    {
        cellui::Sections al;
        CHECK(cellui::readSections("./alienator_test", al, error));
        FakeHost host;
        for (int i = 0; i < 15; ++i) host.values[i] = 0.0f;
        host.values[3] = 8.0f;   // 8 BITS
        const cell::Descriptor d = alienatorLike();
        CellUi ui(d, al, host, "alienator");
        CHECK(ui.error().empty() && ui.luaPanel() && ui.hasRack());
        tapUnits(ui, "", 57.0f, 200.0f);   // the lamp of bit 11, the first: BITS down to 1
        CHECK(host.values[3] == 1.0f);
        tapUnits(ui, "rack", 328.0f, 198.0f);   // RHYTHM
        CHECK(host.values[9] == 1.0f);
        tapUnits(ui, "rack", 1360.0f, 180.0f);   // FILTER: POST
        CHECK(host.values[6] == 1.0f);
        tapUnits(ui, "rack", 200.0f, 198.0f);   // MODE, a step on
        CHECK(host.values[2] == 1.0f);
        tapUnits(ui, "", 57.0f, 200.0f);   // in BINARY a lamp takes its bit out
        CHECK(host.values[3] == 1.0f);
        host.values[11] = 0.5f;   // the LFO on, on each target and shape
        for (int t = 0; t < 4; ++t)
            for (int sh = 0; sh < 5; ++sh) {
                host.values[12] = static_cast<float>(t);
                host.values[13] = static_cast<float>(sh);
                ui.draw("", 1440.0f, 400.0f, {});
            }
        CHECK(ui.error().empty());
        if (!ui.error().empty()) std::printf("  %s\n", ui.error().c_str());
    }
    {
        cellui::Sections tr;
        CHECK(cellui::readSections("./tresonator_test", tr, error));
        FakeHost host;
        const cell::Descriptor d = tresonatorLike();
        for (int i = 0; i < 24; ++i) host.values[i] = 0.0f;
        CellUi ui(d, tr, host, "tresonator");
        CHECK(ui.error().empty() && ui.luaPanel() && ui.hasRack());
        tapUnits(ui, "", 878.0f, 388.0f);   // the last program
        CHECK(host.values[13] == 7.0f);
        tapUnits(ui, "", 593.0f, 344.0f);   // the first
        CHECK(host.values[13] == 0.0f);
        tapUnits(ui, "", 1549.0f, 66.0f);   // ON
        CHECK(host.values[20] == 1.0f);
        tapUnits(ui, "rack", 334.0f, 198.0f);   // and off, on the strip
        CHECK(host.values[20] == 0.0f);
        for (int program = 0; program < 8; ++program) {
            host.values[13] = static_cast<float>(program);
            for (int i = 0; i < 13; ++i) host.values[i] = program & 1 ? -1.0f : 1.0f;
            ui.draw("", 700.0f, 260.0f, {});
        }
        ui.draw("", 60.0f, 20.0f, {});
        CHECK(ui.error().empty());
        if (!ui.error().empty()) std::printf("  %s\n", ui.error().c_str());
    }

    // GLITCH: steps painted with a finger, a new block each stroke; the pads choose and play; the bars
    {
        cellui::Sections gl;
        CHECK(cellui::readSections("./glitch_test", gl, error));
        CHECK(gl.json.empty() && gl.lua.find("function onDraw") != std::string::npos);
        FakeHost host;
        const auto dRoom = std::make_unique<cell::Descriptor>(); cell::Descriptor& d = *dRoom;
        std::snprintf(d.name, sizeof d.name, "glitch");
        d.instances = 1;
        const auto real = [&](const std::string& id, float min, float max, float def) { cell::addParam(d, id.c_str(), id.c_str(), "X", min, max, def); };
        cell::addOption(d, "run", "SEQ", "SEQ", {}, 1, cell::toggle);
        cell::addOption(d, "pattern", "PATTERN", "SEQ", {"A", "B", "C", "D"}, 0, cell::radio);
        real("length", 1, 32, 32);
        cell::addOption(d, "step", "STEP", "SEQ", {"1/32", "1/16", "1/8T", "1/8"}, 1, cell::combo);
        for (const char* id : {"amount", "seed", "smooth", "shape", "mix", "level", "hold", "stop", "spin", "freq", "sweep", "pitch", "decay", "reach", "speed", "rate", "bits", "width",
                               "feedback", "stretch", "grain", "drive", "tone", "clock", "depth", "regen", "coil", "tail", "splash", "drop", "glide"})
            real(id, id == std::string("hold") ? 0.0f : -1.0f, id == std::string("hold") ? 13.0f : 1.0f, 0.5f);
        for (const char* id : {"repeat", "slice", "back", "mode", "gate", "time", "model"}) cell::addOption(d, id, id, "X", {"4", "2", "1", "1/2", "1/3", "1/4", "1/6", "1/8"}, 2, cell::combo);
        for (const char* p : {"a", "b", "c", "d"})
            for (int i = 1; i <= 8; ++i) real(std::string(p) + "." + std::to_string(i), 0, 809999, 0);
        for (const char* m : {"effect", "step", "in", "out"}) cell::addMeter(d, m, cell::level);
        CellUi ui(d, gl, host, "glitch");
        CHECK(ui.error().empty() && ui.luaPanel());
        const auto set = [&](const char* id, float v) { host.values[ui.find(id)] = v; };
        const auto get = [&](const std::string& id) { return host.values[ui.find(id)]; };
        set("run", 1), set("length", 32), set("pattern", 0), set("hold", 0);
        constexpr float w = 1600.0f, h = 680.0f;
        const auto finger = [&](float x, float y, bool pressed) {
            CellUi::Pointer p;
            p.inside = p.down = true, p.pressed = pressed, p.x = x, p.y = y;
            return ui.draw("", w, h, p);
        };
        const auto lift = [&] { return ui.draw("", w, h, {}); };
        const auto cmds = lift();
        CHECK(ui.error().empty());
        if (!ui.error().empty()) std::printf("  %s\n", ui.error().c_str());
        CHECK(cmds.size() > 200 && cmds.size() < 2500);
        int bitmaps = 0, glows = 0;
        for (const CellUi::Command& c : cmds) bitmaps += c.kind == CellUi::Command::Kind::pixels && !c.text.empty() && c.size >= 1.0f, glows += c.glow > 0.0f;
        CHECK(bitmaps > 40 && glows > 5);
        // a stroke over steps 1 to 3 of the first row with RETRIG, the one chosen at first
        const float g = h * 0.014f, seqY = g + h * 0.105f + g * 1.5f, cell = (w - 2 * g) / 16.0f;
        finger(g + cell * 1.5f, seqY + 20, true);
        finger(g + cell * 2.5f, seqY + 20, false);
        finger(g + cell * 3.5f, seqY + 20, false);
        lift();
        CHECK(get("a.1") == 30.0f * (18 + 30 * (3 + 30 * 3)));
        // another stroke beside it is another block; a tap on the same effect takes the step out
        finger(g + cell * 4.5f, seqY + 20, true);
        lift();
        CHECK(get("a.2") == 18.0f);
        finger(g + cell * 2.5f, seqY + 20, true);
        lift();
        CHECK(get("a.1") == 30.0f * (18 + 30 * (0 + 30 * 18)));
        // a pad: above it chooses, below it plays while it is held
        const float padY = seqY + h * 0.275f + g * 1.5f, pad = (w - g) / 15.0f;
        finger(g + pad * 6.5f, padY + 10, true);
        CHECK(get("hold") == 0.0f);
        lift();
        finger(g + cell * 8.5f, seqY + 20, true);
        lift();
        CHECK(get("a.3") == 7.0f + 15);
        finger(g + pad * 0.5f, padY + h * 0.225f - 10, true);
        CHECK(get("hold") == 1.0f);
        finger(g + pad * 1.5f, padY + h * 0.225f - 10, false);   // slid to the next
        CHECK(get("hold") == 2.0f);
        lift();
        CHECK(get("hold") == 0.0f);
        // the tools: copied to B, shifted there, cleared
        const auto tool = [&](float share) { finger(w * share, g + 20, true), lift(); };
        const float first = get("a.1"), second = get("a.2");
        tool(0.839f);
        CHECK(get("pattern") == 1.0f && get("b.1") == first && get("b.2") == second && get("b.3") == 22.0f);
        tool(0.649f);   // a step later: the block at 8 is at 9 now
        CHECK(get("b.3") == 22.0f * 30 && get("a.3") == 22.0f);
        tool(0.946f);
        for (int i = 1; i <= 8; ++i) CHECK(get("b." + std::to_string(i)) == 0.0f);
        CHECK(get("a.1") == first);
        // every effect's bars, at the smallest and with any meters
        for (int k = 0; k < 11; ++k) {
            finger(g + pad * (static_cast<float>(k) + 0.5f), padY + 10, true);
            lift();
            for (int f = 0; f < 4; ++f) finger(g + 30 + static_cast<float>(f) * 60, h - 40 - static_cast<float>(k % 3) * 60, f == 0);
            lift();
            host.meters[0] = static_cast<float>(k % 10), host.meters[1] = static_cast<float>(k * 3);
            lift();
        }
        ui.draw("", 700.0f, 300.0f, {});
        ui.draw("", 60.0f, 20.0f, {});
        CHECK(ui.error().empty());
        if (!ui.error().empty()) std::printf("  %s\n", ui.error().c_str());
    }

    // TUNER: what it hears as a note, whole or in pieces; the strings found and kept; the tunings
    {
        cellui::Sections tu;
        CHECK(cellui::readSections("./tuner_test", tu, error));
        CHECK(tu.json.empty() && tu.lua.find("function onDraw") != std::string::npos);
        FakeHost host;
        const auto dRoom = std::make_unique<cell::Descriptor>(); cell::Descriptor& d = *dRoom;
        std::snprintf(d.name, sizeof d.name, "tuner");
        d.instances = 1;
        cell::addParam(d, "tuning", "TUNING", "TUNER", 0, 12, 1);
        cell::addOption(d, "string", "STRING", "TUNER", {"AUTO", "1", "2", "3", "4", "5", "6", "7"}, 0);
        cell::addParam(d, "a4", "A4", "TUNER", 415, 466, 440);
        cell::addOption(d, "mute", "MUTE", "TUNER", {}, 0, cell::toggle);
        for (const char* m : {"freq", "clarity", "in"}) cell::addMeter(d, m, cell::level);
        enum { tuning, string, a4, mute };
        host.values = {{tuning, 1.0f}, {string, 0.0f}, {a4, 440.0f}, {mute, 0.0f}};
        host.meters = {{0, 0.0f}, {1, 0.0f}, {2, 0.0f}};
        CellUi ui(d, tu, host, "tuner");
        CHECK(ui.error().empty() && ui.luaPanel());
        constexpr float w = 1600.0f, h = 480.0f;
        // in tune once the needle has arrived: the note's fifteen slices glow
        const auto good = [&](float hz) {
            host.meters[0] = hz;
            for (int i = 0; i < 40; ++i) ui.draw("", w, h, {});
            int n = 0;
            for (const CellUi::Command& c : ui.draw("", w, h, {})) n += c.kind == CellUi::Command::Kind::pixels && c.glow > 0.0f;
            return n >= 15;
        };
        CHECK(!good(0.0f));
        CHECK(good(82.41f) && !good(80.0f) && good(110.0f));     // the E, a flat one, the A found by itself
        CHECK(!good(103.83f));                                   // a G sharp is no string here
        host.values[tuning] = 0.0f;
        CHECK(good(103.83f));                                    // ... but a note in CHROMATIC
        host.values[tuning] = 11.0f;
        CHECK(!good(30.87f));                                    // a low B: not on a bass's four strings, but on five
        host.values[tuning] = 12.0f;
        CHECK(good(30.87f));
        host.values[tuning] = 1.0f, host.values[a4] = 432.0f;
        CHECK(good(108.0f) && !good(110.0f));
        host.values[a4] = 440.0f;
        const auto tap = [&](float x, float y) {
            CellUi::Pointer p;
            p.inside = p.down = p.pressed = true, p.x = x, p.y = y;
            ui.draw("", w, h, p);
            ui.draw("", w, h, {});
        };
        const float pad = w / 7.0f, foot = h - 20.0f;
        tap(pad * 1.5f, foot);                                   // the thickest is string 6: only that one now
        CHECK(host.values[string] == 6.0f && !good(110.0f) && good(82.41f));
        tap(pad * 1.5f, foot);                                   // again: let go
        CHECK(host.values[string] == 0.0f);
        tap(pad * 6.5f, foot);
        CHECK(host.values[string] == 1.0f);
        tap(pad * 0.5f, foot);                                   // AUTO
        CHECK(host.values[string] == 0.0f);
        tap(w * 0.96f, 20.0f);
        CHECK(host.values[mute] == 1.0f);
        for (int t = 0; t <= 12; ++t)                            // every tuning, also with a string it has not, at any size
            for (float hz : {0.0f, 27.0f, 82.0f, 1400.0f}) {
                host.values[tuning] = static_cast<float>(t), host.values[string] = 7.0f, host.meters[0] = hz;
                CHECK(ui.draw("", w, h, {}).size() < 1500);
                ui.draw("", 700.0f, 300.0f, {});
                ui.draw("", 60.0f, 20.0f, {});
            }
        CHECK(ui.error().empty());
        if (!ui.error().empty()) std::printf("  %s\n", ui.error().c_str());
    }

    // OPENRIG: the arrows go through a box's presets, its switch, and the choice's keys
    {
        cellui::Sections orig;
        CHECK(cellui::readSections("./openrig_test", orig, error));
        CHECK(orig.json.empty() && orig.lua.find("function onDraw") != std::string::npos);
        FakeHost host;
        const auto dRoom = std::make_unique<cell::Descriptor>(); cell::Descriptor& d = *dRoom;
        std::snprintf(d.name, sizeof d.name, "openrig");
        d.instances = 1;
        const auto real = [&](const char* id, float min, float max, float def) { cell::addParam(d, id, id, "X", min, max, def); };
        for (const char* id : {"green.drive", "green.tone", "green.tight", "drive.drive", "drive.tone", "black.dist", "black.tone", "mix"}) real(id, 0, 100, 50);
        for (const char* id : {"green.level", "drive.bass", "drive.level", "black.level", "input"}) real(id, -24, 24, 0);
        for (const char* id : {"green.on", "drive.on", "black.on"}) cell::addOption(d, id, id, "X", {}, 0, cell::toggle);
        for (const char* id : {"green.voicing", "drive.mode", "black.diodes"}) cell::addOption(d, id, id, "X", {"A", "B", "C", "D"}, 0, cell::radio);
        for (const char* m : {"in", "out"}) cell::addMeter(d, m, cell::level);
        CellUi ui(d, orig, host, "openrig");
        CHECK(ui.error().empty() && ui.luaPanel());
        const auto get = [&](const char* id) { return host.values[ui.find(id)]; };
        for (const char* id : {"green.on", "drive.on", "black.on", "green.voicing", "drive.mode", "black.diodes", "green.level", "green.tight"}) host.values[ui.find(id)] = 0;
        host.values[ui.find("green.drive")] = host.values[ui.find("green.tone")] = 50;
        constexpr float w = 1734.0f, h = 762.0f;   // the panel's own units, so a place in it is a place here
        const auto tap = [&](float x, float y) {
            CellUi::Pointer p;
            p.inside = p.down = p.pressed = true, p.x = x, p.y = y;
            ui.draw("", w, h, p);
            return ui.draw("", w, h, {});
        };
        const auto first = ui.draw("", w, h, {});
        if (!ui.error().empty()) std::printf("  %s\n", ui.error().c_str());
        CHECK(ui.error().empty() && first.size() > 200 && first.size() < 3500);
        CHECK(get("green.drive") == 50.0f);   // CLASSIC GREEN, the third of its presets
        constexpr float left = 60.0f, right = 470.0f, bar = 60.0f, next = 508.0f;
        tap(right, bar);   // LEAD HUMP
        CHECK(get("green.drive") == 80.0f && get("green.tone") == 60.0f);
        tap(left, bar), tap(left, bar);   // back past CLASSIC GREEN to TIGHT BOOST
        CHECK(get("green.level") == 9.0f && std::fabs(get("green.tight") - 79.16f) < 0.02f);
        const float sx = 16.0f + 496.0f - 86.0f, sy = 14.0f + 734.0f - 76.0f;
        tap(sx + next, sy);
        CHECK(get("drive.on") == 1.0f && get("green.on") == 0.0f && get("black.on") == 0.0f);
        tap(sx + next, sy);
        CHECK(get("drive.on") == 0.0f);
        tap(16.0f + 2 * next + 248.0f, 14.0f + 482.0f + 27.0f);
        CHECK(get("black.diodes") == 1.0f);
        // the strip has a footswitch each as well
        CHECK(ui.hasRack());
        CellUi::Pointer p;
        p.inside = p.down = p.pressed = true, p.x = 244.0f + 426.0f + 64.0f, p.y = 154.0f;
        ui.draw("rack", 1734.0f, 250.0f, p);
        CHECK(get("drive.on") == 1.0f && ui.error().empty());
    }

    // SHER: a second file of Lua in front, the presets' arrows and list,
    // the switches and HIT
    {
        cellui::Sections sh;
        CHECK(cellui::readSections("./sher_test", sh, error));
        CHECK(sh.json.empty() && sh.lua.find("local presets = {") < sh.lua.find("function onDraw"));
        FakeHost host;
        const auto dRoom = std::make_unique<cell::Descriptor>(); cell::Descriptor& d = *dRoom;
        std::snprintf(d.name, sizeof d.name, "sher");
        d.instances = 1;
        const auto real = [&](const char* id, float min, float max, float def) { cell::addParam(d, id, id, "X", min, max, def); };
        for (const char* id : {"input", "f1_lbh", "f1_corr", "f2_lbh", "f2_corr", "par_ser", "byp_eff", "fm", "am", "lfo_speed", "lfo_depth", "adsr_a", "adsr_d", "adsr_s", "adsr_r", "ar_a",
                               "ar_r", "fol_a", "fol_sens", "fol_r", "noise", "hum", "fm_bleed", "lfo_bleed"})
            real(id, id[0] == 'l' ? -10.0f : 0.0f, 10.0f, 5.0f);
        for (const char* id : {"f1_freq", "f1_reso", "f2_freq", "f2_reso"}) real(id, 1, 10, 5);
        for (const char* id : {"f1_env", "f2_env", "fol_focus", "a2dep", "asym", "out1_main"}) real(id, -1, 1, 0);
        for (const char* id : {"trig", "a2spd", "fm_sc", "am_sc", "eq_low", "eq_mid", "eq_hi", "trim", "wet", "output", "width", "ceiling"}) real(id, -90, 24, 0);
        real("eq_lof", 20, 1000, 250), real("eq_hif", 1000, 16000, 2500), real("harm", 0, 11, 0);
        for (const char* id : {"hi_eq", "sens_lim", "transpose", "track", "fm_src_sh", "fm_src", "outputs", "quality"}) cell::addOption(d, id, id, "X", {"A", "B", "C"}, 1, cell::combo);
        for (const char* id : {"mod_src", "ar_trig", "trig_src", "fol_src", "am_src", "curve", "source"}) cell::addOption(d, id, id, "X", {"A", "B"}, 0, cell::combo);
        for (const char* id : {"character", "safety"}) cell::addOption(d, id, id, "X", {"A", "B", "C", "D"}, 0, cell::combo);
        for (const char* id : {"ar_on", "lfo_sync", "pre_eq", "audio_adsr", "audio_ar", "adsr_fast", "ar_fast", "power", "gate"}) cell::addOption(d, id, id, "X", {}, 0, cell::toggle);
        for (const char* m : {"in", "out", "hertz", "adsr", "ar", "lfo", "gate"}) cell::addMeter(d, m, cell::level);
        CellUi ui(d, sh, host, "sher");
        CHECK(ui.error().empty() && ui.luaPanel());
        for (std::uint32_t i = 0; i < d.paramCount; ++i) host.values[static_cast<int>(i)] = d.params[i].def;
        const auto get = [&](const char* id) { return host.values[ui.find(id)]; };
        constexpr float w = 1660.0f, h = 740.0f;
        const auto press = [&](float x, float y) {
            CellUi::Pointer p;
            p.inside = p.down = p.pressed = true, p.x = x, p.y = y;
            return ui.draw("", w, h, p);
        };
        const auto lift = [&] { return ui.draw("", w, h, {}); };
        const auto shows = [](const std::vector<CellUi::Command>& cmds, const char* text) {
            for (const CellUi::Command& c : cmds)
                if (c.kind == CellUi::Command::Kind::text && c.text == text) return true;
            return false;
        };
        const auto first = lift();
        if (!ui.error().empty()) std::printf("  %s\n", ui.error().c_str());
        CHECK(ui.error().empty() && ui.hasRack() && first.size() > 400 && first.size() < 3500);
        press(700, 28);   // > : the second preset
        CHECK(get("input") == 8.5f && get("harm") == 6.0f && get("ar_on") == 0.0f);
        lift(), press(480, 28);   // the list, then its 14th
        const auto listed = lift();
        CHECK(shows(listed, "MAX VAR 01") && shows(listed, "SHERMAN CLASSIC") && shows(listed, "SQUELCH BASS"));
        press(12 + 1636.0f / 8 * 1.5f, 64 + 56 * 1.5f);
        CHECK(get("input") != 8.5f && !shows(lift(), "MAX VAR 01"));
        press(268, 104), lift();   // HI BOOST, and back to the middle
        CHECK(get("hi_eq") == 0.0f);
        press(268, 104), lift();
        CHECK(get("hi_eq") == 1.0f);
        press(268, 132), lift();
        CHECK(get("hi_eq") == 2.0f);
        press(160, 550);   // HIT as long as it is held
        CHECK(get("gate") == 1.0f);
        lift();
        CHECK(get("gate") == 0.0f);
        host.values[ui.find("f1_reso")] = 9;
        press(616, 384), lift(), press(616, 384), lift();   // two taps: as a fresh one
        CHECK(get("f1_reso") == 5.0f && ui.error().empty());
    }

    std::vector<std::function<void()>> sweeps;   // the panels to tap all over, run together below
    const char* only = std::getenv("TWONK_PANEL");   // TWONK_PANEL=modular, =riot: that one's, quickly

    // The cells with a rack strip, as each describes itself: strip and full view drawn at several sizes, within what
    // a canvas may draw, tapped and dragged all over with every value staying in its range; and every value is
    // somewhere in the full view (the FILTER's with the model it goes with)
    {
        std::vector<const char*> racks = {"bbd", "filter", "spring", "stardust_rack", "tube2k2m", "drive", "openrig", "vacmod", "ps101", "drop", "grains", "eq", "comp", "plate",
                                          "alienator", "tresonator", "glitch", "sher", "tuner", "resonator", "comb", "delay", "riot", "endless", "choruz", "tube2k2drive", "dingdong", "fcomp", "pulteq", "openfilter", "metasonix", "comp3630", "bbe362"};
        if (std::ifstream("./quadraverb_test")) racks.push_back("quadraverb");
        if (std::ifstream("./lex224_test")) racks.push_back("lex224");
        if (only) racks.erase(std::remove_if(racks.begin(), racks.end(), [&](const char* r) { return std::strcmp(r, only) != 0; }), racks.end());
        for (const char* rack : racks)
            sweeps.push_back([&, rack] {
                const std::string program = "./" + std::string(rack) + "_test";
                cellui::Sections s;
                CHECK(cellui::readSections(program, s, error));
                const std::unique_ptr<cell::Descriptor> d = described(program);
                CHECK(d->paramCount > 0);
                FakeHost host;
                for (unsigned i = 0; i < d->paramCount; ++i) host.values[static_cast<int>(i)] = d->params[i].def;
                for (unsigned i = 0; i < d->meterCount; ++i) host.meters[static_cast<int>(i)] = 0.3f;
                host.traceStart = 2.0f;   // DELAY's picture: the seconds it shows
                CellUi ui(*d, s, host, d->name);
                CHECK(ui.error().empty() && ui.luaPanel() && ui.hasRack());
                ui.tick();
                // what a full view shows, over the settings that change what there is to show
                host.read.clear();
                const std::string name = rack;
                const int poli = ui.find("polimode"), model = ui.find(name == "sher" ? "mod_src" : name == "fcomp" ? "mode" : "model");
                const int models = name == "filter" ? 5 : name == "metasonix" ? 4 : name == "sher" ? 2 : name == "fcomp" ? 14 : 1;
                for (int m = 0; m < models; ++m) {
                    if (models > 1) host.values[model] = static_cast<float>(m);
                    if (poli >= 0) host.values[poli] = 2.0f;
                    ui.draw("", 1692, 762, {});
                }
                if (name == "pulteq") {   // M/S, and a tap on SIDE: the other front's knobs
                    const int eq = ui.find("eq");
                    host.values[eq] = 2.0f;
                    CellUi::Pointer p;
                    p.inside = p.down = p.pressed = true, p.x = 221, p.y = 176;
                    ui.draw("", 1692, 762, p), ui.draw("", 1692, 762, {});
                    host.values[eq] = d->params[eq].def;
                }
                if (name == "openfilter") {   // each of its pages, for each band
                    const int band = ui.find("band");
                    for (const float page : {599.0f, 653.0f, 707.0f})
                        for (int b = 1; b <= 16; ++b) {
                            host.values[band] = static_cast<float>(b);
                            CellUi::Pointer p;
                            p.inside = p.down = p.pressed = true, p.x = 60, p.y = page;
                            ui.draw("", 1692, 762, p), ui.draw("", 1692, 762, {});
                        }
                    host.values[band] = 1.0f;
                }
                if (name != "quadraverb" && name != "glitch" && name != "lex224")   // behind QUADRAVERB's and LEX224's keys and GLITCH's pads: their own tests
                    for (unsigned i = 0; i < d->paramCount; ++i)
                        if (!host.read.count(static_cast<int>(i)) && std::string(d->params[i].id) != "strike") std::printf("  %s: %s is not in the full view\n", d->name, d->params[i].id), ++failures;
                for (const char* view : {"rack", ""}) {
                    const int setsBefore = host.sets;
                    int drags = 0;
                    for (const auto& [w, h] : *view ? std::vector<std::pair<float, float>>{{1692, 244}, {1100, 244}, {60, 20}} : std::vector<std::pair<float, float>>{{1692, 762}, {700, 330}}) {
                        const bool main = w > 1600;   // the size it has on the brain: all over; the others here and there
                        for (float y = h * 0.02f; y < h; y += h / (main ? 13.0f : 4.0f))
                            for (float x = w * 0.003f; x < w; x += w / (main ? 31.0f : 9.0f)) {
                                CellUi::Pointer p;
                                p.inside = p.down = p.pressed = true, p.x = x, p.y = y;
                                ui.draw(view, w, h, p);
                                p.pressed = false, p.x = x + w * (++drags % 2 ? 0.03f : -0.03f);
                                ui.draw(view, w, h, p);
                                const std::size_t drew = ui.draw(view, w, h, {}).size();
                                if (drew < 100 || drew > 3500) std::printf("  %s '%s' draws %zu things\n", d->name, view, drew), ++failures;
                            }
                    }
                    if (host.sets <= setsBefore + 20) std::printf("  %s '%s': %d values set\n", d->name, view, host.sets - setsBefore), ++failures;
                }
                for (unsigned i = 0; i < d->paramCount; ++i) {
                    const float v = host.values[static_cast<int>(i)];
                    if (!(v >= d->params[i].min - 1e-4f && v <= d->params[i].max + 1e-4f)) std::printf("  %s %s = %g\n", d->name, d->params[i].id, static_cast<double>(v)), ++failures;
                }
                if (!ui.error().empty()) std::printf("  %s: %s\n", d->name, ui.error().c_str());
                CHECK(ui.error().empty());
            });
    }

    // OPENFILTER's curve under a finger: a tap makes a band there, a drag moves it, a second finger makes it narrower or
    // wider, two quick taps take it away; at the left end it is a cut
    if (!only || std::strcmp(only, "openfilter") == 0) {
        cellui::Sections s;
        CHECK(cellui::readSections("./openfilter_test", s, error));
        const std::unique_ptr<cell::Descriptor> d = described("./openfilter_test");
        FakeHost host;
        for (unsigned i = 0; i < d->paramCount; ++i) host.values[static_cast<int>(i)] = d->params[i].def;
        CellUi ui(*d, s, host, d->name);
        ui.tick();
        const auto value = [&](const char* id) { return host.values[ui.find(id)]; };
        CellUi::Pointer p;
        const auto draw = [&](int frames) { for (int i = 0; i < frames; ++i) ui.draw("", 1734, 762, p), p.pressed = false; };
        const auto down = [&](float x, float y) { p = {}, p.inside = p.down = p.pressed = true, p.x = x, p.y = y, draw(2); };
        const auto up = [&](int frames) { p = {}, draw(frames); };
        down(867, 226), up(40);   // the middle, 80 units of 16 to a dB up
        CHECK(value("b1.on") == 1.0f && std::fabs(value("b1.freq") - 0.5f) < 1e-3f && std::fabs(value("b1.gain") - 5.0f) < 1e-3f);
        down(867, 226), p.x = 1035.6f, p.y = 306, draw(2);
        CHECK(value("b2.on") == 0.0f && std::fabs(value("b1.freq") - 0.6f) < 1e-3f && std::fabs(value("b1.gain")) < 1e-3f);
        const float before = value("b1.q");
        p.others = {{1235.6f, 306.0f, 2, true}}, draw(1), p.others = {{1435.6f, 306.0f, 2, false}}, draw(1);
        CHECK(value("b1.q") < before - 0.1f && std::fabs(value("b1.freq") - 0.6f) < 1e-3f);
        p.others.clear(), draw(3);
        CHECK(std::fabs(value("b1.freq") - 0.6f) < 1e-3f);
        // while the first finger is elsewhere, the second has the band
        up(40), down(2, 2), p.others = {{1035.6f, 306.0f, 3, true}}, draw(1), p.others = {{867.0f, 306.0f, 3, false}}, draw(2);
        CHECK(std::fabs(value("b1.freq") - 0.5f) < 1e-3f && value("b2.on") == 0.0f);
        p.others = {{1035.6f, 306.0f, 3, false}}, draw(2);
        CHECK(std::fabs(value("b1.freq") - 0.6f) < 1e-3f && std::fabs(value("b1.gain")) < 1e-3f);
        up(40), down(40, 200), up(40);
        CHECK(value("b2.on") == 1.0f && value("b2.shape") == 3.0f && value("b2.gain") == 0.0f && value("band") == 2.0f);
        down(1035.6f, 306), up(3);
        CHECK(value("b1.on") == 1.0f && value("band") == 1.0f);
        down(1035.6f, 306), up(3);
        CHECK(value("b1.on") == 0.0f && value("b1.q") == d->params[ui.find("b1.q")].def && value("b2.on") == 1.0f && ui.error().empty());
    }

    // MACHINA: the kit's name opens the list of kits; each of them sets a drum on all sixteen tracks, within its values, and
    // no two are the same
    {
        cellui::Sections s;
        CHECK(cellui::readSections("./machina_test", s, error));
        const std::unique_ptr<cell::Descriptor> d = described("./machina_test");
        FakeHost host;
        for (unsigned i = 0; i < d->paramCount; ++i) host.values[static_cast<int>(i)] = d->params[i].def;
        CellUi ui(*d, s, host, d->name);
        ui.tick();
        const auto tap = [&](float x, float y) {
            CellUi::Pointer p;
            p.inside = p.down = p.pressed = true, p.x = x, p.y = y;
            ui.draw("", 1100, 440, p), ui.draw("", 1100, 440, {});
        };
        const std::map<int, float> first = host.values;
        std::set<std::vector<float>> seen;
        tap(300, 26);
        for (int k = 0; k < 16; ++k) {
            tap(414 + (static_cast<float>(k % 4) + 0.4f) * 168.5f, 52 + (static_cast<float>(k / 4) + 0.5f) * 94.5f);
            std::vector<float> all;
            bool right = true;
            for (unsigned i = 0; i < d->paramCount; ++i) {
                const float v = host.values[static_cast<int>(i)];
                all.push_back(v);
                right = right && v >= d->params[i].min && v <= d->params[i].max;
                if (std::string(d->params[i].id).find(".model") != std::string::npos) right = right && v >= 1.0f;
            }
            if (!right || !ui.error().empty()) std::printf("  kit %d: %s\n", k + 1, ui.error().c_str());
            CHECK(right && ui.error().empty());
            CHECK(seen.insert(all).second);
        }
        tap(210, 26), tap(395, 26);   // < and >
        CHECK(seen.count([&] { std::vector<float> all; for (const auto& [i, v] : host.values) all.push_back(v); return all; }()) == 1);
        CHECK(first.size() == d->paramCount && ui.error().empty());
    }
    // FCOMP: a tap on a model brings it with its own start, a step is a button, two quick taps give the model's start back
    {
        cellui::Sections s;
        CHECK(cellui::readSections("./fcomp_test", s, error));
        const std::unique_ptr<cell::Descriptor> d = described("./fcomp_test");
        FakeHost host;
        for (unsigned i = 0; i < d->paramCount; ++i) host.values[static_cast<int>(i)] = d->params[i].def;
        CellUi ui(*d, s, host, d->name);
        ui.tick();
        const float k = 1692.0f / 1734.0f, top = (762.0f - 762.0f * k) / 2.0f;   // the view's own units on the canvas
        const auto at = [&](float x, float y, bool down) { CellUi::Pointer p; p.inside = true, p.down = down, p.pressed = down, p.x = x * k, p.y = top + y * k; ui.draw("", 1692, 762, p); };
        const auto value = [&](const char* id) { return host.values[ui.find(id)]; };
        at(98, 218, true), at(98, 218, false);   // the third of the left column: FET 76
        CHECK(value("mode") == 2.0f && std::fabs(value("atk") - 0.335289f) < 1e-4f);
        at(246, 152, true), at(246, 152, false);   // the first of the right one: BRICKWALL, whose lookahead starts at 5 ms
        CHECK(value("mode") == 7.0f && std::fabs(value("look") - 0.25f) < 1e-4f);
        CHECK(ui.error().empty());
        for (int m = 0; m < 14; ++m) {   // every model's panel draws, both ways
            host.values[ui.find("mode")] = static_cast<float>(m);
            at(-10, -10, false);
            CellUi::Pointer away;
            ui.draw("rack", 1734, 250, away);
            if (!ui.error().empty()) std::printf("model %d: %s\n", m, ui.error().c_str());
            CHECK(ui.error().empty());
        }
    }
    // CHORUZ's patch bay: a cable pulled from PITCH to RATE's jack is in there, one let go beside them is nowhere, a tap on a
    // jack goes on to the next; SET NOTE takes the note it hears
    {
        cellui::Sections s;
        CHECK(cellui::readSections("./choruz_test", s, error));
        const std::unique_ptr<cell::Descriptor> d = described("./choruz_test");
        FakeHost host;
        for (unsigned i = 0; i < d->paramCount; ++i) host.values[static_cast<int>(i)] = d->params[i].def;
        for (unsigned i = 0; i < d->meterCount; ++i) host.meters[static_cast<int>(i)] = std::string(d->meters[i].id) == "note" ? 63.9f : 0.3f;
        CellUi ui(*d, s, host, d->name);
        ui.tick();
        const float k = 1692.0f / 1734.0f, top = (762.0f - 762.0f * k) / 2.0f;   // the view's own units on the canvas
        const auto at = [&](float x, float y, bool down, bool pressed) { CellUi::Pointer p; p.inside = true, p.down = down, p.pressed = pressed, p.x = x * k, p.y = top + y * k; ui.draw("", 1692, 762, p); };
        const auto pull = [&](float x1, float y1, float x2, float y2) { at(x1, y1, true, true), at((x1 + x2) / 2, (y1 + y2) / 2, true, false), at(x2, y2, true, false), at(x2, y2, false, false); };
        const auto value = [&](const char* id) { return host.values[ui.find(id)]; };
        const float x = 24 + 1686 * 0.20f + 22, w = 1686 * 0.36f, y = 136, h = 762 - 34 - 2 * 172 - 154;   // the bay, as the panel lays it out
        const float out = x + 60, in = x + w * 0.44f, dyn = y + h * 0.27f, pitch = y + h * 0.73f;
        const auto row = [&](int i) { return y + h / 4 * (static_cast<float>(i) + 0.5f); };
        pull(out, pitch, in, row(1));
        CHECK(value("to_rate") == 2.0f);
        pull(out, dyn, in, row(3));
        CHECK(value("to_feedback") == 1.0f && value("to_rate") == 2.0f);
        pull(out, dyn, in - 100, row(0));
        CHECK(value("to_mix") == 0.0f);
        for (const float next : {2.0f, 0.0f, 1.0f}) {
            at(in, row(2), true, true), at(in, row(2), false, false);
            CHECK(value("to_depth") == next);
        }
        at(x + w + 60, y + h - 15, true, true), at(x + w + 60, y + h - 15, false, false);
        CHECK(value("centre") == 64.0f);
        CHECK(ui.error().empty());
    }

    // RESONATOR, COMB, PS-101, 3630, BBE 362 and METASONIX (its tabs tapped through, so every model): drawn at every size, tapped and dragged all over, every value staying in its range
    {
        struct Panel {
            const char* program;
            std::function<void(cell::Descriptor&)> describe;
            const char* page = nullptr;   ///< The page the JD-990's panel is held on.
        };
        const Panel fixed[] = {
            {"./resonator_test",
             [](cell::Descriptor& d) {
                 for (const char* k : {"frequency", "structure", "brightness", "damping", "position"}) cell::addParam(d, k, k, "RESONATOR", 0, 1, 0.5f);
                 cell::addOption(d, "model", "MODEL", "RESONATOR", {"MODAL", "SYMPATHETIC", "STRING", "FM", "SYMP. QUANT.", "STRING+VERB"}, 0);
                 cell::addOption(d, "polyphony", "POLYPHONY", "RESONATOR", {"1", "2", "3", "4"}, 0, cell::radio);
                 cell::addOption(d, "egg", "STRING SYNTH", "RESONATOR", {}, 0, cell::toggle);
                 cell::addOption(d, "input", "IN", "IN", {"AUTO", "AUDIO", "EXCITER"}, 0, cell::radio);
                 cell::addParam(d, "gain", "IN GAIN", "IN", -24, 12, 0);
                 for (const char* k : {"stereo", "volume", "mix"}) cell::addParam(d, k, k, "OUT", 0, 1, 1);
                 cell::addOption(d, "midi.pitch", "MIDI PITCH", "PLAY", {}, 0, cell::toggle);
                 cell::addOption(d, "midi.strum", "MIDI STRUM", "PLAY", {}, 0, cell::toggle);
                 cell::addOption(d, "every", "STRUM", "PLAY", {"OFF", "BAR", "1/2", "1/4", "1/8", "1/16"}, 0, cell::radio);
                 cell::addOption(d, "strike", "STRIKE", "PLAY", {}, 0, cell::button);
                 for (const char* m : {"in", "out", "strum", "patched", "pitch"}) cell::addMeter(d, m, cell::level);
             }},
            {"./comb_test",
             [](cell::Descriptor& d) {
                 cell::addParam(d, "freq", "FREQ", "COMB", 20, 20000, 500);
                 cell::addParam(d, "feedback", "FEEDBACK", "COMB", 0, 0.99f, 0.5f);
                 cell::addOption(d, "mode", "MODE", "COMB", {"FWD", "BACK"}, 0, cell::radio);
                 cell::addParam(d, "gain", "GAIN", "COMB", -12, 12, 0);
                 cell::addParam(d, "mix", "MIX", "OUT", 0, 1, 1);
                 cell::addOption(d, "note", "NOTE", "COMB", {}, 0, cell::toggle);
                 for (const char* m : {"in", "out"}) cell::addMeter(d, m, cell::level);
             }},
            {"./ps101_test",
             [](cell::Descriptor& d) {
                 cell::addOption(d, "inout", "IN / OUT", "PHASER", {"OUT", "IN"}, 1, cell::toggle);
                 for (const char* k : {"depth", "osc", "phase", "threshold", "release"}) cell::addParam(d, k, k, "PHASER", 0, 1, 0.5f);
                 cell::addOption(d, "function", "FUNCTION", "CONTROL", {"MANUAL", "OSCILLATOR", "ENVELOPE", "REMOTE"}, 1, cell::radio);
                 cell::addOption(d, "power", "POWER", "PHASER", {"OFF", "ON"}, 1, cell::toggle);
                 cell::addParam(d, "remote", "REMOTE", "CONTROL", 0, 1, 0);
                 cell::addOption(d, "outputs", "OUTPUTS", "REAR", {"MAIN + AUX", "TWO UNITS"}, 0, cell::radio);
                 cell::addOption(d, "envfrom", "ENV FROM", "REAR", {"INPUT", "SIDECHAIN"}, 0, cell::radio);
                 for (const char* m : {"in", "out", "control", "lamp", "hertz", "env"}) cell::addMeter(d, m, cell::level);
             }},
            {"./tube2k2m_test",
             [](cell::Descriptor& d) {
                 for (const char* k : {"input", "thresh", "attack", "release", "drive", "bias", "mix", "output"}) cell::addParam(d, k, k, "2K2M", 0, 1, 0.5f);
                 cell::addOption(d, "sc.hpf", "SC HPF", "DETECTOR", {"90 Hz", "270 Hz"}, 0, cell::toggle);
                 cell::addOption(d, "sidechain", "SIDECHAIN", "DETECTOR", {"INTERNAL", "EXTERNAL"}, 0, cell::toggle);
                 cell::addOption(d, "screen", "SCREEN", "OUTPUT STAGE", {"CLEAN 75V", "CRUNCH 47V"}, 0, cell::toggle);
                 cell::addOption(d, "stereo", "STEREO", "OUT", {"MONO", "LINKED", "DUAL"}, 1, cell::radio);
                 cell::addMeter(d, "in", cell::level);
                 cell::addMeter(d, "out", cell::level);
                 cell::addMeter(d, "reduction", cell::gain);
             }},
            {"./comp3630_test",
             [](cell::Descriptor& d) {
                 for (const std::string side : {"a.", "b."}) {
                     for (const char* k : {"thresh", "ratio", "attack", "release", "output", "gate", "rate"}) cell::addParam(d, (side + k).c_str(), k, "CHANNEL", 0, 1, 0.5f);
                     for (const char* k : {"detector", "knee", "meter", "bypass"}) cell::addOption(d, (side + k).c_str(), k, "CHANNEL", {}, 0, cell::toggle);
                 }
                 for (const char* k : {"link", "sidechain", "level", "power"}) cell::addOption(d, k, k, "UNIT", {}, 1, cell::toggle);
                 cell::addParam(d, "input", "INPUT", "INSERT", -24, 24, 0);
                 cell::addParam(d, "mix", "MIX", "INSERT", 0, 1, 1);
                 for (const char* m : {"in", "out", "gr.a", "gr.b", "io.a", "io.b", "open.a", "open.b", "close.a", "close.b", "rail"}) cell::addMeter(d, m, cell::level);
             }},
            {"./bbe362_test",
             [](cell::Descriptor& d) {
                 for (const char* k : {"lo", "process"}) cell::addParam(d, k, k, "PROCESS", 0, 1, 0.5f);
                 for (const char* k : {"function", "power"}) cell::addOption(d, k, k, "PROCESS", {}, 1, cell::toggle);
                 cell::addParam(d, "input", "INPUT", "INSERT", -12, 24, 0);
                 cell::addParam(d, "output", "OUTPUT", "INSERT", -24, 12, 0);
                 for (const char* m : {"in", "out", "clip.a", "clip.b", "high.a", "high.b", "rail"}) cell::addMeter(d, m, cell::level);
             }},
            {"./metasonix_test",
             [](cell::Descriptor& d) {
                 cell::addOption(d, "model", "MODEL", "METASONIX", {"TX-1", "TX-2", "TM-1", "TM-7"}, 0, cell::radio);
                 cell::addParam(d, "input", "INPUT", "INSERT", -24, 24, 0);
                 cell::addParam(d, "output", "OUTPUT", "INSERT", -24, 24, 0);
                 cell::addParam(d, "mix", "MIX", "INSERT", 0, 1, 1);
                 cell::addParam(d, "bplus", "B+", "INSERT", 0.6f, 1.2f, 1);
                 cell::addOption(d, "cvjack", "CV JACK", "INSERT", {"EMPTY", "KNOB", "SIDECHAIN"}, 0, cell::radio);
                 cell::addParam(d, "cv", "CV", "INSERT", -10, 10, 0);
                 cell::addOption(d, "outputs", "OUTPUTS", "INSERT", {"BOTH JACKS", "LEFT JACK", "RIGHT JACK"}, 0, cell::radio);
                 for (const char* k : {"tx1level", "grind", "strangle", "pound"}) cell::addParam(d, k, k, "TX-1", 0, 1, 0.5f);
                 cell::addOption(d, "suckbass", "SUCKBASS", "TX-1", {"OFF", "ON"}, 0, cell::toggle);
                 for (const char* k : {"tx2level", "ream", "screw", "fist", "tm1level", "pulse", "beam", "cartune", "carlevel"}) cell::addParam(d, k, k, "TX-2", 0, 1, 0.5f);
                 cell::addOption(d, "range", "RANGE", "TM-1", {"HIGH", "LOW"}, 0, cell::toggle);
                 cell::addOption(d, "carrier", "CARRIER", "TM-1", {"INTERNAL", "SIDECHAIN"}, 0, cell::radio);
                 for (const char* k : {"scrotum", "mega", "upyaass"}) cell::addParam(d, k, k, "TM-7", 0, 1, 0.5f);
                 cell::addOption(d, "double", "DOUBLE SCROTUM", "TM-7", {"OFF", "ON"}, 0, cell::toggle);
                 cell::addOption(d, "smash", "SMASH", "TM-7", {"OFF", "ON"}, 0, cell::toggle);
                 for (const char* m : {"in", "out", "glow", "carrier", "pulse", "volts", "left", "right"}) cell::addMeter(d, m, cell::level);
             }},
        };
        std::vector<Panel> panels(std::begin(fixed), std::end(fixed));
        // the kit's keys, on the VALVE: every finger a note, let go when it lifts, when the octave is another's, and
        // when the page is no longer drawn
        if (!only) sweeps.push_back([&] {
            cellui::Sections s;
            CHECK(cellui::readSections("./valve_test", s, error));
            const std::string from = "local open, picking, heat, shot = \"sound\"", to = "local open, picking, heat, shot = \"play\"";
            const std::size_t at = s.lua.find(from);
            CHECK(at != std::string::npos);
            if (at == std::string::npos) return;
            s.lua.replace(at, from.size(), to);
            const auto dRoom = std::make_unique<cell::Descriptor>(); cell::Descriptor& d = *dRoom;
            std::snprintf(d.name, sizeof d.name, "valve");
            valve::describe(d);
            FakeHost host;
            for (unsigned i = 0; i < d.paramCount; ++i) host.values[static_cast<int>(i)] = d.params[i].def;
            CellUi ui(d, s, host, "valve");
            const float w = 1620.0f, h = 740.0f;
            using Notes = std::vector<std::pair<int, int>>;
            std::size_t were = 0;   // fingers the frame before: one beyond them has just gone down
            const auto frame = [&](std::vector<std::pair<float, float>> on, bool pressed = false) {   // the first is the pointer
                CellUi::Pointer p;
                if (!on.empty() && on[0].first >= 0) p.inside = p.down = true, p.id = -1, p.pressed = pressed, p.x = on[0].first, p.y = on[0].second;
                for (std::size_t i = 1; i < on.size(); ++i) p.others.push_back({on[i].first, on[i].second, static_cast<long long>(i), i >= were || pressed});
                were = on.size();
                host.notes.clear();
                ui.draw("", w, h, p), ui.tick();
                return host.notes;
            };
            // where the first C is: the leftmost place that plays note 48
            const float y = 590.0f;
            std::map<int, float> where;
            int octaves = 0;
            for (float x = 4.0f; x < w; x += 4.0f) {
                for (const auto& [n, v] : frame({{x, y}}, true))
                    if (v > 0 && !where.count(n)) where[n] = x + 12.0f;
                frame({});
                if (host.values[valve::vNote] != 48.0f) ++octaves, host.values[valve::vNote] = 48.0f;   // < and > at the ends
            }
            CHECK(octaves > 10 && where.size() == 21 && where.count(48) && where.count(83) && ui.error().empty());
            if (!ui.error().empty()) std::printf("  %s\n", ui.error().c_str());
            const std::pair<float, float> c{where[48], y}, g{where[55], y}, a{where[57], y}, none{-1.0f, 0.0f};
            CHECK((frame({c}, true) == Notes{{48, 100}}));
            CHECK((frame({c, g}) == Notes{{55, 100}}));       // a second finger, the first held
            CHECK(frame({c, g}).empty());
            CHECK((frame({c, a}) == Notes{{57, 100}, {55, 0}}));   // slid: the next first
            CHECK((frame({none, a}) == Notes{{48, 0}}));      // the first lifts, the other holds
            CHECK((frame({}) == Notes{{57, 0}}));
            CHECK((frame({c, g}, true) == Notes{{48, 100}, {55, 100}}));
            host.notes.clear();
            for (int i = 0; i < 10; ++i) ui.tick();           // another view
            CHECK((host.notes == Notes{{48, 0}, {55, 0}}));
        });
        // the kit's controls, each under a finger of its own: two dials turned at once, one let go, a key held beside them;
        // and `one`, a panel with one finger for all but the keys
        for (const bool one : {false, true}) if (!only) sweeps.push_back([&, one] {
            cellui::Sections s;
            std::ifstream kit("../src/CELLS/runtime/neon.lua");
            s.lua.assign(std::istreambuf_iterator<char>(kit), {});
            CHECK(!s.lua.empty());
            if (one) s.lua += "\nhands.one = true";
            s.lua += "\nfunction onDraw(w, h)\n begin(w, h, 1000, 500)\n dial('a', 0, 0, 200, 200, cyan)\n dial('b', 300, 0, 200, 200, pink)\n bar('c', 600, 0, 300, 80, green)\n pad('d', 600, 200, 200, 100, red, 'D')\n keyboard(0, 300, 1000, 200)\nend\n";
            const auto dRoom = std::make_unique<cell::Descriptor>(); cell::Descriptor& d = *dRoom;
            std::snprintf(d.name, sizeof d.name, "fingers");
            for (const char* id : {"a", "b", "c", "d"}) cell::addParam(d, id, id, "", 0.0f, 1.0f, std::strcmp(id, "d") ? 0.5f : 0.0f);
            cell::addParam(d, "note", "NOTE", "", 0.0f, 127.0f, 48.0f);
            cell::addParam(d, "velocity", "VELOCITY", "", 1.0f, 127.0f, 100.0f);
            FakeHost host;
            for (unsigned i = 0; i < d.paramCount; ++i) host.values[static_cast<int>(i)] = d.params[i].def;
            CellUi ui(d, s, host, "fingers");
            using Other = CellUi::Pointer::Other;
            const auto frame = [&](std::vector<Other> on) {   // the first of them is the one draw.pointer tells of
                CellUi::Pointer p;
                if (!on.empty()) p.inside = p.down = true, p.x = on[0].x, p.y = on[0].y, p.id = on[0].id, p.pressed = on[0].pressed, p.others.assign(on.begin() + 1, on.end());
                ui.draw("", 1000, 500, p), ui.tick();
            };
            const auto is = [&](const char* id, float v) { return std::fabs(host.values[ui.find(id)] - v) < 0.02f; };
            frame({});
            if (!ui.error().empty()) std::printf("  %s\n", ui.error().c_str());
            CHECK(ui.error().empty());
            frame({{100, 110, -1, true}});
            frame({{100, 110, -1, false}, {400, 110, 1, true}});
            frame({{100, 46, -1, false}, {400, 174, 1, false}});
            if (one) {
                CHECK(is("a", 0.7f) && is("b", 0.5f));
                frame({{400, 110, 1, false}});           // the first lifts: the other is not taken for it
                CHECK(is("a", 0.7f) && is("b", 0.5f));
                frame({}), host.notes.clear();
                frame({{80, 480, -1, true}});
                frame({{80, 480, -1, false}, {400, 110, 1, true}});
                frame({{80, 480, -1, false}, {400, 46, 1, false}});
                CHECK(is("b", 0.7f) && host.notes.size() == 1);   // a dial turned, the key still held
                frame({});
                CHECK(host.notes.size() == 2 && host.notes[1].second == 0);
                return;
            }
            CHECK(is("a", 0.7f) && is("b", 0.3f));   // 64 of 320 up, and down
            frame({{400, 110, 1, false}});           // the first lifts: the other goes on from where it was
            CHECK(is("a", 0.7f) && is("b", 0.5f));
            frame({{400, 110, 1, false}, {700, 250, 2, true}});
            CHECK(host.values[ui.find("d")] == 1.0f);   // a button held beside it
            frame({{400, 46, 1, false}});
            CHECK(is("b", 0.7f) && host.values[ui.find("d")] == 0.0f);
            frame({}), host.notes.clear();
            frame({{80, 480, -1, true}});
            CHECK(host.notes.size() == 1 && host.notes[0].second > 0);
            frame({{80, 480, -1, false}, {750, 40, 1, true}});
            frame({{80, 480, -1, false}, {810, 40, 1, false}});
            CHECK(is("c", 0.7f) && host.notes.size() == 1);   // the key still held
            frame({});
            CHECK(host.notes.size() == 2 && host.notes[1].second == 0);
        });
        // the QUADRAVERB in each of its configurations, when its ROM was here to build it
        if (std::ifstream("./quadraverb_test")) {
            panels.push_back({"./quadraverb_test", quad::describe});
            static int configuration;
            for (configuration = 0; configuration < quad::configCount; ++configuration)
                panels.push_back({"./quadraverb_test", [c = configuration](cell::Descriptor& d) {
                                      quad::describe(d);
                                      d.params[quad::lateFirst + quad::lConfig].def = static_cast<float>(c);
                                  }});
        }
        // the JD-990 on each of its pages, likewise
        if (std::ifstream("./jd990_test"))
            for (const char* page : {"wave", "pitch", "filter", "amp", "envelopes", "lfo", "control", "keys", "patch", "fx a", "fx b", "play"})
                panels.push_back({"./jd990_test", jd::describe, page});
        if (std::ifstream("./korgm1_test"))
            for (const char* page : {"sound", "pitch", "filter", "amp", "envelopes", "mg", "control", "effects", "play"})
                panels.push_back({"./korgm1_test", m1::describe, page});
        if (std::ifstream("./virusc_test"))
            for (const char* page : {"osc", "mixer", "filter", "envelopes", "lfo", "matrix", "effects", "arp", "play"})
                panels.push_back({"./virusc_test", virusc_cell::describe, page});
        if (std::ifstream("./ppg_test"))
            for (const char* page : {"panel", "digital", "tuning", "programs", "play"}) panels.push_back({"./ppg_test", ppg::describe, page});
        for (const char* page : {"presets", "sound", "warp", "motion", "power", "tubes", "play"}) panels.push_back({"./valve_test", valve::describe, page});
        for (const char* page : {"panel", "programs", "more"}) panels.push_back({"./pro600_test", p6::describe, page});
        for (const char* page : {"play", "operators", "lfo", "voices", "setup"}) panels.push_back({"./dexed_test", dx::describe, page});
        // the 99€ rack with every module in it: the cables' page, and what lies over it
        for (const char* page : {"", "KEYS", "ZOOM", "add", "patches", "pick"})
            panels.push_back({"./modular_test", [page](cell::Descriptor& d) {
                                  rack::describe(d);
                                  int at = 0;
                                  for (unsigned i = 0; i < d.paramCount; ++i) {
                                      const std::string id = d.params[i].id;
                                      if (id.size() > 3 && id.compare(id.size() - 3, 3, ".at") == 0) d.params[i].def = std::strcmp(page, "add") == 0 && at > 0 ? 0.0f : static_cast<float>(++at);
                                      if (id.size() > 5 && id.compare(id.size() - 5, 5, ".from") == 0 && i % 2) d.params[i].def = static_cast<float>(1 + i % 9);
                                  }
                              }, page});
        for (const Panel& each : panels)
        if (!only || std::strstr(each.program, only))
        sweeps.insert(each.page ? sweeps.begin() : sweeps.end(), [&, panel = each] {
            cellui::Sections s;
            CHECK(cellui::readSections(panel.program, s, error));
            CHECK(s.json.empty() && s.lua.find("function onDraw") != std::string::npos);
            if (panel.page) {   // that page from the start, and its tabs held, so that every page is tapped all over
                const auto swap = [&](const std::string& from, const std::string& to) {
                    const std::size_t at = s.lua.find(from);
                    CHECK(at != std::string::npos);
                    if (at != std::string::npos) s.lua.replace(at, from.size(), to);
                };
                const bool valve = panel.program == std::string("./valve_test"), pro600 = panel.program == std::string("./pro600_test"), dexed = panel.program == std::string("./dexed_test"), rack = panel.program == std::string("./modular_test"), wave = panel.program == std::string("./ppg_test");
                if (valve) {
                    swap("local open, picking, heat, shot = \"sound\"", "local open, picking, heat, shot = \"" + std::string(panel.page) + "\"");
                    swap("open, picking = t[1], 0 end", "end");
                    swap("open, picking, shot = \"tubes\", s, 0 end", "end");
                } else if (rack) {
                    const std::string page = panel.page;
                    if (page == "KEYS") swap("keysOpen = 0, 1, false", "keysOpen = 0, 1, true");
                    else if (page == "ZOOM") swap("rise, zoom, rail, listAt = 0, 1,", "rise, zoom, rail, listAt = 0, 2,");
                    else if (!page.empty()) swap("function onDraw(w, h, canvas)", "function onDraw(w, h, canvas)\n  menu = menu or { kind = \"" + page + "\", id = \"e99.midi.dest\", title = \"PLAYS\", c = orange }");
                } else if (dexed) {
                    swap("local open = \"play\"", "local open = \"" + std::string(panel.page) + "\"");
                    swap("then open = t[1] end", "then end");
                    swap("op, open = tapped, \"operators\" end", "op = tapped end");
                } else if (wave) {
                    swap("local open, heat = \"panel\"", "local open, heat = \"" + std::string(panel.page) + "\"");
                    swap("then open = t[1] end", "then end");
                    swap("then open = open == \"programs\" and \"panel\" or \"programs\" end", "then end");
                } else if (pro600) {
                    swap("local open = \"panel\"", "local open = \"" + std::string(panel.page) + "\"");
                    swap("then open = t[1] end", "then end");
                } else swap("each - 6, 42) then open = t end", "each - 6, 42) then end");
                if (valve || pro600 || dexed || rack || wave) {
                } else if (panel.program == std::string("./virusc_test")) {
                    swap("local open = \"osc\"", "local open = \"" + std::string(panel.page) + "\"");
                } else {
                    swap("\"a\", \"envelopes\"", "\"a\", \"" + std::string(panel.page) + "\"");
                    swap("then open = \"envelopes\" end", "then end");
                }
            }
            const auto dRoom = std::make_unique<cell::Descriptor>(); cell::Descriptor& d = *dRoom;
            std::snprintf(d.name, sizeof d.name, "%s", panel.program + 2);
            d.instances = 1;
            panel.describe(d);
            FakeHost host;
            if (panel.program == std::string("./modular_test")) host.own = "e99.", host.core["e99.midi.dest"] = 2, host.core["e99.midi.channel"] = 1;
            for (unsigned i = 0; i < d.paramCount; ++i) host.values[static_cast<int>(i)] = d.params[i].def;
            for (unsigned i = 0; i < d.meterCount; ++i) host.meters[static_cast<int>(i)] = 0.0f;
            for (unsigned i = 0; i < d.paramCount; ++i)   // the VALVE's shelf: a part of every kind, and one that is not right
                if (std::strncmp(d.params[i].id, "shelf", 5) == 0) host.texts[static_cast<int>(i)] = i % 9 == 8 ? "-" : std::string(1, "TPGODMX!"[i % 9]) + "PART";
            CellUi ui(d, s, host, d.name);
            CHECK(ui.error().empty() && ui.luaPanel());
            const auto inRange = [&] {
                for (unsigned i = 0; i < d.paramCount; ++i) {
                    const float v = host.values[static_cast<int>(i)];
                    if (!(v >= d.params[i].min - 1e-4f && v <= d.params[i].max + 1e-4f)) {
                        std::printf("  %s %s = %g\n", d.name, d.params[i].id, static_cast<double>(v));
                        return false;
                    }
                }
                return true;
            };
            for (const auto& [w, h] : std::vector<std::pair<float, float>>{{1700, 640}, {700, 330}, {1200, 300}, {60, 20}}) {
                for (float y = 5; y < h; y += h / 14)
                    for (float x = 5; x < w; x += w / 23) {
                        CellUi::Pointer p;
                        p.inside = p.down = p.pressed = true, p.x = x, p.y = y;
                        ui.draw("", w, h, p);
                        p.pressed = false, p.x = x + w * 0.05f;   // and dragged a little
                        ui.draw("", w, h, p);
                        ui.draw("", w, h, {});
                    }
                host.meters[0] = 0.7f, host.meters[1] = 0.9f;
                ui.draw("", w, h, {});
            }
            if (!ui.error().empty()) std::printf("  %s: %s\n", d.name, ui.error().c_str());
            if (host.sets <= 8) std::printf("  %s: %d values set\n", d.name, host.sets);
            CHECK(ui.error().empty() && inRange() && host.sets > 8);
        });
    }

    // the VALVE's presets page: one into A, one into B, the mixture saved under a typed name, A and B changed over, the saved one deleted
    {
        cellui::Sections sections;
        std::string error;
        CHECK(cellui::readSections("./valve_test", sections, error));
        const auto dRoom = std::make_unique<cell::Descriptor>(); cell::Descriptor& d = *dRoom;
        std::snprintf(d.name, sizeof d.name, "valve");
        valve::describe(d);
        FakeHost host;
        for (unsigned i = 0; i < d.paramCount; ++i) host.values[static_cast<int>(i)] = d.params[i].def;
        for (unsigned i = 0; i < d.paramCount; ++i)
            if (std::strncmp(d.params[i].id, "shelf", 5) == 0) host.texts[static_cast<int>(i)] = "TPART";
        CellUi ui(d, sections, host, "valve");
        const auto tap = [&](float x, float y) {   // in the panel's own units: drawn at its own size
            CellUi::Pointer p;
            p.inside = p.down = p.pressed = true, p.x = x, p.y = y;
            ui.draw("", 1640, 744, p);
            ui.draw("", 1640, 744, {});
        };
        const auto value = [&](const char* id) { return host.values[ui.find(id)]; };
        const auto near = [](float a, float b) { return std::fabs(a - b) < 1e-3f * std::max(1.0f, std::fabs(b)); };
        tap(14 + 100, 125);
        tap(100, 195);   // the first of BASS, FAT CATHODE
        CHECK(near(value("mix.sub"), 0.7f) && near(value("cutoff"), 220) && value("morph.b") < 0.5f);
        tap(1100, 560);   // B's turn
        tap(650, 195);    // the first of PAD, SLOW GLOW
        CHECK(near(value("b.cutoff"), 650) && near(value("cutoff"), 220) && value("morph.b") > 0.5f && near(value("b.mix.sub"), 0.3f));
        host.values[ui.find("morph")] = 0.5f, host.values[ui.find("tune")] = 12.0f;
        tap(80, 154 + 230 + 98);   // SAVE AS
        tap(110, 154 + 10 + 71 * 3 + 30);     // A
        tap(110, 154 + 10 + 71 * 1 + 30);     // 1
        tap(1300, 154 + 40);                  // SAVE
        CHECK(host.mine.size() == 1 && host.mine[0].name == "A1");
        if (!host.mine.empty()) {
            std::map<std::string, float> kept(host.mine[0].values.begin(), host.mine[0].values.end());
            CHECK(near(kept["cutoff"], std::sqrt(220.0f * 650.0f)) && near(kept["mix.sub"], 0.5f) && !kept.count("tune") && !kept.count("b.cutoff") && !kept.count("morph"));
        }
        tap(1330, 560);   // SWAP
        CHECK(near(value("cutoff"), 650) && near(value("b.cutoff"), 220) && near(value("morph"), 0.5f) && near(value("tune"), 12));
        tap(100, 560), tap(100, 195);   // A's turn: the saved one, on the shelf that is open now
        CHECK(near(value("cutoff"), std::sqrt(220.0f * 650.0f)));
        tap(14 + 250 + 400, 154 + 230 + 110);   // DELETE, asked again
        CHECK(host.mine.size() == 1);
        tap(14 + 250 + 400, 154 + 230 + 110);
        CHECK(host.mine.empty() && ui.error().empty());
        if (!ui.error().empty()) std::printf("  %s\n", ui.error().c_str());
    }

    // the 99€ rack's modules that are folders: with a face, without, with one that does wrong
    {
        namespace fs = std::filesystem;
        char made[] = "/tmp/twonk-test-folders-XXXXXX";
        CHECK(mkdtemp(made) != nullptr);
        const std::string root = made;
        fs::create_directories(root + "/99E"), fs::create_directories(root + "/built");
        fs::copy("../src/99E/MODULAR/examples", root + "/99E-examples", fs::copy_options::recursive);
        setenv("TWONK_MODULES", (root + "/99E").c_str(), 1), setenv("TWONK_MODULES_BUILT", (root + "/built").c_str(), 1);
        const auto put = [&](const std::string& file, const std::string& text) { fs::create_directories(fs::path(root + "/" + file).parent_path()), std::ofstream(root + "/" + file) << text; };
        const auto knob = [](const std::string& id, const std::string& rest = "kind = \"k\", unit = \"\", min = 0, max = 16, init = 5, step = 1, log = false, menu = {}") { return "{ id = \"" + id + "\", " + rest + " },"; };
        put("built/.list.lua", "return { { \"euclid\", 1 }, { \"fold\", 2 }, { \"strikes\", 3 }, { \"bad\", 4 } }");
        put("built/euclid.lua", "return { name = \"EUCLID\", knobs = {" + knob("STEPS") + knob("HITS") + knob("ROTATE") + "}, meters = {" + knob("step") + "}, ins = { { \"clock\", \"clock\" }, { \"reset\", \"\" }, { \"hits\", \"cv\" } }, outs = { { \"gate\", \"gate\" }, { \"off\", \"\" }, { \"accent\", \"\" } } }");
        put("built/fold.lua", "return { name = \"\", knobs = {" + knob("FOLD") + knob("HZ", "kind = \"k\", unit = \"Hz\", min = 20, max = 20000, init = 500, step = 0, log = true, menu = {}") + knob("SHAPE", "kind = \"k\", unit = \"\", min = 0, max = 1, init = 0, step = 1, log = false, menu = { \"SINE\", \"TRIANGLE\" }") + knob("ON", "kind = \"c\", unit = \"\", min = 0, max = 1, init = 0, step = 1, log = false, menu = {}") + "}, meters = {" + knob("OUT") + "}, ins = { { \"in\", \"\" } }, outs = { { \"out\", \"\" }, { \"octave\", \"\" } } }");
        put("built/strikes.lua", "return { name = \"STRIKES\", knobs = {" + knob("SOUND", "kind = \"k\", unit = \"\", min = 0, max = 2, init = 0, step = 1, log = false, menu = { \"LOW\", \"WOOD\", \"METAL\" }") + knob("TUNE") + knob("DECAY") + knob("LEVEL") + knob("HIT", "kind = \"b\", unit = \"\", min = 0, max = 1, init = 0, step = 1, log = false, menu = {}") + "}, meters = {" + knob("env") + "}, ins = { { \"trig\", \"\" }, { \"voct\", \"\" }, { \"pick\", \"\" } }, outs = { { \"left\", \"\" }, { \"right\", \"\" } } }");
        put("built/bad.lua", "return { name = \"\", knobs = {" + knob("A") + "}, meters = {}, ins = {}, outs = { { \"out\", \"\" } } }");
        put("99E/bad/processor.dsp", "process = 0;");
        cellui::Sections sections;
        std::string error;
        CHECK(cellui::readSections("./modular_test", sections, error));
        const auto dRoom = std::make_unique<cell::Descriptor>(); cell::Descriptor& d = *dRoom;
        rack::describe(d);
        const auto show = [&](std::vector<std::pair<const char*, int>> modules, int frames, const std::function<void(CellUi&, FakeHost&)>& then) {
            FakeHost host;
            host.own = "e99.";
            for (unsigned i = 0; i < d.paramCount; ++i) host.values[static_cast<int>(i)] = d.params[i].def, host.texts[static_cast<int>(i)] = "0";
            CellUi ui(d, sections, host, "modular");
            int n = 0;
            for (const auto& [name, number] : modules) {
                const std::string id = "ow" + std::to_string(++n);
                host.values[ui.find(id + ".at")] = static_cast<float>(n), host.values[ui.find(id + ".prog")] = static_cast<float>(number);
                host.texts[ui.find(id + ".prog")] = name, host.texts[ui.find(id + ".run")] = "PLAYS";
            }
            for (int f = 0; f < frames; ++f) ui.draw("", 2000, 1000, {});
            if (!ui.error().empty()) std::printf("  %s\n", ui.error().c_str());
            CHECK(ui.error().empty());
            then(ui, host);
        };
        const auto count = [](CellUi& ui, CellUi::Command::Kind kind) {
            int n = 0;
            for (const CellUi::Command& c : ui.draw("", 2000, 1000, {})) n += c.kind == kind;
            return n;
        };
        const std::size_t all = 3;
        show({{"euclid", 1}, {"fold", 2}, {"strikes", 3}}, 3, [&](CellUi& ui, FakeHost& host) {
            CHECK(count(ui, CellUi::Command::Kind::image) == 1);   // the drum, out of its folder
            CHECK(count(ui, CellUi::Command::Kind::pixels) > 60);
            // tapped all over: values move, within their ranges, and nothing goes wrong
            for (float y = 100; y < 960; y += 23)
                for (float x = 500; x < 1500; x += 31) {
                    CellUi::Pointer p;
                    p.inside = p.down = p.pressed = true, p.x = x, p.y = y;
                    ui.draw("", 2000, 1000, p), p.pressed = false, p.x += 15;
                    ui.draw("", 2000, 1000, p), ui.draw("", 2000, 1000, {});
                }
            CHECK(ui.error().empty() && host.sets > 100);
            std::set<int> moved;
            for (std::size_t m = 1; m <= all; ++m)
                for (int k = 1; k <= 16; ++k)
                    if (const int i = ui.find("ow" + std::to_string(m) + ".k" + std::to_string(k)); host.values[i] >= 0.0f) moved.insert(host.values[i] <= 1.0f ? i : -1);
            CHECK(moved.size() >= 10 && !moved.count(-1));
        });
        // a face that is wrong is its own trouble: the rack goes on
        for (const char* face : {"return { draw = function() nothing.here() end }", "return { draw = function() while true do end end }", "return { draw = function(", "return 5", "while true do end", "return { draw = function() knob(\"B\", 1, 1) end }",
                                 "return { face = function() image(\"none.png\", 0, 0) string.rep = nil math.floor = nil end, hp = \"x\", ins = 3, colour = {}, draw = function() read(\"../../etc/passwd\") rect(1, 1, 5, 5) end }"}) {
            put("99E/bad/panel.lua", face);
            show({{"bad", 4}, {"euclid", 1}}, 5, [&](CellUi& ui, FakeHost&) { CHECK(count(ui, CellUi::Command::Kind::pixels) > 20); });
        }
        put("99E/bad/panel.lua", "assert = nil\nif load or require or io or os or param or folder or core or pcall or setmetatable or _G then error(\"out\") end\nreturn { draw = function(w, h) rect(0, 0, 77, 77, {}) end }");
        show({{"bad", 4}}, 3, [&](CellUi& ui, FakeHost&) {
            int n = 0;
            for (const CellUi::Command& c : ui.draw("", 2000, 1000, {})) n += c.kind == CellUi::Command::Kind::rect && std::fabs(c.w - 77.0f * 930.0f / 880.0f) < 0.1f;
            CHECK(n == 1);   // it ran, and none of those was there
        });
        // taken from the list: into the first free slot, at the row's end
        {
            const std::string at = "function onDraw(w, h, canvas)";
            sections.lua.replace(sections.lua.find(at), at.size(), at + "\n  if not opened then opened, menu = true, { kind = \"folders\" } end");
            show({{"euclid", 1}}, 1, [&](CellUi& ui, FakeHost& host) {
                CellUi::Pointer p;
                p.inside = p.down = p.pressed = true, p.x = 300 + 2 * 480, p.y = 430;
                ui.draw("", 2000, 1000, p), ui.draw("", 2000, 1000, {});
                CHECK(host.values[ui.find("ow2.prog")] == 3.0f && host.values[ui.find("ow2.at")] == 2.0f && ui.error().empty());
            });
        }
        fs::remove_all(root);
        unsetenv("TWONK_MODULES"), unsetenv("TWONK_MODULES_BUILT");
    }

    // the 99€ rack: a patch loaded, plugs moved, pulled out and put in by drag and by taps, a module moved and taken out, a patch kept
    {
        cellui::Sections sections;
        std::string error;
        CHECK(cellui::readSections("./modular_test", sections, error));
        const auto dRoom = std::make_unique<cell::Descriptor>(); cell::Descriptor& d = *dRoom;
        rack::describe(d);
        FakeHost host;
        host.own = "e99.";
        for (unsigned i = 0; i < d.paramCount; ++i) host.values[static_cast<int>(i)] = d.params[i].def;
        CellUi ui(d, sections, host, "modular");
        const auto drag = [&](std::array<float, 2> from, std::array<float, 2> to) {   // in the page's own units
            CellUi::Pointer p;
            p.inside = p.down = p.pressed = true, p.x = from[0], p.y = from[1];
            ui.draw("", 2000, 1000, p);
            p.pressed = false, p.x = to[0], p.y = to[1];
            ui.draw("", 2000, 1000, p);
            ui.draw("", 2000, 1000, {});
        };
        const auto tap = [&](float x, float y) { drag({x, y}, {x, y}); };
        const auto value = [&](const char* id) { return static_cast<int>(std::lround(host.values[ui.find(id)])); };
        constexpr float z = 930.0f / 880.0f, start = (2000.0f - 1052.0f * z) / 2;   // AUDIO I/O, then COLLIDE 4
        const auto io = [&](float x, float y) { return std::array<float, 2>{start + x * z, 62 + y * z}; };
        const auto co = [&](float x, float y) { return io(352 + x, y); };
        const std::array<float, 2> nowhere{60, 500}, mon = co(246.4f, 766.3f), mag = co(587.8f, 766.3f);
        constexpr float sheet = (1000.0f - 190 - 9 * 84) / 2 + 80;   // thirty patches of the factory's: fifteen rows, nine in sight
        tap(424, 28), tap(400, sheet + 30);   // PATCHES, the first: FREQUENCY SHIFTER
        CHECK(value("co1.hilbert") == 1 && value("io1.o1l.from") == 6 && value("io1.o1r.from") == 7 && value("co1.at") == 2);
        drag(io(232, 498), io(232, 590));
        CHECK(value("io1.o1l.from") == 0 && value("io1.o2l.from") == 6);
        drag(io(232, 590), nowhere);
        CHECK(value("io1.o2l.from") == 0);
        drag(mag, io(232, 498)), drag(io(312, 590), mag);   // from either end; an output feeds as many as one likes
        CHECK(value("io1.o1l.from") == 8 && value("io1.o2r.from") == 8);
        tap(mon[0], mon[1]), tap(io(232, 682)[0], io(232, 682)[1]);
        CHECK(value("io1.o3l.from") == 1);
        drag(mon, mag), tap(mon[0], mon[1]), tap(mon[0], mon[1]);   // two outputs: nothing
        CHECK(value("io1.o3l.from") == 1 && value("io1.o1l.from") == 8);
        tap(io(232, 682)[0], io(232, 682)[1]), tap(1760, 28);   // UNPLUG, in the head
        CHECK(value("io1.o3l.from") == 0);
        tap(io(348 - 53, 16)[0], 80);   // its > : a place to the right
        CHECK(value("co1.at") == 1 && value("io1.at") == 2);
        tap(start + (700 + 348 - 53) * z, 80);   // nowhere further
        CHECK(value("co1.at") == 1 && value("io1.at") == 2);
        tap(start + (700 + 348 - 86) * z, 80);   // its < : back
        CHECK(value("co1.at") == 2 && value("io1.at") == 1);
        drag(io(60, 16), {1950, 80});   // AUDIO I/O to the end of the row
        CHECK(value("co1.at") == 1 && value("io1.at") == 2);
        tap(424, 28);
        const float foot = sheet + 9 * 84 + 40;
        tap(500, foot);                        // SAVE THIS ONE
        tap(450, 360), tap(1290, 270);         // "1", SAVE
        CHECK(host.mine.size() == 1 && host.mine[0].name == "1");
        const float gone = start + (696 - 18) * z;   // COLLIDE 4's X, first in the row now
        tap(gone, 80);
        CHECK(value("co1.at") == 1);
        tap(gone, 80);
        CHECK(value("co1.at") == 0 && value("co1.hilbert") == 0 && value("io1.o1l.from") == 0 && value("io1.o1r.from") == 0 && value("io1.at") == 2);
        tap(424, 28), drag({1710, sheet + 40}, {1710, sheet + 9 * 84 - 20});   // the saved one, after the factory's: in the last row, at the left
        tap(400, sheet + 8 * 84 + 30);
        CHECK(value("co1.hilbert") == 1 && value("io1.o1l.from") == 8 && value("co1.at") == 1);
        // larger, the page is pushed both ways by its bars: MON's plug found again where it went
        tap(900, 28), tap(900, 28);
        drag({1974, 100}, {1974, 990});   // the bar at the right, to the foot
        const auto spot = [&] {           // MON at twice the size, all the way down; COLLIDE 4 first, the row from its beginning
            const float tall = 1000.0f - 62 - 8 - 44, big = tall / 880.0f * 2;
            return std::array<float, 2>{8 + 246.4f * big, 62 - (880 * big - tall) + 766.3f * big};
        };
        drag({900, 975}, {5, 975});       // the bar at the foot, to the left
        host.values[ui.find("io1.o3l.from")] = 0;
        const auto at = spot();
        tap(at[0], at[1]);
        tap(at[0] + (587.8f - 246.4f) * 2 * (1000.0f - 114) / 880, at[1]);   // MON, then MAG: two outputs, MAG is the one held
        drag({900, 975}, {1990, 975});    // to the right end: AUDIO I/O
        {
            const float tall = 1000.0f - 62 - 8 - 44, big = tall / 880.0f * 2, wide = 2000 - 44;
            tap(wide - 8 - (1052 - 700 - 232) * big, 62 - (880 * big - tall) + 682 * big);
        }
        CHECK(value("io1.o3l.from") == 8);
        tap(900, 28);                     // half
        {   // two rows in sight: COLLIDE 4 under AUDIO I/O, then back over it, before it
            constexpr float half = z * 880 / 1774, left = (2000.0f - 1052 * half) / 2;
            drag({left + 60 * half, 62 + 16 * half}, {left + 60 * half, 62 + 1300 * half});
            CHECK(value("io1.at") == 1 && value("co1.at") == 26);
            const float narrow = (2000.0f - 700 * half) / 2;   // the longest row is COLLIDE 4's now
            tap(narrow + (348 - 53) * half, 62 + 16 * half);   // AUDIO I/O's > : from the end of its row into the next
            CHECK(value("io1.at") == 1 && value("co1.at") == 2);
            drag({left + 60 * half, 62 + 16 * half}, {left + 1000 * half, 62 + 1300 * half});
            CHECK(value("co1.at") == 1 && value("io1.at") == 26);
            drag({narrow + 60 * half, 62 + 910 * half}, {narrow + 100 * half, 62 + 400 * half});
            CHECK(value("io1.at") == 1 && value("co1.at") == 2);
        }
        {   // every module there is, two rows of them in sight: not too much for a frame
            const std::map<int, float> was = host.values;
            for (int m = 0; m < rack::modules; ++m) host.values[ui.find(std::string(rack::list[m].id) + ".at")] = static_cast<float>(1 + 25 * (m / 14) + m % 14);
            ui.draw("", 2000, 1000, {});
            CHECK(ui.error().empty());
            host.values = was;
        }
        tap(900, 28);                     // 1X again
        {   // a JAG alone: its stick goes where the finger does and stays, two taps bring it back; its button is on while held
            const std::map<int, float> was = host.values;
            for (int m = 0; m < rack::modules; ++m) host.values[ui.find(std::string(rack::list[m].id) + ".at")] = rack::list[m].id == std::string("jg1") ? 1.0f : 0.0f;
            ui.draw("", 2000, 1000, {}), ui.draw("", 2000, 1000, {});
            const auto jag = [&](float x, float y) { return std::array<float, 2>{(2000.0f - 417.0f * z) / 2 + x * z, 62 + y * z}; };
            const auto stick = [&](const char* id) { return host.values[ui.find(id)]; };
            drag(jag(208, 440), jag(230, 380));
            CHECK(std::fabs(stick("jg1.x") - 0.5f) < 0.07f && stick("jg1.y") == 1.0f);
            for (int i = 0; i < 30; ++i) ui.draw("", 2000, 1000, {});
            const auto at = jag(208, 440);
            tap(at[0], at[1]), tap(at[0], at[1]);
            CHECK(stick("jg1.x") == 0.0f && stick("jg1.y") == 0.0f);
            CellUi::Pointer p;
            p.inside = p.down = p.pressed = true, p.x = jag(357, 190)[0], p.y = jag(357, 190)[1];
            ui.draw("", 2000, 1000, p), p.pressed = false, ui.draw("", 2000, 1000, p);
            CHECK(stick("jg1.button") == 1.0f);
            ui.draw("", 2000, 1000, {});
            CHECK(stick("jg1.button") == 0.0f && ui.error().empty());
            host.values = was;
        }
        tap(1910, 28);
        CHECK(!host.core.count("e99.here"));
        host.core["e99.here"] = 1.0f;
        tap(1910, 28);   // POWER OFF, asked again
        CHECK(host.core["e99.here"] == 0.0f && ui.error().empty());
        if (!ui.error().empty()) std::printf("  %s\n", ui.error().c_str());
    }

    // Both sweeps, a panel at a time, by as many processes as there are cores to spare: tapped all over, they are the
    // slow part. The longest are first in the queue
    {
        auto* next = static_cast<std::atomic<std::size_t>*>(mmap(nullptr, sizeof(std::atomic<std::size_t>), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0));
        CHECK(next != MAP_FAILED);
        new (next) std::atomic<std::size_t>{0};
        const int before = failures;
        std::fflush(stdout);
        std::vector<pid_t> children;
        for (unsigned i = std::clamp(std::thread::hardware_concurrency(), 6u, 16u) - 2; i > 0; --i) {
            const pid_t child = fork();
            CHECK(child >= 0);
            if (child > 0) children.push_back(child);
            if (child != 0) continue;
            if (nice(10) < 0) {}   // the suite's timed tests go first
            for (std::size_t job; (job = next->fetch_add(1)) < sweeps.size();) sweeps[job]();
            std::fflush(stdout);
            _exit(failures == before ? 0 : 1);
        }
        for (const pid_t child : children) {
            int status = 0;
            CHECK(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 0);
        }
        CHECK(next->load() >= sweeps.size());
        munmap(next, sizeof *next);
    }

    if (failures == 0)
        std::printf("test_cellui: all passed\n");
    return failures == 0 ? 0 : 1;
}
