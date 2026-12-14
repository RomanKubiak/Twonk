// vs_ctrlr: writes the core's Ctrlr panel for the prophet module, brain/ctrlr6/prophet-vs/prophet-vs.json,
// from upstream's own parameter table and dump code, so the panel cannot drift from the firmware.
//
//   make -C test panel        (or ./build.sh panel: in the build container)
//
// What it builds:
// - every VS parameter (vs_params.cpp, minus the name characters) as a scripted NRPN of owner's
//   manual table 14-1. The VS takes a slider position, not a value: 99/98 select, 38 carries the
//   position's low bit, 6 the upper seven. The panel's value is the index 0..n-1 and the script
//   sends the lowest position giving it: ceil(index * 256 / n). Checked below against
//   paramSetSlider for every value of every parameter.
// - twonk's settings block (NRPN 16:n, see ../README.md) as plain NRPNs.
// - an onSysex hook that reads an edit-buffer dump (F0 01 0A nn, 164 nibbles, F7) back into every
//   parameter. Its bit map is measured here by setting each bit of each field and seeing where
//   dumpVsNibbles puts it, then checked on random programs.
// - a test vector for brain/test/test_ctrlr.cpp: brain/test/prophet-vs-dump.txt.
// GPL-3.0-or-later, as upstream.
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "provs/engine.h"
#include "provs/gen/rom_tables.h"
#include "vs_params.h"

// vs_store.cpp is not linked; the engine needs nothing else from the firmware.
std::size_t vs_sysex_room() { return 0; }
void vs_sysex_write(const std::uint8_t*, std::size_t) {}

namespace {

int failures = 0;
void fail(const char* what, const std::string& id, int a = 0, int b = 0)
{
    std::fprintf(stderr, "vs_ctrlr: %s: %s (%d, %d)\n", what, id.c_str(), a, b);
    ++failures;
}

// ---- a small JSON writer -------------------------------------------------------------------
std::string q(const std::string& s)
{
    std::string o = "\"";
    for (const char c : s) {
        if (c == '"' || c == '\\') o += '\\', o += c;
        else if (c == '\n') o += "\\n";
        else o += c;
    }
    return o + "\"";
}
std::string list(const std::vector<std::string>& v, bool quote = true)
{
    std::string o = "[";
    for (std::size_t i = 0; i < v.size(); ++i) o += (i ? ", " : "") + (quote ? q(v[i]) : v[i]);
    return o + "]";
}
std::string slug(std::string s)
{
    std::string o;
    for (const char c : s) {
        if (std::isalnum(static_cast<unsigned char>(c))) o += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        else if (!o.empty() && o.back() != '_') o += '_';
    }
    while (!o.empty() && o.back() == '_') o.pop_back();
    return o;
}

// ---- the parameters --------------------------------------------------------------------------
struct Param {
    std::string id, name, label, group;   // group: upstream's
    std::string type = "sysex";
    int number = 0, max = 0, def = 0, center = -1;
    std::vector<std::string> options;
    std::string display, script;
    bool sw = false;
    // how a dump gives its value: "n" field - min, "s7"/"s8" signed + offset, "b" a bit
    std::string decode;
    int field = -1, arg = 0;
};

int fieldValue(const vs::ParamDef& p, const std::uint8_t* f)
{
    const int v = f[p.field];
    switch (p.kind) {
    case vs::Kind::Signed7: return v > 63 ? v - 128 : v;
    case vs::Kind::Signed8: return v > 127 ? v - 256 : v;
    case vs::Kind::Bit: return (v & p.bit) ? 1 : 0;
    default: return v;
    }
}

std::string title(const char* s)   // "Coarse A" -> "COARSE A"
{
    std::string o = s;
    for (char& c : o) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return o;
}

std::vector<Param> vsParams(const std::uint8_t* init)
{
    std::vector<Param> out;
    std::set<std::string> ids;
    bool chorusDone = false;
    for (int i = 0; i < vs::paramCount(); ++i) {
        const vs::ParamDef& d = vs::param(i);
        if (d.kind == vs::Kind::Blank || d.kind == vs::Kind::Char) continue;
        const std::string group = vs::groupName(vs::groupOf(i));
        Param p;
        p.group = group;
        p.field = d.field;
        if (d.kind == vs::Kind::Bit && d.field == 66) {
            // the chorus's two switches share field 66, and MIDI sends the field whole: one control
            if (chorusDone) continue;
            chorusDone = true;
            p.id = "chorus_sides";
            p.name = "Chorus Left/Right";
            p.label = "L / R";
            p.number = 66;
            p.max = (1 << provs::Engine::vsFieldBits(66)) - 1;
            p.options = {"Off", "Right", "Left", "Both"};
            p.options.resize(static_cast<std::size_t>(p.max + 1), "?");
            p.def = init[66] & p.max;
            p.decode = "n";
            out.push_back(p);
            continue;
        }
        p.name = group + " " + d.name;
        p.id = slug(p.name);
        p.label = title(d.name);
        p.number = vs::paramMidiNumber(d);
        const int n = d.max - d.min + 1;
        p.max = n - 1;
        p.def = fieldValue(d, init) - d.min;
        switch (d.kind) {
        case vs::Kind::Signed7: p.center = -d.min; p.decode = "s7"; p.arg = -d.min; break;
        case vs::Kind::Signed8: p.center = -d.min; p.decode = "s8"; p.arg = -d.min; break;
        case vs::Kind::Bit: p.sw = true; p.options = {"Off", "On"}; p.decode = "b"; p.arg = d.bit; break;
        case vs::Kind::Enum:
            for (int v = d.min; v <= d.max; ++v) p.options.push_back(d.names[v]);
            p.decode = "n";
            break;
        case vs::Kind::Wave: p.display = "return vsWave(value)"; p.decode = "n"; break;
        case vs::Kind::Note: p.display = "return vsNote(value)"; p.decode = "n"; break;
        case vs::Kind::Ms4: p.display = "return (value * 4) .. ' ms'"; p.decode = "n"; break;
        default: p.decode = "n"; p.arg = d.min; break;
        }
        if (d.kind == vs::Kind::Enum && n == 2) p.sw = true;
        if (ids.count(p.id)) fail("id twice", p.id);
        ids.insert(p.id);
        out.push_back(p);
    }
    for (Param& p : out) p.script = "return vsNrpn(value, channel, number, " + std::to_string(p.max + 1) + ")";
    return out;
}

// the position the script sends for index v of n values (same formula as vsNrpn in the lib)
int position(int v, int n)
{
    const int p = (v * 256 + n - 1) / n;
    return p > 255 ? 255 : p;
}

// every value of every parameter, through the slider position, lands on itself in the firmware
void checkPositions(const std::vector<Param>& ps)
{
    for (const Param& p : ps) {
        const vs::ParamDef* d = vs::paramByMidi(p.number);
        if (!d) { fail("no parameter for number", p.id, p.number); continue; }
        const vs::ParamDef def = *d;   // paramByMidi's own may be a static it reuses
        for (int v = 0; v <= p.max; ++v) {
            std::uint8_t f[provs::Engine::kVsFields];
            std::memcpy(f, provs::Engine::vsProgram(-1), sizeof f);
            const int pos = position(v, p.max + 1);
            const int cc6 = pos >> 1, cc38 = (pos & 1) << 6;   // what vsNrpn sends
            vs::paramSetSlider(def, f, (cc6 << 1) | (cc38 >> 6));   // as Controller.cpp joins them
            int got = fieldValue(def, f) - def.min;
            if (p.id == "chorus_sides") got = f[66] & p.max;
            if (got != v) fail("position does not give the value", p.id, v, got);
        }
    }
}

// the way back: a slider position the VS sends (its touch panel, NRPN 99/98/38/6) is the value
// floor(position * n / 256) - checked against paramSetSlider for every position of every parameter
void checkReverse(const std::vector<Param>& ps)
{
    for (const Param& p : ps) {
        const vs::ParamDef* d = vs::paramByMidi(p.number);
        if (!d) continue;
        const vs::ParamDef def = *d;
        for (int pos = 0; pos < 256; ++pos) {
            std::uint8_t f[provs::Engine::kVsFields];
            std::memcpy(f, provs::Engine::vsProgram(-1), sizeof f);
            vs::paramSetSlider(def, f, pos);
            int got = fieldValue(def, f) - def.min;
            if (p.id == "chorus_sides") got = f[66] & p.max;
            const int want = pos * (p.max + 1) / 256;
            if (got != want) { fail("a position reads back otherwise", p.id, pos, got); break; }
        }
    }
}

// ---- the dump's bit map --------------------------------------------------------------------
// fieldBits[f][b] = the bit's place among the dump's nibbles: nibble * 4 + bit
std::vector<std::vector<int>> dumpMap()
{
    std::vector<std::vector<int>> map(provs::Engine::kVsFields);
    for (int f = 0; f < provs::Engine::kVsFields; ++f)
        for (int b = 0; b < provs::Engine::vsFieldBits(f); ++b) {
            std::uint8_t fields[provs::Engine::kVsFields]{}, nib[164]{};
            fields[f] = static_cast<std::uint8_t>(1u << b);
            provs::Engine::dumpVsNibbles(fields, nib);
            int at = -1, count = 0;
            for (int n = 0; n < 164; ++n)
                for (int k = 0; k < 4; ++k)
                    if ((nib[n] >> k) & 1) at = n * 4 + k, ++count;
            if (count != 1) fail("a field bit is not one dump bit", "field " + std::to_string(f), b, count);
            map[static_cast<std::size_t>(f)].push_back(at);
        }
    // linear: random programs decode through the map
    std::mt19937 rng(7);
    for (int t = 0; t < 200; ++t) {
        std::uint8_t fields[provs::Engine::kVsFields], nib[164];
        for (int f = 0; f < provs::Engine::kVsFields; ++f)
            fields[f] = static_cast<std::uint8_t>(rng() & ((1u << provs::Engine::vsFieldBits(f)) - 1));
        provs::Engine::dumpVsNibbles(fields, nib);
        for (int f = 0; f < provs::Engine::kVsFields; ++f) {
            int v = 0;
            const auto& bits = map[static_cast<std::size_t>(f)];
            for (std::size_t b = 0; b < bits.size(); ++b) v |= ((nib[bits[b] >> 2] >> (bits[b] & 3)) & 1) << b;
            if (v != fields[f]) fail("the map does not decode a random program", "field " + std::to_string(f), v, fields[f]);
        }
    }
    return map;
}

// ---- Lua --------------------------------------------------------------------------------------
std::string lib(const std::vector<Param>& ps, const std::vector<std::vector<int>>& map)
{
    std::string s;
    s += "-- the VS's slider over NRPN: 99/98 select, 38 the position's low bit, 6 its upper seven\n";
    s += "function vsNrpn(value, channel, number, n)\n";
    s += "  local pos = (value * 256 + n - 1) // n\n";
    s += "  if pos > 255 then pos = 255 end\n";
    s += "  local b = 0xB0 | channel\n";
    s += "  return { {b, 99, number >> 7}, {b, 98, number & 127}, {b, 38, (pos & 1) << 6}, {b, 6, pos >> 1} }\n";
    s += "end\n";
    s += "local notes = {'C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'}\n";
    s += "function vsNote(v) return notes[v % 12 + 1] .. (v // 12 - 1) end\n";
    s += "function vsWave(v) if v == 127 then return 'Noise' elseif v == 126 then return 'Silence' end return tostring(v) end\n";
    s += "VS_CHARS = " + q(provs::kNameChars) + "\n";
    s += "-- each field's bits, as places among the dump's nibbles (nibble * 4 + bit), lowest bit first\n";
    s += "VS_MAP = {\n";
    for (std::size_t f = 0; f < map.size(); ++f) {
        std::vector<std::string> v;
        for (const int b : map[f]) v.push_back(std::to_string(b));
        s += "  [" + std::to_string(f) + "] = {" + (v.empty() ? "" : [&] { std::string o; for (std::size_t i = 0; i < v.size(); ++i) o += (i ? "," : "") + v[i]; return o; }()) + "},\n";
    }
    s += "}\n";
    s += "-- id, field, how, and its argument: n (minus it), s7 / s8 (signed, plus it), b (the bit)\n";
    s += "VS_PARAMS = {\n";
    for (const Param& p : ps)
        s += "  {" + q(p.id) + ", " + std::to_string(p.field) + ", " + q(p.decode) + ", " + std::to_string(p.arg) + ", " + std::to_string(p.max) + "},\n";
    s += "}\n";
    s += R"(-- a program dump F0 01 0A nn <164 nibbles> F7 onto the parameters; returns its name
function vsLoad(bytes)
  local f = {}
  for field, bits in pairs(VS_MAP) do
    local v = 0
    for i, at in ipairs(bits) do
      if (bytes[5 + (at >> 2)] >> (at & 3)) & 1 == 1 then v = v | (1 << (i - 1)) end
    end
    f[field] = v
  end
  for _, p in ipairs(VS_PARAMS) do
    local v = f[p[2]]
    if p[3] == 's7' then v = (v > 63 and v - 128 or v) + p[4]
    elseif p[3] == 's8' then v = (v > 127 and v - 256 or v) + p[4]
    elseif p[3] == 'b' then v = (v & p[4]) ~= 0 and 1 or 0
    else v = v - p[4] end
    if v < 0 then v = 0 elseif v > p[5] then v = p[5] end
    param.update(p[1], v)
  end
  local name = ''
  for i = 78, 85 do local c = (f[i] & 31) + 1 name = name .. VS_CHARS:sub(c, c) end
  return name
end
-- twonk's settings block: NRPN 16:n = v (scripture/limbs/prophet.md)
function vsSetting(n, v)
  local b = 0xB0 | ((ui.channel() - 1) & 15)
  midi.send{b, 99, 16}
  midi.send{b, 98, n}
  midi.send{b, 6, v & 127}
end
function vsRequest() midi.send{0xF0, 0x01, 0x00, 0x7E, 0xF7} end
)";
    s += "-- the VS's own NRPNs (its touch panel's edits): number -> id, values\nVS_NUM = {\n";
    for (const Param& p : ps) s += "  [" + std::to_string(p.number) + "] = {" + q(p.id) + ", " + std::to_string(p.max + 1) + "},\n";
    s += "}\n";
    return s;
}

// ---- the settings block ----------------------------------------------------------------------
struct Setting { int n; const char* id; const char* name; const char* label; int min, max, def, center; std::vector<std::string> options; std::string display; };

std::vector<Setting> settings()
{
    std::vector<std::string> arpCh = {"Off"};
    for (int c = 1; c <= 16; ++c) arpCh.push_back(std::to_string(c));
    return {
        {0, "set_volume", "Volume", "VOLUME", 0, 100, 80, -1, {}, ""},
        {1, "set_fx", "Effect", "EFFECT", 0, 4, 0, -1, {"Program", "Off", "Chorus", "Ensemble", "VS Chorus"}, ""},
        {2, "set_arp", "Arpeggiator", "ARP", 0, 2, 0, -1, {"Off", "On", "Latch"}, ""},
        {3, "set_clocks", "Clocks per Step", "CLOCKS", 1, 24, 6, -1, {}, ""},
        {4, "set_arp_clock", "Arp Clock", "ARP CLOCK", 0, 1, 0, -1, {"Internal", "MIDI"}, ""},
        {5, "set_chord", "Chord Set", "CHORD", 0, 8, 0, -1, {}, "return value == 0 and 'Off' or tostring(value)"},
        {6, "set_midi_mode", "Receive Mode", "RX MODE", 0, 2, 0, -1, {"1 Omni", "3 Poly", "4 Mono"}, ""},
        {7, "set_right_channel", "Right Channel", "RIGHT CH", 0, 15, 0, -1, {}, "return tostring(value + 1)"},
        {8, "set_left_channel", "Left Channel", "LEFT CH", 0, 15, 1, -1, {}, "return tostring(value + 1)"},
        {9, "set_arp_channel", "Arp Out Channel", "ARP OUT", 0, 16, 0, -1, arpCh, ""},
        {10, "set_midi_params", "Parameters over MIDI", "PARAMS", 0, 3, 3, -1, {"Off", "Receive", "Transmit", "Both"}, ""},
        {11, "set_overflow", "Overflow", "OVERFLOW", 0, 1, 0, -1, {"Off", "On"}, ""},
        {12, "set_joy_x", "Joystick X", "JOY X", 0, 127, 64, 64, {}, ""},
        {13, "set_joy_y", "Joystick Y", "JOY Y", 0, 127, 64, 64, {}, ""},
        {14, "set_arp_transpose", "Arp Transpose", "TRANSPOSE", 0, 127, 64, 64, {}, ""},
    };
}

// ---- layout ----------------------------------------------------------------------------------
std::string subgroup(const Param& p)
{
    const std::string& g = p.group;
    if (g == "OSC") return "OSC " + std::string(1, p.label.back());
    if (g == "FILTER ENV" || g == "AMP ENV" || g == "MIX ENV") {
        if (p.label.rfind("RATE", 0) == 0) return "RATES";
        if (p.label == "LOOP" || p.label == "REPEAT") return "LOOP";
        return g == "MIX ENV" ? "POINTS" : "LEVELS";
    }
    if (p.sw && g != "ARP" && g != "VOICE" && g != "CHORUS") return "DESTINATIONS";
    return g;
}

std::string control(const Param& p)
{
    std::string label = p.label;
    if (p.group == "OSC") label = label.substr(0, label.size() - 2);   // "WAVE A" -> "WAVE" in group OSC A
    const char* style = p.sw ? "dark" : p.group == "OSC" ? "silver" : "black";
    return "{ \"param\": " + q(p.id) + ", \"label\": " + q(label) + ", \"widget\": " + q(p.sw ? "switch" : "knob") +
           ", \"style\": " + q(style) + " }";
}

std::string panel(const std::vector<Param>& ps, const std::string& group, double width)
{
    std::vector<std::string> order;
    std::map<std::string, std::vector<const Param*>> sub;
    for (const Param& p : ps)
        if (p.group == group) {
            const std::string s = subgroup(p);
            if (!sub.count(s)) order.push_back(s);
            sub[s].push_back(&p);
        }
    std::string o = "        { \"title\": " + q(group) + ", \"width\": " + std::to_string(width).substr(0, 4) +
                    ", \"ink\": \"#ebe6d8\", \"background\": \"#1c1b1d\", \"accent\": \"#d9a441\",\n          \"groups\": [\n";
    for (std::size_t i = 0; i < order.size(); ++i) {
        o += "            { \"title\": " + q(order[i] == group ? "" : order[i]) + ", \"controls\": [\n";
        const auto& cs = sub[order[i]];
        for (std::size_t c = 0; c < cs.size(); ++c) o += "              " + control(*cs[c]) + (c + 1 < cs.size() ? ",\n" : "\n");
        o += std::string("            ] }") + (i + 1 < order.size() ? ",\n" : "\n");
    }
    return o + "          ] }";
}

std::string page(const std::vector<Param>& ps, const char* name, const std::vector<std::pair<const char*, double>>& panels)
{
    std::string o = "    { \"name\": " + q(name) + ", \"panels\": [\n";
    for (std::size_t i = 0; i < panels.size(); ++i) o += panel(ps, panels[i].first, panels[i].second) + (i + 1 < panels.size() ? ",\n" : "\n");
    return o + "    ] }";
}

// SETUP: the settings as a front panel, with the keys the settings block's actions need
std::string setupPage(const std::vector<Setting>& ss)
{
    std::vector<std::string> e;
    const auto knob = [&](int x, int y, const char* id, const char* label) {
        e.push_back("{ \"type\": \"knob\", \"pos\": [" + std::to_string(x) + ", " + std::to_string(y) + "], \"param\": " + q(id) +
                    ", \"label\": " + q(label) + " }");
    };
    const auto section = [&](int x, int y, int w, int h, const char* t) {
        e.push_back("{ \"type\": \"section\", \"rect\": [" + std::to_string(x) + ", " + std::to_string(y) + ", " + std::to_string(w) + ", " +
                    std::to_string(h) + "], \"title\": " + q(t) + " }");
    };
    const auto key = [&](int x, int y, const char* label, const std::string& tap, const std::string& lit = "") {
        std::string k = "{ \"type\": \"key\", \"pos\": [" + std::to_string(x) + ", " + std::to_string(y) + "], \"label\": " + q(label) +
                        ", \"tap\": " + q(tap);
        if (!lit.empty()) k += ", \"lit\": " + q(lit) + ", \"led\": \"red\"";
        e.push_back(k + " }");
    };
    e.push_back("{ \"type\": \"text\", \"rect\": [24, 26, 360, 56], \"text\": \"PROPHET VS\", \"size\": 44, \"align\": \"left\", \"colour\": \"accent\" }");
    e.push_back("{ \"type\": \"text\", \"rect\": [26, 84, 360, 22], \"text\": \"twonk RP2350 module\", \"size\": 16, \"align\": \"left\", \"colour\": \"dim\" }");
    e.push_back("{ \"type\": \"display\", \"rect\": [420, 30, 420, 90] }");

    // SOUND
    section(24, 150, 420, 250, "SOUND");
    const std::map<std::string, std::string> label = [&] { std::map<std::string, std::string> m; for (const Setting& s : ss) m[s.id] = s.label; return m; }();
    int x = 40;
    for (const char* id : {"set_volume", "set_fx", "set_joy_x", "set_joy_y"}) knob(x, 180, id, label.at(id).c_str()), x += 100;
    // ARPEGGIATOR
    section(468, 150, 620, 250, "ARPEGGIATOR");
    x = 484;
    for (const char* id : {"set_arp", "set_arp_clock", "set_clocks", "set_arp_transpose", "set_chord", "set_arp_channel"}) knob(x, 180, id, label.at(id).c_str()), x += 100;
    // MIDI
    section(1112, 150, 520, 250, "MIDI");
    x = 1128;
    for (const char* id : {"set_midi_mode", "set_right_channel", "set_left_channel", "set_midi_params", "set_overflow"}) knob(x, 180, id, label.at(id).c_str()), x += 100;

    // MEMORY: Write to a slot, Compare, Get, Factory reset
    section(24, 424, 1020, 230, "MEMORY");
    e.push_back("{ \"type\": \"knob\", \"pos\": [40, 454], \"var\": \"slot\", \"min\": 0, \"max\": 99, \"label\": \"SLOT\" }");
    key(160, 476, "WRITE", "vsSetting(20, ui.get('slot'))\nparam.update('program', ui.get('slot'))\nui.display(1, 'WRITTEN TO ' .. ui.get('slot'))");
    key(280, 476, "COMPARE", "ui.set('compare', 1 - ui.get('compare'))", "return ui.get('compare') == 1");
    key(400, 476, "GET", "vsRequest()");
    key(520, 476, "SEND", "vsSetting(24, 0)");
    key(880, 476, "RESET", "ui.set('armed', 1 - ui.get('armed'))", "return ui.get('armed') == 1");
    key(980, 476, "SURE", "if ui.get('armed') == 1 then vsSetting(23, 127) ui.set('armed', 0) vsRequest() ui.display(1, 'FACTORY RESET') end");
    e.push_back("{ \"type\": \"text\", \"rect\": [40, 580, 1000, 60], \"text\": \"WRITE stores the edit buffer in SLOT. COMPARE plays the stored program. GET reads the edit buffer back. SEND makes the module send it. RESET then SURE restores the factory bank.\", \"size\": 14, \"align\": \"left\", \"colour\": \"dim\" }");
    e.push_back("{ \"type\": \"keyboard\", \"rect\": [14, 680, 1872, 170], \"wheels\": true }");

    std::string o = "    { \"name\": \"SETUP\", \"layout\": \"absolute\", \"design\": [1900, 860], \"cell\": [76, 100], \"background\": \"#161517\",\n"
                    "      \"theme\": { \"box\": \"#232124\", \"edge\": \"#5c5548\", \"print\": \"#ebe6d8\", \"dim\": \"#9c9384\", \"accent\": \"#d9a441\", \"lcd\": \"#2a1a10\", \"lcdInk\": \"#ff9a3c\" },\n"
                    "      \"elements\": [\n";
    for (std::size_t i = 0; i < e.size(); ++i) o += "        " + e[i] + (i + 1 < e.size() ? ",\n" : "\n");
    return o + "      ] }";
}

// PANEL: the Prophet VS rack's front, as far as the panel's controls go: the joystick top left, the
// display, then the groups the rack prints, each with its select keys where the rack has them
// (the controls of what is selected shown).
std::string panelPage(const std::vector<Param>& ps)
{
    std::map<std::string, const Param*> by;
    for (const Param& p : ps) by[p.id] = &p;
    const auto has = [&](const std::string& id) {
        if (id.rfind("set_", 0) == 0) return true;   // the settings block's (settings())
        if (!by.count(id)) fail("the PANEL names no such parameter", id);
        return by.count(id) > 0;
    };
    std::vector<std::string> e;
    const auto n = [](int v) { return std::to_string(v); };
    const auto when = [&](const char* var, int v) { return var ? std::string(", \"when\": { \"var\": ") + q(var) + ", \"in\": [" + n(v) + "] }" : std::string(); };
    const auto knob = [&](int x, int y, const std::string& id, const std::string& label, const char* var = nullptr, int v = 0) {
        if (!has(id)) return;
        e.push_back("{ \"type\": \"knob\", \"pos\": [" + n(x) + ", " + n(y) + "], \"param\": " + q(id) + ", \"label\": " + q(label) +
                    ", \"style\": \"black\"" + when(var, v) + " }");
    };
    const auto section = [&](int x, int y, int w, int h, const char* t) {
        e.push_back("{ \"type\": \"section\", \"rect\": [" + n(x) + ", " + n(y) + ", " + n(w) + ", " + n(h) + "], \"title\": " + q(t) + " }");
    };
    const auto pick = [&](int x, int y, const char* label, const char* var, int v) {   // a select key
        e.push_back("{ \"type\": \"key\", \"pos\": [" + n(x) + ", " + n(y) + "], \"label\": " + q(label) + ", \"var\": " + q(var) + ", \"value\": " + n(v) + " }");
    };
    const auto onOff = [&](int x, int y, const std::string& id, const std::string& label, const char* var = nullptr, int v = 0) {   // a switch as a key
        if (!has(id)) return;
        e.push_back("{ \"type\": \"key\", \"pos\": [" + n(x) + ", " + n(y) + "], \"label\": " + q(label) + ", \"param\": " + q(id) + when(var, v) + " }");
    };
    const auto text = [&](int x, int y, int w, int h, const char* t, int size, const char* colour) {
        e.push_back("{ \"type\": \"text\", \"rect\": [" + n(x) + ", " + n(y) + ", " + n(w) + ", " + n(h) + "], \"text\": " + q(t) + ", \"size\": " + n(size) +
                    ", \"align\": \"left\", \"colour\": " + q(colour) + " }");
    };
    const char* abcd[4] = {"a", "b", "c", "d"};

    // the joystick and the display
    section(20, 20, 310, 240, "MIX");
    e.push_back("{ \"type\": \"joystick\", \"rect\": [90, 64, 170, 170], \"param\": \"set_joy_x\", \"paramY\": \"set_joy_y\", \"items\": [\"A\", \"B\", \"C\", \"D\"] }");
    e.push_back("{ \"type\": \"display\", \"rect\": [362, 34, 536, 84] }");
    section(350, 140, 560, 120, "MASTER");
    knob(440, 150, "set_volume", "VOLUME");
    knob(530, 150, "set_fx", "EFFECT");
    knob(620, 150, "set_arp", "ARP");
    knob(710, 150, "set_midi_mode", "RX MODE");
    e.push_back("{ \"type\": \"key\", \"pos\": [830, 200], \"label\": \"GET\", \"tap\": \"vsRequest()\" }");

    // OSCILLATOR GROUP: A-D select, then its wave and tuning
    section(930, 20, 510, 240, "OSCILLATOR GROUP");
    for (int o = 0; o < 4; ++o) {
        const std::string up(1, static_cast<char>('A' + o));
        pick(980 + 120 * o, 62, up.c_str(), "osc", o);
        knob(960, 110, std::string("osc_wave_") + abcd[o], "WAVE " + up, "osc", o);
        knob(1080, 110, std::string("osc_coarse_") + abcd[o], "COARSE " + up, "osc", o);
        knob(1200, 110, std::string("osc_fine_") + abcd[o], "FINE " + up, "osc", o);
    }

    // FILTER, and what its envelope modulates besides
    section(1460, 20, 420, 240, "FILTER");
    knob(1480, 46, "filter_cutoff", "CUTOFF");
    knob(1570, 46, "filter_reso", "RESONANCE");
    knob(1660, 46, "filter_env_amt", "ENV AMT");
    knob(1480, 150, "filt_env_mod_amount", "ENV MOD");
    onOff(1600, 200, "filt_env_mod_freq", "TO FREQ");
    onOff(1740, 200, "filt_env_mod_pan", "TO PAN");

    // ENVELOPE GROUP: MIX, FILTER, AMP select; rates and loop above, levels (the mix's points) below
    section(20, 280, 880, 260, "ENVELOPE GROUP");
    const char* envs[3] = {"mix_env", "filter_env", "amp_env"};
    const char* envNames[3] = {"MIX", "FILTER", "AMP"};
    for (int k = 0; k < 3; ++k) {
        pick(200 + 140 * k, 296, envNames[k], "env", k);
        const std::string b = envs[k];
        int x = 36;
        for (const char* r : {"1", "2", "3", "4", "4a"}) {
            std::string l = std::string("RATE ") + r;
            for (char& c : l) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            knob(x, 330, b + "_rate_" + r, l, "env", k), x += 86;
        }
        knob(x, 330, b + "_loop", "LOOP", "env", k), x += 86;
        knob(x, 330, b + "_repeat", "REPEAT", "env", k), x += 86;
        if (k == 2) knob(x, 330, "amp_env_vca_lvl", "VCA LEVEL", "env", k);
        x = 36;
        if (k == 0)
            for (int pt = 0; pt <= 4; ++pt) {
                knob(x, 432, "mix_env_x_" + n(pt), "X " + n(pt), "env", k), x += 84;
                knob(x, 432, "mix_env_y_" + n(pt), "Y " + n(pt), "env", k), x += 84;
            }
        else
            for (int pt = 0; pt <= (k == 1 ? 4 : 3); ++pt) knob(x, 432, b + "_level_" + n(pt), "LEVEL " + n(pt), "env", k), x += 86;
    }

    // LFO GROUP: 1 / 2 select, shape, rate and amount, and where it goes
    section(920, 280, 600, 260, "LFO GROUP");
    for (int l = 0; l < 2; ++l) {
        const std::string b = "lfo_" + n(l + 1) + "_";
        pick(1090 + 130 * l, 296, l ? "LFO 2" : "LFO 1", "lfo", l);
        knob(936, 330, b + "shape", "SHAPE", "lfo", l);
        knob(1022, 330, b + "rate", "RATE", "lfo", l);
        knob(1108, 330, b + "amount", "AMOUNT", "lfo", l);
        int i = 0;
        for (const Param& p : ps)
            if (p.group == (l ? "LFO 2" : "LFO 1") && p.sw) onOff(1226 + 150 * (i / 5), 340 + 44 * (i % 5), p.id, p.label, "lfo", l), ++i;
    }

    // CHORUS, and the mod wheel
    section(1540, 280, 340, 260, "CHORUS");
    knob(1556, 310, "chorus_sides", "L / R");
    knob(1646, 310, "chorus_rate", "RATE");
    knob(1736, 310, "chorus_depth", "DEPTH");
    text(1556, 424, 300, 20, "MOD WHEEL TO", 13, "print");
    onOff(1574, 470, "mod_wheel_lfo1_amt", "LFO 1");
    onOff(1684, 470, "mod_wheel_lfo2_amt", "LFO 2");
    onOff(1794, 470, "mod_wheel_chorus", "CHO");

    // MODULATION: a source, its amount and its destinations
    section(20, 560, 880, 260, "MODULATION");
    const char* srcs[3] = {"PRESSURE", "VELOCITY", "KEYBOARD"};
    for (int k = 0; k < 3; ++k) {
        pick(240 + 160 * k, 576, srcs[k], "mod", k);
        std::string b = srcs[k];
        for (char& c : b) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        knob(36, 620, b + "_amount", "AMOUNT", "mod", k);
        int i = 0;
        for (const Param& p : ps)
            if (p.group == srcs[k] && p.sw) onOff(180 + 140 * (i % 5), 630 + 52 * (i / 5), p.id, p.label, "mod", k), ++i;
    }

    // VOICE CONTROL and KEYBOARD MODE
    section(920, 560, 400, 260, "VOICE");
    knob(936, 590, "voice_key_mode", "KEY MODE");
    knob(1026, 590, "voice_split_pt", "SPLIT PT");
    knob(1116, 590, "voice_link_prg", "LINK PRG");
    knob(936, 700, "voice_unison", "UNISON");
    knob(1026, 700, "voice_detune", "DETUNE");
    knob(1116, 700, "voice_glide", "GLIDE");
    knob(1206, 700, "voice_delay", "DELAY");

    // ARPEGGIATOR
    section(1340, 560, 540, 260, "ARPEGGIATOR");
    int x = 1352;
    for (const char* id : {"arp_rate", "arp_mode", "arp_scan", "arp_octaves", "arp_repeats", "arp_split"}) {
        std::string l = id + 4;
        for (char& c : l) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        knob(x, 590, id, l), x += 88;
    }
    onOff(1370, 740, "arp_voicing", "POLY");
    onOff(1500, 740, "arp_velocity", "VELOCITY");
    onOff(1630, 740, "arp_rests", "RESTS");
    onOff(1760, 740, "arp_layer", "LAYER");

    std::string o = "    { \"name\": \"PANEL\", \"layout\": \"absolute\", \"design\": [1900, 840], \"cell\": [76, 100], \"background\": \"#0d0d0f\",\n"
                    "      \"theme\": { \"box\": \"#18181b\", \"edge\": \"#2f5fb8\", \"print\": \"#e6e8f0\", \"dim\": \"#8a93ad\", \"accent\": \"#5a9cff\", \"lcd\": \"#03141e\", \"lcdInk\": \"#62e0ff\" },\n"
                    "      \"elements\": [\n";
    for (std::size_t i = 0; i < e.size(); ++i) o += "        " + e[i] + (i + 1 < e.size() ? ",\n" : "\n");
    return o + "      ] }";
}

// The VS's own programs as presets: each a program dump's values, by parameter (the settings
// block is the module's, not the sound's, so a preset leaves it). Named as the VS shows them.
std::string presets(const std::vector<Param>& ps, const char* path)
{
    FILE* f = std::fopen(path, "rb");
    if (!f) {
        std::fprintf(stderr, "vs_ctrlr: no %s, so no presets\n", path);
        return "";
    }
    std::vector<std::uint8_t> d;
    for (int c; (c = std::fgetc(f)) != EOF;) d.push_back(static_cast<std::uint8_t>(c));
    std::fclose(f);
    const int count = provs::Engine::loadVsSysex(d.data(), d.size());
    if (count <= 0) {
        fail("no VS programs in", path);
        return "";
    }
    std::string o = "  \"presets\": [\n";
    for (int i = 0; i < count; ++i) {
        const std::uint8_t* fl = provs::Engine::vsProgram(i);
        std::string name;
        for (int c = 78; c <= 85; ++c) name += provs::kNameChars[fl[c] & 31];
        while (!name.empty() && name.back() == ' ') name.pop_back();
        char head[16];
        std::snprintf(head, sizeof head, "%02d ", i);
        // the program too: the module holds the same bank, so LOAD also switches it there
        o += "    { \"name\": " + q(head + name) + ", \"whole\": false, \"program\": " + std::to_string(i) + ", \"values\": {";
        for (std::size_t k = 0; k < ps.size(); ++k) {
            const Param& p = ps[k];
            const int raw = fl[p.field];
            int v;
            if (p.decode == "s7") v = (raw > 63 ? raw - 128 : raw) + p.arg;
            else if (p.decode == "s8") v = (raw > 127 ? raw - 256 : raw) + p.arg;
            else if (p.decode == "b") v = (raw & p.arg) ? 1 : 0;
            else v = raw - p.arg;
            if (p.id == "chorus_sides") v = raw & p.max;
            v = v < 0 ? 0 : v > p.max ? p.max : v;
            o += std::string(k ? ", " : " ") + q(p.id) + ": " + std::to_string(v);
        }
        o += std::string(" } }") + (i + 1 < count ? ",\n" : "\n");
    }
    return o + "  ],\n";
}

}  // namespace

int main(int argc, char** argv)
{
    const char* outJson = argc > 1 ? argv[1] : "../../../brain/ctrlr6/prophet-vs/prophet-vs.json";
    const char* outVector = argc > 2 ? argv[2] : "../../../brain/test/prophet-vs-dump.txt";
    const char* bank = argc > 3 ? argv[3] : "../roms/VS factory programs.syx";
    provs::Engine::resetVsBank();
    const std::uint8_t* init = provs::Engine::vsProgram(-1);

    const std::vector<Param> ps = vsParams(init);
    checkPositions(ps);
    checkReverse(ps);
    const auto map = dumpMap();
    const std::vector<Setting> ss = settings();

    std::string j = "{\n  \"format\": \"ctrlr6\", \"version\": 1,\n";
    j += "  \"_generated\": \"by limbs/prophet/tools/vs_ctrlr.cpp from upstream PicoFaceVS's vs_params.cpp - edit that, not this\",\n";
    j += "  \"device\": { \"id\": \"prophet-vs\", \"name\": \"Prophet VS\", \"manufacturer\": \"Sequential Circuits (twonk RP2350 module)\",\n";
    j += "              \"model\": \"Prophet VS (PicoFaceVS engine)\", \"channel\": 1, \"programs\": 100, \"banks\": 2, \"bankCc\": 32,\n";
    j += "              \"port\": \"prophet\" },\n";
    j += "  \"midi\": { \"parameters\": [\n";
    std::vector<std::string> lines;
    for (const Param& p : ps) {
        std::string l = "    { \"id\": " + q(p.id) + ", \"name\": " + q(p.name) + ", \"type\": \"sysex\", \"number\": " + std::to_string(p.number) +
                        ", \"min\": 0, \"max\": " + std::to_string(p.max) + ", \"default\": " + std::to_string(p.def);
        if (p.center >= 0) l += ", \"center\": " + std::to_string(p.center);
        if (!p.options.empty()) l += ", \"options\": " + list(p.options);
        if (!p.display.empty()) l += ", \"display\": " + q(p.display);
        l += ", \"script\": " + q(p.script) + " }";
        lines.push_back(l);
    }
    for (const Setting& s : ss) {
        std::string l = "    { \"id\": " + q(s.id) + ", \"name\": " + q(s.name) + ", \"type\": \"nrpn\", \"number\": " + std::to_string(16 * 128 + s.n) +
                        ", \"min\": " + std::to_string(s.min) + ", \"max\": " + std::to_string(s.max) + ", \"default\": " + std::to_string(s.def) +
                        ", \"group\": \"SETUP\"";
        if (s.center >= 0) l += ", \"center\": " + std::to_string(s.center);
        if (!s.options.empty()) l += ", \"options\": " + list(s.options);
        if (!s.display.empty()) l += ", \"display\": " + q(s.display);
        lines.push_back(l + " }");
    }
    for (std::size_t i = 0; i < lines.size(); ++i) j += lines[i] + (i + 1 < lines.size() ? ",\n" : "\n");
    j += "  ] },\n";

    j += "  \"ui\": {\n    \"targets\": [ { \"name\": \"desktop\", \"width\": 1920, \"height\": 1080, \"capabilities\": [\"mouse\"] } ],\n";
    j += "    \"resources\": { \"icon\": \"icon.svg\" },\n    \"keyboard\": true,\n    \"pages\": [\n";
    j += panelPage(ps) + ",\n";
    j += page(ps, "OSC / FILTER", {{"OSC", 1.9}, {"FILTER", 0.6}, {"CHORUS", 0.7}, {"VOICE", 1.1}}) + ",\n";
    j += page(ps, "ENVELOPES", {{"FILTER ENV", 1.0}, {"AMP ENV", 1.0}, {"MIX ENV", 1.2}}) + ",\n";
    j += page(ps, "LFO", {{"LFO 1", 1.0}, {"LFO 2", 1.0}, {"MOD WHEEL", 0.5}}) + ",\n";
    j += page(ps, "MOD", {{"PRESSURE", 1.4}, {"VELOCITY", 0.8}, {"KEYBOARD", 0.7}, {"FILT ENV MOD", 0.5}}) + ",\n";
    j += page(ps, "ARP / PAN", {{"ARP", 1.2}, {"PAN", 1.0}}) + ",\n";
    j += setupPage(ss) + "\n";
    j += "    ]\n  },\n";
    j += "  \"vars\": { \"slot\": 0, \"compare\": 0, \"armed\": 0, \"osc\": 0, \"env\": 0, \"lfo\": 0, \"mod\": 0 },\n";
    j += "  \"hooks\": {\n";
    j += "    \"lib\": " + q(lib(ps, map)) + ",\n";
    // on load: the module sends what changes on it (parameters, and the edit buffer at each
    // program change), and the panel asks for what it plays now
    j += "    \"onLoad\": " + q("vsSetting(10, 3)\nvsRequest()") + ",\n";
    j += "    \"onSysex\": " +
         q("if #bytes ~= 169 or bytes[2] ~= 0x01 or bytes[3] ~= 0x0A or bytes[4] > 99 then return end\n"
           "local name = vsLoad(bytes)\nparam.update('program', bytes[4])\nui.display(1, string.format('%02d %s', bytes[4], name))") +
         ",\n";
    // an edit on the module's touch panel, as the slider position it sends
    j += "    \"onNrpn\": " +
         q("local p = VS_NUM[bytes[1] * 128 + bytes[2]]\nif not p then return end\n"
           "param.update(p[1], (((bytes[3] << 1) | (bytes[4] >> 6)) * p[2]) // 256)") +
         ",\n";
    j += "    \"onVar\": { \"compare\": " + q("vsSetting(21, value)") + " }\n";
    j += "  }\n}\n";

    // the test vector: a program with every field set to something, its dump, and what each
    // parameter must read from it
    std::uint8_t fields[provs::Engine::kVsFields];
    std::mt19937 rng(1985);
    for (int f = 0; f < provs::Engine::kVsFields; ++f)
        fields[f] = static_cast<std::uint8_t>(rng() & ((1u << provs::Engine::vsFieldBits(f)) - 1));
    // keep every value in range, so the panel reads it as is
    for (int i = 0; i < vs::paramCount(); ++i) {
        const vs::ParamDef& d = vs::param(i);
        if (d.kind == vs::Kind::Blank || d.kind == vs::Kind::Bit) continue;
        const int n = d.max - d.min + 1;
        const int v = d.min + static_cast<int>(rng() % static_cast<unsigned>(n));
        fields[d.field] = static_cast<std::uint8_t>(d.kind == vs::Kind::Signed7 ? v & 0x7F : v & 0xFF);
    }
    std::uint8_t dump[provs::Engine::kVsDumpBytes];
    provs::Engine::dumpVsProgram(fields, 42, dump);
    std::string v;
    for (const std::uint8_t b : dump) {
        char h[4];
        std::snprintf(h, sizeof h, "%02X ", b);
        v += h;
    }
    v += "\n";
    for (const Param& p : ps) {
        int want;
        if (p.id == "chorus_sides") want = fields[66] & p.max;
        else {
            const vs::ParamDef* d = nullptr;
            for (int i = 0; i < vs::paramCount() && !d; ++i)
                if (slug(std::string(vs::groupName(vs::groupOf(i))) + " " + (vs::param(i).name ? vs::param(i).name : "")) == p.id) d = &vs::param(i);
            want = fieldValue(*d, fields) - d->min;
        }
        v += p.id + " " + std::to_string(want) + " " + std::to_string(p.number) + " " + std::to_string(p.max + 1) + "\n";
    }

    // last: reading the bank changes the engine's
    const std::string pre = presets(ps, bank);
    j.insert(j.find("  \"ui\": {"), pre);

    if (failures) {
        std::fprintf(stderr, "vs_ctrlr: %d check(s) failed, nothing written\n", failures);
        return 1;
    }
    for (const auto& [path, text] : {std::pair<const char*, const std::string*>{outJson, &j}, {outVector, &v}}) {
        FILE* f = std::fopen(path, "wb");
        if (!f) { std::perror(path); return 1; }
        std::fwrite(text->data(), 1, text->size(), f);
        std::fclose(f);
    }
    std::printf("vs_ctrlr: %zu VS parameters, %zu settings -> %s, %s\n", ps.size(), ss.size(), outJson, outVector);
    return 0;
}
