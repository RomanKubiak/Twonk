// CellUi: a cell's panel sections read back from its program, the panel the core makes from
// the parameters' widget types, and the Lua's hooks and drawing.
#include "CellUi.hpp"
#include "Cell.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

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
    std::map<std::string, float> core;
    int sets = 0;
    float value(int index) override { return values[index]; }
    void setValue(int index, float v) override
    {
        values[index] = v;
        ++sets;
    }
    std::string text(int index) override { return std::to_string(values[index]); }
    float meter(int index) override { return meters.count(index) ? meters[index] : 1.0f; }
    bool coreValue(const std::string& id, float& v) override
    {
        if (!core.count(id)) return false;
        v = core[id];
        return true;
    }
    bool setCoreValue(const std::string& id, float v) override
    {
        if (id.rfind("track.1.fx1.", 0) != 0) return false;
        core[id] = v;
        return true;
    }
    double tempo() override { return 120.0; }
    std::string slot() override { return "track.1.fx1"; }
};

/// @brief STARDUST's parameters and meters as stardust_lpd says them (the ids its panel names).
cell::Descriptor stardustLike()
{
    cell::Descriptor d{};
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

}  // namespace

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
        cell::Descriptor d{};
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
        cell::Descriptor d{};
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
        CHECK(host.sets == 0 && cmds[3].text == "0");
        p.inside = p.down = p.pressed = true;
        p.x = 120, p.y = 20;   // on PUSH
        cmds = ui.draw("", 200, 100, p);
        CHECK(host.sets == 1 && host.values[0] == 0.25f && host.core["track.1.fx1.send"] == 0.5f && cmds[3].text == "1");
        // another slot's value is out of reach: the hook fails, and is not called again
        ui.tap("x");
        CHECK(ui.error().find("not this slot's") != std::string::npos);
        // a script that runs away is stopped
        ui.setVar("spin", 1);
        ui.tick();
        ui.tick();
        CHECK(ui.draw("", 200, 100, {}).size() == 4);   // the rest still runs
    }
    {
        cell::Descriptor d{};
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
        cell::Descriptor d{};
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

    if (failures == 0)
        std::printf("test_cellui: all passed\n");
    return failures == 0 ? 0 : 1;
}
