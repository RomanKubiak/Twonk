#include "CellUi.hpp"
#include "UI/Widgets/Typing.hpp"

extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

#include <elf.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>

/// @file CellUi.cpp
/// @brief A cell's panel, its sections and its Lua; see CellUi.hpp.

namespace cellui {

bool readSections(const std::string& path, Sections& out, std::string& error)
{
    out = {};
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        error = path + ": cannot read";
        return false;
    }
    const auto readAt = [&](std::uint64_t at, void* to, std::size_t size) {
        f.seekg(static_cast<std::streamoff>(at));
        f.read(static_cast<char*>(to), static_cast<std::streamsize>(size));
        return static_cast<bool>(f);
    };
    Elf64_Ehdr eh{};
    if (!readAt(0, &eh, sizeof eh) || std::memcmp(eh.e_ident, ELFMAG, SELFMAG) != 0 || eh.e_ident[EI_CLASS] != ELFCLASS64 ||
        eh.e_ident[EI_DATA] != ELFDATA2LSB || eh.e_shentsize != sizeof(Elf64_Shdr) || eh.e_shstrndx >= eh.e_shnum) {
        error = path + ": not a 64-bit little-endian ELF program";
        return false;
    }
    std::vector<Elf64_Shdr> sh(eh.e_shnum);
    if (!readAt(eh.e_shoff, sh.data(), sh.size() * sizeof(Elf64_Shdr))) {
        error = path + ": its section headers cannot be read";
        return false;
    }
    const Elf64_Shdr& names = sh[eh.e_shstrndx];
    std::string strings(names.sh_size, '\0');
    if (!readAt(names.sh_offset, strings.data(), strings.size())) {
        error = path + ": its section names cannot be read";
        return false;
    }
    constexpr std::uint64_t biggest = 1 << 20;   // a panel is a few kB
    for (const Elf64_Shdr& s : sh) {
        if (s.sh_name >= strings.size() || s.sh_type == SHT_NOBITS)
            continue;
        const char* name = strings.c_str() + s.sh_name;
        std::string* to = std::strcmp(name, ".twonk.ui") == 0 ? &out.json : std::strcmp(name, ".twonk.lua") == 0 ? &out.lua
                         : std::strcmp(name, ".twonk.presets") == 0 ? &out.presets : nullptr;
        if (!to)
            continue;
        if (s.sh_size > biggest) {
            error = path + ": " + name + " is bigger than 1 MiB";
            return false;
        }
        to->resize(s.sh_size);
        if (!readAt(s.sh_offset, to->data(), to->size())) {
            error = path + ": " + name + " cannot be read";
            return false;
        }
    }
    return true;
}

}  // namespace cellui

namespace {

constexpr std::size_t drawLimit = 16384;       ///< Things on a canvas in one frame: a rack full of modules is some thousands.
constexpr int instructionLimit = 2000000;   ///< What one call of a script may run (as libctrlr's).
constexpr const char* selfKey = "twonk.cellui";

void tooLong(lua_State* L, lua_Debug*) { luaL_error(L, "the script ran too long and was stopped"); }

const char* const widgetNames[cell::widgetCount] = {"knob", "slider", "list", "radio", "button", "toggle", "combo"};

int widgetByName(const std::string& name)
{
    for (std::uint32_t w = 0; w < cell::widgetCount; ++w)
        if (name == widgetNames[w])
            return static_cast<int>(w);
    // ctrlr's names for the same things
    if (name == "choice") return cell::list;
    if (name == "switch") return cell::toggle;
    if (name == "key") return cell::button;
    return -1;
}

/// @brief "#rrggbb", "#rrggbbaa" or a theme's name ("ink", "dim", "accent", "panel", "well"),
///        and a few plain ones.
CellUi::Colour colourOf(const std::string& s)
{
    CellUi::Colour c;
    if (s.empty() || s == "ink") return c;
    if (s == "dim") { c.theme = CellUi::Colour::dim; return c; }
    if (s == "accent") { c.theme = CellUi::Colour::accent; return c; }
    if (s == "panel") { c.theme = CellUi::Colour::panel; return c; }
    if (s == "well") { c.theme = CellUi::Colour::well; return c; }
    c.theme = CellUi::Colour::literal;
    const auto hex = [&](const std::string& digits) {
        char* end = nullptr;
        const unsigned long v = std::strtoul(digits.c_str(), &end, 16);
        return end && *end == 0 ? static_cast<std::uint32_t>(v) : 0u;
    };
    if (s == "red") c.rgba = 0xE23A28FF;
    else if (s == "green") c.rgba = 0x3CC864FF;
    else if (s == "amber") c.rgba = 0xF0A020FF;
    else if (s == "blue") c.rgba = 0x3C82E6FF;
    else if (s.size() == 7 && s[0] == '#') c.rgba = (hex(s.substr(1)) << 8) | 0xFF;
    else if (s.size() == 9 && s[0] == '#') c.rgba = hex(s.substr(1));
    else c.theme = CellUi::Colour::ink;
    return c;
}

}  // namespace

/// @brief The Lua functions of a cell's panel (a friend of CellUi).
struct CellUiLua {
    static CellUi& self(lua_State* L)
    {
        lua_getfield(L, LUA_REGISTRYINDEX, selfKey);
        auto* ui = static_cast<CellUi*>(lua_touserdata(L, -1));
        lua_pop(L, 1);
        return *ui;
    }
    static int param(lua_State* L, int at)
    {
        const char* id = luaL_checkstring(L, at);
        const int index = self(L).find(id);
        if (index < 0) luaL_error(L, "no parameter %s", id);
        return index;
    }

    // param.*
    static int paramGet(lua_State* L)
    {
        lua_pushnumber(L, self(L).host.value(param(L, 1)));
        return 1;
    }
    static int paramSet(lua_State* L)
    {
        const int index = param(L, 1);
        self(L).host.setValue(index, static_cast<float>(luaL_checknumber(L, 2)));
        return 0;
    }
    static int paramText(lua_State* L)
    {
        lua_pushstring(L, self(L).host.text(param(L, 1)).c_str());
        return 1;
    }
    static int paramAt(lua_State* L)
    {
        lua_pushnumber(L, self(L).host.stands(param(L, 1)));
        return 1;
    }
    static int paramList(lua_State* L)
    {
        const cell::Descriptor& d = self(L).desc;
        lua_createtable(L, static_cast<int>(d.paramCount), 0);
        for (std::uint32_t i = 0; i < d.paramCount; ++i) {
            lua_pushstring(L, d.params[i].id);
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        return 1;
    }
    static int paramInfo(lua_State* L)
    {
        const cell::ParamInfo& p = self(L).desc.params[param(L, 1)];
        lua_newtable(L);
        lua_pushstring(L, p.label), lua_setfield(L, -2, "label");
        lua_pushstring(L, p.group), lua_setfield(L, -2, "group");
        lua_pushstring(L, p.kind == cell::option ? "option" : "real"), lua_setfield(L, -2, "kind");
        lua_pushstring(L, widgetNames[std::min<std::uint32_t>(p.widget, cell::widgetCount - 1)]), lua_setfield(L, -2, "widget");
        lua_pushnumber(L, p.min), lua_setfield(L, -2, "min");
        lua_pushnumber(L, p.max), lua_setfield(L, -2, "max");
        lua_pushnumber(L, p.def), lua_setfield(L, -2, "default");
        lua_pushboolean(L, p.follows != 0), lua_setfield(L, -2, "follows");
        if (const std::ptrdiff_t at = &p - self(L).desc.params; (self(L).desc.midiIn & cell::midiKnobs) && at <= cell::lastKnob - cell::firstKnob)
            lua_pushinteger(L, cell::firstKnob + at), lua_setfield(L, -2, "controller");   // the control change that turns it
        lua_createtable(L, static_cast<int>(p.options), 0);
        for (std::uint32_t o = 0; o < p.options && o < static_cast<std::uint32_t>(cell::maxOptions); ++o) {
            lua_pushstring(L, p.optionNames[o]);
            lua_rawseti(L, -2, static_cast<lua_Integer>(o) + 1);
        }
        lua_setfield(L, -2, "options");
        return 1;
    }

    // meter.get
    static int meterGet(lua_State* L)
    {
        const char* id = luaL_checkstring(L, 1);
        const int index = self(L).findMeter(id);
        if (index < 0) return luaL_error(L, "no meter %s", id);
        lua_pushnumber(L, self(L).host.meter(index));
        return 1;
    }

    static int traceGet(lua_State* L)   // n from 1, the table it had last time: filled again and returned; nil for none yet
    {
        const lua_Integer which = luaL_checkinteger(L, 1);
        float points[cell::tracePoints];
        const int n = self(L).host.trace(static_cast<int>(std::clamp<lua_Integer>(which, 0, 1000)) - 1, points, cell::tracePoints);
        if (n < 0) {
            lua_settop(L, 2);
            return 1;   // it is being written: what was there
        }
        if (n == 0) return 0;
        if (lua_istable(L, 2)) lua_settop(L, 2);
        else lua_createtable(L, n, 0);
        for (int i = 0; i < n; ++i) lua_pushnumber(L, points[i]), lua_rawseti(L, -2, i + 1);
        return 1;
    }

    // mine.*: the user's presets for this program
    static int mineVersion(lua_State* L)
    {
        lua_pushinteger(L, static_cast<lua_Integer>(self(L).host.presetsVersion()));
        return 1;
    }
    static int mineList(lua_State* L)
    {
        const std::vector<CellUi::Host::Preset> all = self(L).host.presets();
        lua_createtable(L, static_cast<int>(all.size()), 0);
        for (std::size_t i = 0; i < all.size(); ++i) {
            lua_createtable(L, 0, 2);
            lua_pushstring(L, all[i].name.c_str()), lua_setfield(L, -2, "name");
            lua_createtable(L, 0, static_cast<int>(all[i].values.size()));
            for (const auto& [id, value] : all[i].values) lua_pushnumber(L, value), lua_setfield(L, -2, id.c_str());
            lua_setfield(L, -2, "values");
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        return 1;
    }
    static int mineSave(lua_State* L)   // name, {id = value}
    {
        luaL_checktype(L, 1, LUA_TSTRING);
        luaL_checktype(L, 2, LUA_TTABLE);
        lua_settop(L, 2);
        CellUi& ui = self(L);   // no Lua error can be raised from here on: the strings below are C++'s
        std::vector<std::pair<std::string, float>> values;
        for (lua_pushnil(L); lua_next(L, 2) != 0; lua_pop(L, 1))
            if (lua_type(L, -2) == LUA_TSTRING && lua_type(L, -1) == LUA_TNUMBER)
                if (const char* id = lua_tostring(L, -2); ui.find(id) >= 0) values.emplace_back(id, static_cast<float>(lua_tonumber(L, -1)));
        std::sort(values.begin(), values.end());
        std::string name = lua_tostring(L, 1);
        for (char& c : name)
            if (static_cast<unsigned char>(c) < 32) c = ' ';
        if (name.size() > 32) name.resize(32);
        lua_pushboolean(L, ui.host.savePreset(name, std::move(values)));
        return 1;
    }
    static int mineRemove(lua_State* L)
    {
        self(L).host.removePreset(luaL_checkstring(L, 1));
        return 0;
    }

    // ui.*
    static int uiShow(lua_State* L)
    {
        self(L).hidden[luaL_checkstring(L, 1)] = !(lua_isnone(L, 2) || lua_toboolean(L, 2));
        return 0;
    }
    static int uiDim(lua_State* L)
    {
        self(L).greyed[luaL_checkstring(L, 1)] = lua_isnone(L, 2) || lua_toboolean(L, 2);
        return 0;
    }
    static int uiLabel(lua_State* L)
    {
        self(L).labels[luaL_checkstring(L, 1)] = luaL_checkstring(L, 2);
        return 0;
    }
    static int uiGet(lua_State* L)
    {
        lua_pushinteger(L, self(L).var(luaL_checkstring(L, 1)));
        return 1;
    }
    static int uiSet(lua_State* L)
    {
        self(L).setVar(luaL_checkstring(L, 1), static_cast<int>(luaL_checkinteger(L, 2)));
        return 0;
    }
    static int uiPage(lua_State* L)
    {
        CellUi& ui = self(L);
        if (lua_isnumber(L, 1)) {
            ui.setPage(static_cast<int>(lua_tointeger(L, 1)) - 1);
            return 0;
        }
        const char* name = luaL_checkstring(L, 1);
        const auto& pages = ui.pages();
        for (std::size_t p = 0; p < pages.size(); ++p)
            if (pages[p].name == name) ui.setPage(static_cast<int>(p));
        return 0;
    }

    // core.*
    static int coreGet(lua_State* L)
    {
        float v = 0;
        if (self(L).host.coreValue(luaL_checkstring(L, 1), v)) lua_pushnumber(L, v);
        else lua_pushnil(L);
        return 1;
    }
    static int coreSet(lua_State* L)
    {
        const char* id = luaL_checkstring(L, 1);
        if (!self(L).host.setCoreValue(id, static_cast<float>(luaL_checknumber(L, 2))))
            return luaL_error(L, "%s is not this slot's", id);
        return 0;
    }
    static int coreTempo(lua_State* L)
    {
        lua_pushnumber(L, self(L).host.tempo());
        return 1;
    }
    static int coreBeat(lua_State* L)
    {
        lua_pushnumber(L, self(L).host.beat());
        return 1;
    }
    static int coreRunning(lua_State* L)
    {
        lua_pushboolean(L, self(L).host.running());
        return 1;
    }
    static int corePlay(lua_State* L)
    {
        const lua_Number note = luaL_checknumber(L, 1), velocity = luaL_optnumber(L, 2, 100);
        if (note >= 0 && note <= 127 && velocity >= 1 && velocity <= 127) self(L).host.play(static_cast<int>(note), static_cast<int>(velocity));
        return 0;
    }
    static int coreKeys(lua_State* L)
    {
        luaL_checktype(L, 1, LUA_TTABLE);
        const int velocity = static_cast<int>(std::clamp(luaL_optnumber(L, 2, 100), lua_Number{1}, lua_Number{127}));
        std::bitset<128> want;
        for (lua_Integer i = 1, n = static_cast<lua_Integer>(lua_rawlen(L, 1)); i <= n; ++i) {
            lua_rawgeti(L, 1, i);
            const lua_Number note = lua_tonumber(L, -1);
            lua_pop(L, 1);
            if (note >= 0 && note <= 127) want.set(static_cast<std::size_t>(note));
        }
        self(L).hold(want, velocity);
        return 0;
    }
    static int coreChoices(lua_State* L)   // {{value, name}, ...}
    {
        const std::vector<std::pair<int, std::string>> all = self(L).host.choices(luaL_checkstring(L, 1));
        lua_createtable(L, static_cast<int>(all.size()), 0);
        for (std::size_t i = 0; i < all.size(); ++i) {
            lua_createtable(L, 2, 0);
            lua_pushinteger(L, all[i].first), lua_rawseti(L, -2, 1);
            lua_pushstring(L, all[i].second.c_str()), lua_rawseti(L, -2, 2);
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        return 1;
    }
    static int coreUnder(lua_State* L)
    {
        lua_pushboolean(L, self(L).keysUnder);
        return 1;
    }
    static int coreSlot(lua_State* L)
    {
        lua_pushstring(L, self(L).host.slot().c_str());
        return 1;
    }
    static int coreLog(lua_State* L)
    {
        std::fprintf(stderr, "cell %s: %s\n", self(L).host.slot().c_str(), luaL_checkstring(L, 1));
        return 0;
    }

    // draw.*: what is drawn goes into the list draw() returns
    static std::string field(lua_State* L, int at, const char* key, const char* fallback)
    {
        if (!lua_istable(L, at)) return fallback;
        lua_getfield(L, at, key);
        std::string s = lua_isstring(L, -1) ? lua_tostring(L, -1) : fallback;
        lua_pop(L, 1);
        return s;
    }
    static float number(lua_State* L, int at, const char* key, float fallback)
    {
        if (!lua_istable(L, at)) return fallback;
        lua_getfield(L, at, key);
        const float v = lua_isnumber(L, -1) ? static_cast<float>(lua_tonumber(L, -1)) : fallback;
        lua_pop(L, 1);
        return v;
    }
    static bool flag(lua_State* L, int at, const char* key)
    {
        if (!lua_istable(L, at)) return false;
        lua_getfield(L, at, key);
        const bool v = lua_toboolean(L, -1);
        lua_pop(L, 1);
        return v;
    }
    static float n(lua_State* L, int at) { return static_cast<float>(luaL_checknumber(L, at)); }
    static CellUi::Command& add(lua_State* L, CellUi::Command::Kind kind, int options)
    {
        CellUi& ui = self(L);
        if (++ui.things > drawLimit) luaL_error(L, "too much drawn (16384 things)");
        ui.commands.emplace_back();
        CellUi::Command& c = ui.commands.back();
        c.kind = kind;
        c.colour = colourOf(field(L, options, "colour", ""));
        c.thick = number(L, options, "thick", 1.0f);
        c.glow = number(L, options, "glow", 0.0f);
        c.fill = flag(L, options, "fill");
        return c;
    }
    static int drawKeep(lua_State* L)   // key, fn: what fn draws, drawn again without calling it while the key is known
    {
        CellUi& ui = self(L);
        luaL_checktype(L, 1, LUA_TSTRING);
        luaL_checktype(L, 2, LUA_TFUNCTION);
        lua_settop(L, 2);
        lua_pushvalue(L, 1);
        lua_pushstring(L, ui.canvasKey.c_str());
        lua_concat(L, 2);   // the key stays Lua's: an error must not pass over a std::string
        const auto show = [&](const std::shared_ptr<CellUi::Kept>& k) {
            ui.commands.emplace_back();
            ui.commands.back().kind = CellUi::Command::Kind::kept, ui.commands.back().kept = k;
        };
        if (const auto known = ui.kept.find(lua_tostring(L, 3)); known != ui.kept.end()) {
            if (ui.things + known->second->things > drawLimit) luaL_error(L, "too much drawn (16384 things)");
            ui.things += known->second->things;
            show(known->second);
            return 0;
        }
        const std::size_t from = ui.commands.size(), before = ui.things;
        lua_pushvalue(L, 2);
        lua_call(L, 0, 0);
        const auto fresh = std::make_shared<CellUi::Kept>();
        const auto first = ui.commands.begin() + static_cast<std::ptrdiff_t>(from);
        fresh->list.assign(std::make_move_iterator(first), std::make_move_iterator(ui.commands.end()));
        fresh->things = ui.things - before;
        ui.commands.erase(first, ui.commands.end());
        if (ui.kept.size() >= 400) ui.kept.clear();   // keys that change all the time: begun again
        ui.kept[lua_tostring(L, 3)] = fresh;
        show(fresh);
        return 0;
    }
    static int drawRect(lua_State* L)
    {
        CellUi::Command& c = add(L, CellUi::Command::Kind::rect, 5);
        c.x = n(L, 1), c.y = n(L, 2), c.w = n(L, 3), c.h = n(L, 4);
        c.round = number(L, 5, "round", 0.0f);
        return 0;
    }
    static int drawLine(lua_State* L)
    {
        CellUi::Command& c = add(L, CellUi::Command::Kind::line, 5);
        c.x = n(L, 1), c.y = n(L, 2), c.w = n(L, 3), c.h = n(L, 4);
        return 0;
    }
    static int drawPath(lua_State* L)   // {x1, y1, x2, y2, ...}
    {
        luaL_checktype(L, 1, LUA_TTABLE);
        const lua_Integer count = std::min<lua_Integer>(static_cast<lua_Integer>(lua_rawlen(L, 1)), 2048);
        CellUi::Command& c = add(L, CellUi::Command::Kind::path, 2);
        c.points.reserve(static_cast<std::size_t>(count));
        const float scale = number(L, 2, "scale", 1.0f), from[2] = {number(L, 2, "x", 0.0f), number(L, 2, "y", 0.0f)};   // where the points' 0, 0 is, and how large they are
        for (lua_Integer i = 1; i + 1 <= count; i += 2)
            for (lua_Integer k = 0; k < 2; ++k) {
                lua_rawgeti(L, 1, i + k);
                c.points.push_back(from[k] + scale * static_cast<float>(lua_tonumber(L, -1)));
                lua_pop(L, 1);
            }
        c.base = number(L, 2, "base", -1.0f);
        const std::string shade = field(L, 2, "shade", "");
        if (!shade.empty()) c.band = colourOf(shade);
        return 0;
    }
    static int drawCircle(lua_State* L)
    {
        CellUi::Command& c = add(L, CellUi::Command::Kind::circle, 4);
        c.x = n(L, 1), c.y = n(L, 2), c.w = n(L, 3);
        return 0;
    }
    static int drawText(lua_State* L)
    {
        const char* text = luaL_checkstring(L, 1);
        CellUi::Command& c = add(L, CellUi::Command::Kind::text, 4);
        c.text = text;
        c.x = n(L, 2), c.y = n(L, 3);
        c.w = number(L, 4, "w", 0.0f);
        c.h = number(L, 4, "h", 0.0f);
        c.size = number(L, 4, "size", 0.0f);
        const std::string align = field(L, 4, "align", "left");
        c.align = align == "center" || align == "centre" ? 1 : align == "right" ? 2 : 0;
        return 0;
    }
    static int drawPixels(lua_State* L)
    {
        const char* rows = luaL_checkstring(L, 1);
        CellUi::Command& c = add(L, CellUi::Command::Kind::pixels, 5);
        c.text = rows;
        c.x = n(L, 2), c.y = n(L, 3), c.size = n(L, 4);
        return 0;
    }
    static int drawWidget(lua_State* L)
    {
        const int index = param(L, 1);
        CellUi::Command& c = add(L, CellUi::Command::Kind::widget, 6);
        c.index = index;
        c.x = n(L, 2), c.y = n(L, 3), c.w = n(L, 4), c.h = n(L, 5);
        c.widget = widgetByName(field(L, 6, "widget", ""));
        c.text = field(L, 6, "label", "");
        c.dark = flag(L, 6, "dark");
        return 0;
    }
    static int drawKnob(lua_State* L)   // centre and radius, as a circle
    {
        const int index = param(L, 1);
        CellUi::Command& c = add(L, CellUi::Command::Kind::knob, 5);
        c.index = index;
        c.x = n(L, 2), c.y = n(L, 3), c.w = n(L, 4);
        const std::string band = field(L, 5, "band", ""), cap = field(L, 5, "cap", "");
        if (!band.empty()) c.band = colourOf(band);
        if (!cap.empty()) c.cap = colourOf(cap);
        return 0;
    }
    static int drawMeter(lua_State* L)
    {
        const char* id = luaL_checkstring(L, 1);
        const int index = self(L).findMeter(id);
        if (index < 0) return luaL_error(L, "no meter %s", id);
        CellUi::Command& c = add(L, CellUi::Command::Kind::meter, 6);
        c.index = index;
        c.x = n(L, 2), c.y = n(L, 3), c.w = n(L, 4), c.h = n(L, 5);
        c.text = field(L, 6, "label", id);   // "" for none
        c.dark = flag(L, 6, "dark");
        return 0;
    }
    static int drawButton(lua_State* L)
    {
        const char* label = luaL_checkstring(L, 1);
        CellUi::Command& c = add(L, CellUi::Command::Kind::button, 6);
        c.text = label;
        c.x = n(L, 2), c.y = n(L, 3), c.w = n(L, 4), c.h = n(L, 5);
        c.lit = flag(L, 6, "lit");
        const CellUi::Pointer& p = self(L).pointer;
        lua_pushboolean(L, p.pressed && p.x >= c.x && p.x < c.x + c.w && p.y >= c.y && p.y < c.y + c.h);   // tapped
        return 1;
    }
    static int drawPointer(lua_State* L)
    {
        const CellUi::Pointer& p = self(L).pointer;
        if (!p.inside) {
            lua_pushnil(L);
            return 1;
        }
        lua_pushnumber(L, p.x);
        lua_pushnumber(L, p.y);
        lua_pushboolean(L, p.down);
        lua_pushboolean(L, p.pressed);
        return 4;
    }
    static int drawFingers(lua_State* L)
    {
        const CellUi::Pointer& p = self(L).pointer;
        lua_newtable(L);
        lua_Integer n = 0;
        const auto put = [&](float x, float y) { lua_pushnumber(L, x), lua_rawseti(L, -2, ++n), lua_pushnumber(L, y), lua_rawseti(L, -2, ++n); };
        for (const CellUi::Pointer::Other& o : p.others) put(o.x, o.y);
        return 1;
    }
    static int drawTyped(lua_State* L)   // what a computer's keyboard wrote since the last frame
    {
        std::string all;
        using widgets::typing::Key;
        for (const Key& k : widgets::typing::take())
            all += k.kind == Key::text ? k.letters : k.kind == Key::back ? "\b" : k.kind == Key::enter ? "\n" : k.kind == Key::escape ? "\x1b" : "";
        lua_pushlstring(L, all.data(), all.size());
        return 1;
    }
    static int drawTouches(lua_State* L)   // every finger that holds, draw.pointer's first
    {
        const CellUi::Pointer& p = self(L).pointer;
        lua_newtable(L);
        lua_Integer n = 0;
        const auto put = [&](long long id, float x, float y, bool pressed) {
            lua_pushinteger(L, static_cast<lua_Integer>(id)), lua_rawseti(L, -2, ++n);
            lua_pushnumber(L, x), lua_rawseti(L, -2, ++n);
            lua_pushnumber(L, y), lua_rawseti(L, -2, ++n);
            lua_pushboolean(L, pressed), lua_rawseti(L, -2, ++n);
        };
        if (p.inside && p.down) put(p.id, p.x, p.y, p.pressed);
        for (const CellUi::Pointer::Other& o : p.others) put(o.id, o.x, o.y, o.pressed);
        return 1;
    }
};

/// @brief folder.*: a panel that is in parts, each in a folder of its own that the user can write (the 99E's modules).
///        What it reads is below `<the cells>/<the cell's name>` and nowhere else.
struct CellUiFolder {
    static constexpr std::size_t most = 1u << 20;     ///< The largest file read.
    static constexpr int share = 300000;              ///< What one call of folder.guard may run.
    static CellUi& self(lua_State* L) { return CellUiLua::self(L); }
    static bool good(const std::string& name) { return !name.empty() && name.size() < 100 && name[0] != '/' && name.find("..") == std::string::npos && name.find('\\') == std::string::npos; }
    static std::string root(CellUi& ui)
    {
        if (const char* dir = std::getenv("TWONK_MODULES"); dir && *dir) return dir;
        const std::string cells = ui.host.folder();
        return cells.empty() ? std::string() : cells + "/" + ui.desc.name;
    }
    static std::string made(CellUi& ui)
    {
        if (const char* dir = std::getenv("TWONK_MODULES_BUILT"); dir && *dir) return dir;
        const std::string cells = ui.host.folder();
        return cells.empty() ? std::string() : cells + "/../modules.built";
    }
    /// @brief Folder @p name: the user's, or the one that comes with the cell. "" for none.
    static std::string dir(CellUi& ui, const std::string& name)
    {
        const std::string at = root(ui);
        std::error_code ec;
        if (at.empty() || !good(name)) return "";
        for (const std::string& d : {at + "/" + name, at + "-examples/" + name})
            if (std::filesystem::is_regular_file(d + "/processor.dsp", ec)) return d;
        return "";
    }
    static long long stampOf(const std::string& file)
    {
        std::error_code ec;
        const auto when = std::filesystem::last_write_time(file, ec);
        return ec ? 0 : static_cast<long long>(when.time_since_epoch().count());
    }
    static bool read(const std::string& file, std::string& to)
    {
        std::error_code ec;
        const auto size = std::filesystem::file_size(file, ec);
        if (ec || size > most) return false;
        std::ifstream f(file, std::ios::binary);
        to.assign(std::istreambuf_iterator<char>(f), {});
        return !f.bad();
    }
    /// @brief The path of file @p at of the folder named by the argument before it, "" where there is none.
    static std::string fileAt(lua_State* L, int at)
    {
        const std::string file = luaL_checkstring(L, at), d = dir(self(L), luaL_checkstring(L, at - 1));
        return d.empty() || !good(file) ? "" : d + "/" + file;
    }
    /// @brief Run the function below its @p args arguments, a while at most: what pcall leaves.
    static int guarded(lua_State* L, int args)
    {
        lua_sethook(L, tooLong, LUA_MASKCOUNT, share);
        const int r = lua_pcall(L, args, 1, 0);
        lua_sethook(L, tooLong, LUA_MASKCOUNT, instructionLimit);
        return r;
    }
    static int answer(lua_State* L, int r)   // the value; or nil and what is wrong
    {
        if (r == LUA_OK) return 1;
        lua_pushnil(L), lua_insert(L, -2);
        return 2;
    }
    static int stamp(lua_State* L)   // name: another number when its panel, or what the cell has made of it, has changed
    {
        CellUi& ui = self(L);
        const std::string name = luaL_checkstring(L, 1), d = dir(ui, name);
        lua_pushinteger(L, static_cast<lua_Integer>(static_cast<std::uint64_t>(good(name) ? stampOf(made(ui) + "/" + name + ".lua") : 0) * 31u + static_cast<std::uint64_t>(d.empty() ? 0 : stampOf(d + "/panel.lua"))));
        return 1;
    }
    static int load(lua_State* L, const std::string& code, const char* name)   // the chunk, its globals the table on the top
    {
        const int env = lua_gettop(L);
        if (luaL_loadbufferx(L, code.data(), code.size(), name, "t") != LUA_OK) return answer(L, LUA_ERRSYNTAX);
        lua_pushvalue(L, env);
        lua_setupvalue(L, -2, 1);
        return answer(L, guarded(L, 0));
    }
    static int table(lua_State* L)   // name: the table the cell has written for it
    {
        CellUi& ui = self(L);
        const std::string name = luaL_checkstring(L, 1);
        std::string code;
        if (!good(name) || !read(made(ui) + "/" + name + ".lua", code)) return 0;
        lua_newtable(L);
        return load(L, code, "=table");
    }
    static int run(lua_State* L)   // name, file, globals: what the script gives back, or nil and what is wrong
    {
        luaL_checktype(L, 3, LUA_TTABLE);
        lua_settop(L, 3);
        std::string code;
        if (const std::string f = fileAt(L, 2); f.empty() || !read(f, code)) return 0;
        lua_pushfstring(L, "=%s", lua_tostring(L, 2));
        lua_insert(L, 3);
        return load(L, code, lua_tostring(L, 3));
    }
    static int text(lua_State* L)   // name, file: its bytes, or nil
    {
        std::string s;
        if (const std::string f = fileAt(L, 2); f.empty() || !read(f, s)) return 0;
        lua_pushlstring(L, s.data(), s.size());
        return 1;
    }
    static int guard(lua_State* L)   // f, ...: its value, or nil and what is wrong
    {
        luaL_checkany(L, 1);
        return answer(L, guarded(L, lua_gettop(L) - 1));
    }
    static int image(lua_State* L)   // name, file, x, y, how large a dot is: its width and height, or nil and what is wrong
    {
        CellUi& ui = self(L);
        const float x = CellUiLua::n(L, 3), y = CellUiLua::n(L, 4), size = CellUiLua::n(L, 5);
        const char* wrong = nullptr;
        std::shared_ptr<const Picture> p;
        {   // (an error of Lua's must not pass over what is in here)
            const std::string f = fileAt(L, 2);
            if (f.empty()) wrong = "no such file";
            else {
                if (ui.pictures.size() > 100) ui.pictures.clear();
                CellUi::Seen& s = ui.pictures[f];
                if (const long long now = stampOf(f); now != s.stamp) {
                    std::string bytes, why = "no such file";
                    s.stamp = now, s.picture = nullptr;
                    if (read(f, bytes)) {
                        Picture got = readPng(bytes, why);
                        if (got.w > 0) s.picture = std::make_shared<const Picture>(std::move(got));
                    }
                    if (!s.picture) std::fprintf(stderr, "cell panel %s: %s: %s\n", ui.desc.name, f.c_str(), why.c_str());
                }
                p = s.picture;
                if (!p) wrong = "a PNG of 8 bits, at most 512 by 512, is needed";
            }
        }
        if (wrong) {
            lua_pushnil(L), lua_pushstring(L, wrong);
            return 2;
        }
        if (ui.things >= drawLimit) p.reset(), luaL_error(L, "too much drawn (16384 things)");
        ++ui.things;
        ui.commands.emplace_back();
        CellUi::Command& c = ui.commands.back();
        c.kind = CellUi::Command::Kind::image, c.x = x, c.y = y, c.size = size, c.picture = p;
        lua_pushinteger(L, p->w), lua_pushinteger(L, p->h);
        return 2;
    }
};

CellUi::CellUi(const cell::Descriptor& descriptor, const cellui::Sections& sections, Host& h, const std::string& name)
    : own(std::make_unique<const cell::Descriptor>(descriptor)), desc(*own), host(h)
{
    for (std::uint32_t i = 0; i < desc.paramCount; ++i) params.emplace(desc.params[i].id, static_cast<int>(i));
    for (std::uint32_t i = 0; i < desc.meterCount; ++i) meters.emplace(desc.meters[i].id, static_cast<int>(i));
    if (!sections.json.empty()) {
        std::vector<ctrlr::Param> given;
        for (std::uint32_t i = 0; i < desc.paramCount; ++i) {
            const cell::ParamInfo& p = desc.params[i];
            ctrlr::Param q;
            q.id = p.id;
            q.name = p.label;
            q.type = ctrlr::Type::none;
            q.group = p.group;
            for (std::uint32_t o = 0; o < p.options && o < static_cast<std::uint32_t>(cell::maxOptions); ++o) q.options.push_back(p.optionNames[o]);
            given.push_back(std::move(q));
        }
        std::string error;
        layout = ctrlr::loadPanel(sections.json, name + " .twonk.ui", given, error);
        if (!layout)
            fail(error);
        else
            vars = layout->vars;
    }
    if (!layout)
        makePage();
    if (!sections.lua.empty())
        loadLua(sections.lua, name + " .twonk.lua");
}

CellUi::~CellUi()
{
    if (lua)
        lua_close(lua);
}

void CellUi::makePage()
{
    // a box per group, in the order the cell gave them, then the meters
    ctrlr::Page page;
    page.name = desc.name;
    for (std::uint32_t i = 0; i < desc.paramCount; ++i) {
        const cell::ParamInfo& p = desc.params[i];
        auto it = std::find_if(page.panels.begin(), page.panels.end(), [&](const ctrlr::Panel& pn) { return pn.title == p.group; });
        if (it == page.panels.end()) {
            page.panels.emplace_back();
            it = page.panels.end() - 1;
            it->title = p.group;
            it->groups.emplace_back();
        }
        ctrlr::Control c;
        c.param = p.id;
        c.label = p.label;
        c.index = static_cast<int>(i);
        c.widget = "";
        it->groups.front().controls.push_back(std::move(c));
    }
    if (desc.meterCount > 0) {
        ctrlr::Panel meters;
        meters.title = "METERS";
        meters.groups.emplace_back();
        for (std::uint32_t m = 0; m < desc.meterCount; ++m) {
            ctrlr::Control c;
            c.widget = "meter";
            c.param = desc.meters[m].id;
            meters.groups.front().controls.push_back(std::move(c));
        }
        page.panels.push_back(std::move(meters));
    }
    made.push_back(std::move(page));
}

void CellUi::loadLua(const std::string& code, const std::string& name)
{
    lua_State* L = luaL_newstate();
    // the safe libraries only: nothing reaches files or processes
    const luaL_Reg libs[] = {{LUA_GNAME, luaopen_base}, {LUA_MATHLIBNAME, luaopen_math}, {LUA_STRLIBNAME, luaopen_string},
                             {LUA_TABLIBNAME, luaopen_table}, {LUA_UTF8LIBNAME, luaopen_utf8}};
    for (const luaL_Reg& lib : libs) {
        luaL_requiref(L, lib.name, lib.func, 1);
        lua_pop(L, 1);
    }
    for (const char* unsafe : {"dofile", "loadfile", "load", "require", "collectgarbage"}) {
        lua_pushnil(L);
        lua_setglobal(L, unsafe);
    }
    lua_pushlightuserdata(L, this);
    lua_setfield(L, LUA_REGISTRYINDEX, selfKey);
    const auto table = [&](const char* tableName, std::initializer_list<luaL_Reg> fns) {
        lua_newtable(L);
        for (const luaL_Reg& f : fns) {
            lua_pushcfunction(L, f.func);
            lua_setfield(L, -2, f.name);
        }
        lua_setglobal(L, tableName);
    };
    table("param", {{"get", CellUiLua::paramGet}, {"set", CellUiLua::paramSet}, {"text", CellUiLua::paramText}, {"at", CellUiLua::paramAt},
                    {"list", CellUiLua::paramList}, {"info", CellUiLua::paramInfo}});
    table("meter", {{"get", CellUiLua::meterGet}});
    table("trace", {{"get", CellUiLua::traceGet}});
    table("ui", {{"show", CellUiLua::uiShow}, {"dim", CellUiLua::uiDim}, {"label", CellUiLua::uiLabel}, {"get", CellUiLua::uiGet},
                 {"set", CellUiLua::uiSet}, {"page", CellUiLua::uiPage}});
    table("core", {{"get", CellUiLua::coreGet}, {"set", CellUiLua::coreSet}, {"tempo", CellUiLua::coreTempo}, {"beat", CellUiLua::coreBeat}, {"running", CellUiLua::coreRunning},
                   {"choices", CellUiLua::coreChoices}, {"slot", CellUiLua::coreSlot}, {"under", CellUiLua::coreUnder}, {"play", CellUiLua::corePlay}, {"keys", CellUiLua::coreKeys}, {"log", CellUiLua::coreLog}});
    table("mine", {{"version", CellUiLua::mineVersion}, {"list", CellUiLua::mineList}, {"save", CellUiLua::mineSave}, {"remove", CellUiLua::mineRemove}});
    table("draw", {{"keep", CellUiLua::drawKeep}, {"rect", CellUiLua::drawRect}, {"line", CellUiLua::drawLine}, {"path", CellUiLua::drawPath}, {"circle", CellUiLua::drawCircle},
                   {"text", CellUiLua::drawText}, {"pixels", CellUiLua::drawPixels}, {"widget", CellUiLua::drawWidget}, {"knob", CellUiLua::drawKnob}, {"meter", CellUiLua::drawMeter},
                   {"button", CellUiLua::drawButton}, {"image", CellUiFolder::image}, {"pointer", CellUiLua::drawPointer}, {"fingers", CellUiLua::drawFingers}, {"touches", CellUiLua::drawTouches}, {"typed", CellUiLua::drawTyped}});

    table("folder", {{"stamp", CellUiFolder::stamp}, {"table", CellUiFolder::table}, {"run", CellUiFolder::run}, {"text", CellUiFolder::text}, {"guard", CellUiFolder::guard}});

    // the chunk runs once, defining the hooks it has
    lua_sethook(L, tooLong, LUA_MASKCOUNT, instructionLimit);
    if (luaL_loadbufferx(L, code.data(), code.size(), ("=" + name).c_str(), "t") != LUA_OK || lua_pcall(L, 0, 0, 0) != LUA_OK) {
        fail(lua_tostring(L, -1));
        lua_close(L);
        return;
    }
    lua = L;
    const auto hook = [&](const char* fn, int& ref) {
        lua_getglobal(L, fn);
        if (lua_isfunction(L, -1))
            ref = luaL_ref(L, LUA_REGISTRYINDEX);
        else
            lua_pop(L, 1);
    };
    hook("onLoad", onLoad);
    hook("onParam", onParam);
    hook("onVar", onVar);
    hook("onTick", onTick);
    hook("onDraw", onDraw);
    hook("onRack", onRack);
    hook("onTap", onTap);
    hook("lit", litRef);
    if (onLoad >= 0) {
        lua_rawgeti(L, LUA_REGISTRYINDEX, onLoad);
        if (call(onLoad, "onLoad", 0)) lua_pop(L, 1);
    }
    // every value once, as if it had just changed: the panel starts as the values are
    for (std::uint32_t i = 0; i < desc.paramCount; ++i) changed(static_cast<int>(i));
}

bool CellUi::call(int& ref, const char* what, int args)
{
    lua_sethook(lua, tooLong, LUA_MASKCOUNT, instructionLimit);
    if (lua_pcall(lua, args, 1, 0) == LUA_OK)
        return true;
    fail(std::string(what) + ": " + lua_tostring(lua, -1));
    lua_pop(lua, 1);
    luaL_unref(lua, LUA_REGISTRYINDEX, ref);   // not called again
    ref = -1;
    return false;
}

void CellUi::fail(const std::string& message)
{
    std::fprintf(stderr, "cell panel %s: %s\n", desc.name, message.c_str());
    if (problem.empty())
        problem = message;
}

const std::vector<ctrlr::Page>& CellUi::pages() const { return layout ? layout->pages : made; }

bool CellUi::luaPanel() const { return !layout && onDraw >= 0; }

int CellUi::find(const std::string& id) const
{
    const auto it = params.find(id);
    return it == params.end() ? -1 : it->second;
}

int CellUi::findMeter(const std::string& id) const
{
    const auto it = meters.find(id);
    return it == meters.end() ? -1 : it->second;
}

int CellUi::widgetOf(int index, const std::string& asked) const
{
    const int w = widgetByName(asked);
    if (w >= 0 || index < 0 || index >= static_cast<int>(desc.paramCount))
        return std::max(w, 0);
    const cell::ParamInfo& p = desc.params[index];
    if (p.widget < cell::widgetCount)
        return static_cast<int>(p.widget);
    return p.kind == cell::option ? static_cast<int>(cell::list) : static_cast<int>(cell::knob);
}

bool CellUi::shown(const std::string& id) const
{
    const auto it = hidden.find(id);
    return it == hidden.end() || !it->second;
}

bool CellUi::dimmed(const std::string& id) const
{
    const auto it = greyed.find(id);
    return it != greyed.end() && it->second;
}

CellUi::Colour CellUi::colour(const std::string& name)
{
    return colourOf(name);
}

std::string CellUi::label(const std::string& id, const std::string& fallback) const
{
    const auto it = labels.find(id);
    return it == labels.end() ? fallback : it->second;
}

int CellUi::var(const std::string& name) const
{
    const auto it = vars.find(name);
    return it == vars.end() ? 0 : it->second;
}

void CellUi::setVar(const std::string& name, int value)
{
    int& v = vars[name];
    if (v == value)
        return;
    v = value;
    if (std::find(varsChanged.begin(), varsChanged.end(), name) == varsChanged.end())
        varsChanged.push_back(name);
}

void CellUi::setPage(int page) { current = std::clamp(page, 0, std::max(0, static_cast<int>(pages().size()) - 1)); }

void CellUi::changed(int index)
{
    if (onParam >= 0 && index >= 0 && index < static_cast<int>(desc.paramCount) &&
        std::find(paramsChanged.begin(), paramsChanged.end(), index) == paramsChanged.end())
        paramsChanged.push_back(index);
}

void CellUi::hold(const std::bitset<128>& want, int velocity)
{
    sinceKeys = 0;
    if (want == holding) return;
    const std::bitset<128> was = holding;
    holding = want;
    for (int n = 0; n < 128; ++n)   // the new ones first: a finger slid to the next key keeps the gate
        if (want.test(static_cast<std::size_t>(n)) && !was.test(static_cast<std::size_t>(n))) host.play(n, velocity);
    for (int n = 0; n < 128; ++n)
        if (was.test(static_cast<std::size_t>(n)) && !want.test(static_cast<std::size_t>(n))) host.play(n, 0);
}

void CellUi::tick()
{
    if (!lua)
        return;
    if (holding.any() && ++sinceKeys > 3) hold({}, 0);   // its keys are not drawn any more: another page, another view
    // what changed since the last frame (a hook's own changes come round at the next)
    std::vector<int> params;
    params.swap(paramsChanged);
    for (const int i : params) {
        if (onParam < 0)
            break;
        lua_rawgeti(lua, LUA_REGISTRYINDEX, onParam);
        lua_pushstring(lua, desc.params[i].id);
        lua_pushnumber(lua, host.value(i));
        if (call(onParam, "onParam", 2)) lua_pop(lua, 1);
    }
    std::vector<std::string> names;
    names.swap(varsChanged);
    for (const std::string& name : names) {
        if (onVar < 0)
            break;
        lua_rawgeti(lua, LUA_REGISTRYINDEX, onVar);
        lua_pushstring(lua, name.c_str());
        lua_pushinteger(lua, var(name));
        if (call(onVar, "onVar", 2)) lua_pop(lua, 1);
    }
    if (onTick >= 0) {
        lua_rawgeti(lua, LUA_REGISTRYINDEX, onTick);
        if (call(onTick, "onTick", 0)) lua_pop(lua, 1);
    }
}

void CellUi::tap(const std::string& id)
{
    if (!lua || onTap < 0)
        return;
    lua_rawgeti(lua, LUA_REGISTRYINDEX, onTap);
    lua_pushstring(lua, id.c_str());
    if (call(onTap, "onTap", 1)) lua_pop(lua, 1);
}

int CellUi::lit(const std::string& id)
{
    if (!lua || litRef < 0)
        return -1;
    lua_rawgeti(lua, LUA_REGISTRYINDEX, litRef);
    lua_pushstring(lua, id.c_str());
    if (!call(litRef, "lit", 1))
        return -1;
    const int on = lua_isnil(lua, -1) ? -1 : lua_toboolean(lua, -1) ? 1 : 0;
    lua_pop(lua, 1);
    return on;
}

namespace {
void spread(const std::vector<CellUi::Command>& from, std::vector<CellUi::Command>& to)
{
    for (const CellUi::Command& c : from)
        if (c.kind == CellUi::Command::Kind::kept) spread(c.kept->list, to);
        else to.push_back(c);
}
}  // namespace

const std::vector<CellUi::Command>& CellUi::draw(const std::string& canvas, float w, float h, const Pointer& p)
{
    std::vector<Command> list;
    draw(canvas, w, h, p, list);
    flat.clear();
    spread(list, flat);
    return flat;
}

void CellUi::draw(const std::string& canvas, float w, float h, const Pointer& p, std::vector<Command>& into)
{
    commands.clear(), things = 0;
    if (lua) {
        pointer = p;
        canvasKey = "\n" + canvas + ":" + std::to_string(w) + "x" + std::to_string(h);
        const bool rack = canvas == "rack" && onRack >= 0;
        int& ref = rack ? onRack : onDraw;
        if (ref >= 0) {
            lua_rawgeti(lua, LUA_REGISTRYINDEX, ref);
            lua_pushnumber(lua, w), lua_pushnumber(lua, h);
            if (!rack) lua_pushstring(lua, canvas.c_str());
            if (call(ref, rack ? "onRack" : "onDraw", rack ? 2 : 3)) lua_pop(lua, 1);
        }
    }
    commands.swap(into);
}
