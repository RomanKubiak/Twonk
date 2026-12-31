#include "ctrlr/ctrlr.hpp"

#include "json.hpp"

extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace ctrlr {

namespace {
std::string root = "ctrlr6";

using json = nlohmann::json;

Type typeOf(const std::string& t)
{
    if (t == "cc") return Type::cc;
    if (t == "cc14") return Type::cc14;
    if (t == "nrpn") return Type::nrpn;
    if (t == "rpn") return Type::rpn;
    if (t == "program") return Type::program;
    if (t == "pitchbend") return Type::pitchbend;
    if (t == "pressure") return Type::pressure;
    if (t == "sysex") return Type::sysex;
    return Type::none;
}

bool isHexByte(const std::string& s)
{
    return s.size() == 2 && std::isxdigit(static_cast<unsigned char>(s[0])) && std::isxdigit(static_cast<unsigned char>(s[1]));
}

/// @brief The SysEx tokens the static convention knows.
bool knownToken(const std::string& t)
{
    static const char* names[] = {"ch", "pp", "ppl", "pph", "vv", "vl", "vh", "v7l", "v7h"};
    return isHexByte(t) || std::any_of(std::begin(names), std::end(names), [&](const char* n) { return t == n; });
}

constexpr const char* hostKey = "ctrlr.host";
constexpr const char* deviceKey = "ctrlr.device";   ///< the Device the state belongs to (param.list)
constexpr int instructionLimit = 2000000;   ///< what one script may run before it is stopped

HookHost* hostOf(lua_State* L)
{
    lua_getfield(L, LUA_REGISTRYINDEX, hostKey);
    auto* host = static_cast<HookHost*>(lua_touserdata(L, -1));
    lua_pop(L, 1);
    if (!host) luaL_error(L, "the panel is not there to reach (a message script?)");
    return host;
}

// the hooks' reach into the panel: ui.*, param.*, midi.* - checks first, so an error leaves
// no C++ object half made
int uiGet(lua_State* L) { const char* n = luaL_checkstring(L, 1); lua_pushinteger(L, hostOf(L)->var(n)); return 1; }
int uiSet(lua_State* L) { const char* n = luaL_checkstring(L, 1); const lua_Integer v = luaL_checkinteger(L, 2); hostOf(L)->setVar(n, static_cast<int>(v)); return 0; }
int uiShow(lua_State* L) { const char* n = luaL_checkstring(L, 1); const bool on = lua_isnone(L, 2) || lua_toboolean(L, 2); hostOf(L)->show(n, on); return 0; }
int uiLabel(lua_State* L) { const char* n = luaL_checkstring(L, 1); const char* t = luaL_checkstring(L, 2); hostOf(L)->label(n, t); return 0; }
int uiBind(lua_State* L) { const char* n = luaL_checkstring(L, 1); const char* p = luaL_checkstring(L, 2); hostOf(L)->bind(n, p); return 0; }
int uiColour(lua_State* L) { const char* n = luaL_checkstring(L, 1); const char* c = luaL_checkstring(L, 2); hostOf(L)->colour(n, c); return 0; }
int uiDisplay(lua_State* L) { const lua_Integer line = luaL_checkinteger(L, 1); const char* t = luaL_checkstring(L, 2); hostOf(L)->display(static_cast<int>(line), t); return 0; }
int uiPage(lua_State* L) { const char* n = luaL_checkstring(L, 1); hostOf(L)->page(n); return 0; }
int uiChannel(lua_State* L)
{
    HookHost* host = hostOf(L);
    if (lua_gettop(L) >= 1) host->setChannel(static_cast<int>(std::clamp<lua_Integer>(luaL_checkinteger(L, 1), 1, 16)));
    lua_pushinteger(L, host->channel());
    return 1;
}
int uiClock(lua_State* L) { const bool on = lua_toboolean(L, 1); hostOf(L)->clock(on); return 0; }
int uiTicks(lua_State* L) { lua_pushinteger(L, static_cast<lua_Integer>(hostOf(L)->ticks())); return 1; }
int uiInstance(lua_State* L)
{
    HookHost* host = hostOf(L);
    const std::string key = host->instance();
    lua_pushlstring(L, key.data(), key.size());
    return 1;
}
int uiDim(lua_State* L) { const char* n = luaL_checkstring(L, 1); const bool on = lua_isnone(L, 2) || lua_toboolean(L, 2); hostOf(L)->dim(n, on); return 0; }
int uiLook(lua_State* L)
{
    const std::string name = hostOf(L)->look();
    lua_pushlstring(L, name.data(), name.size());
    return 1;
}
int paramGet(lua_State* L)
{
    const char* n = luaL_checkstring(L, 1);
    const int v = hostOf(L)->param(n);
    if (v < 0) lua_pushnil(L);
    else lua_pushinteger(L, v);
    return 1;
}
int paramSet(lua_State* L) { const char* n = luaL_checkstring(L, 1); const lua_Integer v = luaL_checkinteger(L, 2); hostOf(L)->setParam(n, static_cast<int>(v)); return 0; }
int paramUpdate(lua_State* L) { const char* n = luaL_checkstring(L, 1); const lua_Integer v = luaL_checkinteger(L, 2); hostOf(L)->updateParam(n, static_cast<int>(v)); return 0; }
int paramList(lua_State* L)
{
    lua_getfield(L, LUA_REGISTRYINDEX, deviceKey);
    const auto* d = static_cast<const Device*>(lua_touserdata(L, -1));
    lua_pop(L, 1);
    if (!d) return luaL_error(L, "no device");
    static const char* types[] = {"cc", "cc14", "nrpn", "rpn", "program", "pitchbend", "pressure", "sysex", "none"};
    lua_createtable(L, static_cast<int>(d->params.size()), 0);
    for (std::size_t i = 0; i < d->params.size(); ++i) {
        const Param& p = d->params[i];
        lua_createtable(L, 0, 6);
        lua_pushstring(L, p.id.c_str());
        lua_setfield(L, -2, "id");
        lua_pushinteger(L, p.number);
        lua_setfield(L, -2, "number");
        lua_pushstring(L, types[static_cast<int>(p.type)]);
        lua_setfield(L, -2, "type");
        lua_pushinteger(L, p.sysex.size() > 4 && isHexByte(p.sysex[4]) ? std::stoi(p.sysex[4], nullptr, 16) : -1);
        lua_setfield(L, -2, "kind");
        lua_pushinteger(L, p.min);
        lua_setfield(L, -2, "min");
        lua_pushinteger(L, p.max);
        lua_setfield(L, -2, "max");
        lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
    }
    return 1;
}
int midiSend(lua_State* L)
{
    luaL_checktype(L, 1, LUA_TTABLE);
    HookHost* host = hostOf(L);
    const lua_Integer n = luaL_len(L, 1);
    unsigned char bytes[512];
    if (n < 1 || n > static_cast<lua_Integer>(sizeof bytes)) return luaL_error(L, "midi.send takes 1 - 512 bytes");
    for (lua_Integer i = 1; i <= n; ++i) {
        lua_geti(L, 1, i);
        bytes[i - 1] = static_cast<unsigned char>(lua_tointeger(L, -1) & 0xff);
        lua_pop(L, 1);
    }
    host->send(std::vector<unsigned char>(bytes, bytes + n));
    return 0;
}

void tooLong(lua_State* L, lua_Debug*) { luaL_error(L, "the script ran too long and was stopped"); }

/// @brief Make ready to call a script: the instruction count starts again.
void arm(lua_State* L) { lua_sethook(L, tooLong, LUA_MASKCOUNT, instructionLimit); }

/// @brief Compile the Lua body @p code as a function of (@p args). @return its reference.
int compile(lua_State* L, const std::string& code, const std::string& name, const char* args)
{
    const std::string source = std::string("return function(") + args + ")\n" + code + "\nend";
    if (luaL_loadbufferx(L, source.data(), source.size(), name.c_str(), "t") != LUA_OK || lua_pcall(L, 0, 1, 0) != LUA_OK) {
        const std::string why = lua_tostring(L, -1);
        lua_pop(L, 1);
        throw std::runtime_error(name + ": " + why);
    }
    return luaL_ref(L, LUA_REGISTRYINDEX);
}

/// @brief A Lua state with only the safe libraries: no files, no processes.
lua_State* newLua()
{
    lua_State* L = luaL_newstate();
    const luaL_Reg libs[] = {{LUA_GNAME, luaopen_base}, {LUA_MATHLIBNAME, luaopen_math}, {LUA_STRLIBNAME, luaopen_string},
                             {LUA_TABLIBNAME, luaopen_table}, {LUA_UTF8LIBNAME, luaopen_utf8}};
    for (const luaL_Reg& lib : libs) {
        luaL_requiref(L, lib.name, lib.func, 1);
        lua_pop(L, 1);
    }
    for (const char* unsafe : {"dofile", "loadfile", "load", "require", "collectgarbage"}) {   // nothing reaches outside
        lua_pushnil(L);
        lua_setglobal(L, unsafe);
    }
    const auto table = [&](const char* name, std::initializer_list<luaL_Reg> fns) {
        lua_newtable(L);
        for (const luaL_Reg& f : fns) {
            lua_pushcfunction(L, f.func);
            lua_setfield(L, -2, f.name);
        }
        lua_setglobal(L, name);
    };
    table("ui", {{"get", uiGet}, {"set", uiSet}, {"show", uiShow}, {"label", uiLabel}, {"bind", uiBind}, {"colour", uiColour},
                 {"display", uiDisplay}, {"page", uiPage}, {"channel", uiChannel}, {"clock", uiClock},
                 {"ticks", uiTicks}, {"instance", uiInstance}, {"dim", uiDim}, {"look", uiLook}});
    table("param", {{"get", paramGet}, {"set", paramSet}, {"update", paramUpdate}, {"list", paramList}});
    table("midi", {{"send", midiSend}});
    return L;
}

}  // namespace

void setFolder(const std::string& dir) { root = dir; }
const std::string& folder() { return root; }

std::string Param::text(int value) const
{
    if (!options.empty()) {
        const int i = value - min;
        return i >= 0 && i < static_cast<int>(options.size()) ? options[static_cast<std::size_t>(i)] : std::to_string(value);
    }
    if (center >= 0) {
        char t[16];
        std::snprintf(t, sizeof t, "%+d", value - center);
        return t;
    }
    return std::to_string(value);
}

Device::Device() = default;
Device::~Device()
{
    if (lua) lua_close(lua);
}

int Device::find(const std::string& paramId) const
{
    const auto it = byId.find(paramId);
    return it == byId.end() ? -1 : it->second;
}

bool Device::run(int ref, HookHost& host, int value, std::string* error) const
{
    return call(ref, host, [value](lua_State* L) { lua_pushinteger(L, value); }, error);
}

bool Device::run(int ref, HookHost& host, const std::vector<unsigned char>& bytes, std::string* error) const
{
    return call(ref, host, [&bytes](lua_State* L) {
        lua_createtable(L, static_cast<int>(bytes.size()), 0);
        for (std::size_t i = 0; i < bytes.size(); ++i) {
            lua_pushinteger(L, bytes[i]);
            lua_rawseti(L, -2, static_cast<lua_Integer>(i + 1));
        }
    }, error);
}

bool Device::call(int ref, HookHost& host, const std::function<void(lua_State*)>& argument, std::string* error) const
{
    if (ref < 0 || !lua) return false;
    static int depth = 0;   // a hook setting a var runs that var's hook: not forever
    if (depth > 8) {
        if (error) *error = "hooks call each other too deep";
        return false;
    }
    lua_getfield(lua, LUA_REGISTRYINDEX, hostKey);
    void* outer = lua_touserdata(lua, -1);
    lua_pop(lua, 1);
    lua_pushlightuserdata(lua, &host);
    lua_setfield(lua, LUA_REGISTRYINDEX, hostKey);
    if (depth == 0) arm(lua);
    lua_rawgeti(lua, LUA_REGISTRYINDEX, ref);
    argument(lua);
    ++depth;
    const int rc = lua_pcall(lua, 1, 1, 0);
    --depth;
    bool result = false;
    if (rc != LUA_OK) {
        if (error) *error = lua_tostring(lua, -1);
    } else {
        result = lua_toboolean(lua, -1);
    }
    lua_pop(lua, 1);
    if (outer) lua_pushlightuserdata(lua, outer);
    else lua_pushnil(lua);
    lua_setfield(lua, LUA_REGISTRYINDEX, hostKey);
    return result;
}

std::string Device::text(int index, int value, HookHost* host, std::string* error) const
{
    if (index < 0 || index >= static_cast<int>(params.size())) return "";
    const Param& p = params[static_cast<std::size_t>(index)];
    if (p.displayRef < 0 || !lua) return p.text(value);
    lua_getfield(lua, LUA_REGISTRYINDEX, hostKey);
    void* outer = lua_touserdata(lua, -1);
    lua_pop(lua, 1);
    lua_pushlightuserdata(lua, host);
    lua_setfield(lua, LUA_REGISTRYINDEX, hostKey);
    arm(lua);
    lua_rawgeti(lua, LUA_REGISTRYINDEX, p.displayRef);
    lua_pushinteger(lua, value);
    std::string out;
    if (lua_pcall(lua, 1, 1, 0) != LUA_OK) {
        if (error) *error = p.id + " display: " + lua_tostring(lua, -1);
        out = p.text(value);
    } else if (const char* t = lua_tostring(lua, -1)) {
        out = t;
    } else {
        out = p.text(value);   // nil: as it would be without the script
    }
    lua_pop(lua, 1);
    if (outer) lua_pushlightuserdata(lua, outer);
    else lua_pushnil(lua);
    lua_setfield(lua, LUA_REGISTRYINDEX, hostKey);
    return out;
}

namespace {
/// @brief A "presets" array into @p d. Unknown parameters are an error: a typo would lose a value.
void readPresets(Device& d, const json& list, bool user)
{
    for (const json& p : list) {
        Preset preset;
        preset.name = p.value("name", "PRESET " + std::to_string(d.presets.size() + 1));
        preset.program = p.value("program", -1);
        preset.whole = p.value("whole", true);
        preset.user = user;
        if (p.contains("values"))
            for (const auto& [id, v] : p.at("values").items()) {
                if (d.find(id) < 0) throw std::runtime_error("preset " + preset.name + ": no parameter " + id);
                preset.values[id] = v.get<int>();
            }
        d.presets.push_back(std::move(preset));
    }
}
}  // namespace

bool loadPresets(Device& device, const std::string& path, std::string& error)
{
    std::ifstream f(path);
    if (!f) return true;   // none saved yet
    try {
        const json j = json::parse(f, nullptr, true, true);
        if (j.contains("presets")) readPresets(device, j.at("presets"), true);
    } catch (const std::exception& e) {
        error = path + ": " + e.what();
        return false;
    }
    return true;
}

bool savePresets(const Device& device, const std::string& path)
{
    nlohmann::ordered_json j;
    j["format"] = "ctrlr6-presets";
    j["device"] = device.id;
    j["presets"] = nlohmann::ordered_json::array();
    for (const Preset& p : device.presets) {
        if (!p.user) continue;
        nlohmann::ordered_json q;
        q["name"] = p.name;
        if (p.program >= 0) q["program"] = p.program;
        q["values"] = nlohmann::ordered_json::object();
        for (const Param& param : device.params)   // in the file's order
            if (const auto it = p.values.find(param.id); it != p.values.end()) q["values"][param.id] = it->second;
        j["presets"].push_back(q);
    }
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    const std::string temp = path + ".tmp";
    {
        std::ofstream f(temp);
        if (!f) return false;
        f << j.dump(1) << "\n";
        if (!f) return false;
    }
    return std::rename(temp.c_str(), path.c_str()) == 0;
}

std::vector<unsigned char> Device::programChange(int program, int channel)
{
    return {static_cast<unsigned char>(0xC0 | ((std::clamp(channel, 1, 16) - 1) & 15)), static_cast<unsigned char>(std::clamp(program, 0, 127))};
}

bool Device::messages(int index, int value, int channel, std::vector<std::vector<unsigned char>>& out, std::string* error) const
{
    if (index < 0 || index >= static_cast<int>(params.size())) return false;
    const Param& p = params[static_cast<std::size_t>(index)];
    const int v = std::clamp(value, p.min, p.max);
    const unsigned char ch = static_cast<unsigned char>((std::clamp(channel, 1, 16) - 1) & 15);
    const auto b = [](int x) { return static_cast<unsigned char>(x & 0x7f); };
    const auto cc = [&](int number, int data) { out.push_back({static_cast<unsigned char>(0xB0 | ch), b(number), b(data)}); };
    switch (p.type) {
    case Type::cc: cc(p.number, v); return true;
    case Type::cc14:
        cc(p.number, v >> 7);
        cc(p.number + 32, v);
        return true;
    case Type::nrpn:
    case Type::rpn: {
        const bool n = p.type == Type::nrpn;
        cc(n ? 99 : 101, p.number >> 7);
        cc(n ? 98 : 100, p.number);
        if (p.max > 127) cc(6, v >> 7), cc(38, v);
        else cc(6, v);
        return true;
    }
    case Type::program: out.push_back(programChange(v, channel)); return true;
    case Type::pitchbend: out.push_back({static_cast<unsigned char>(0xE0 | ch), b(v), b(v >> 7)}); return true;
    case Type::pressure: out.push_back({static_cast<unsigned char>(0xD0 | ch), b(v)}); return true;
    case Type::sysex: {
        if (p.scriptRef >= 0 && lua) {   // built by the file's code
            arm(lua);
            lua_rawgeti(lua, LUA_REGISTRYINDEX, p.scriptRef);
            lua_pushinteger(lua, v);
            lua_pushinteger(lua, ch);
            lua_pushinteger(lua, p.number);
            if (lua_pcall(lua, 3, 1, 0) != LUA_OK) {
                if (error) *error = p.id + ": " + lua_tostring(lua, -1);
                lua_pop(lua, 1);
                return false;
            }
            const auto bytes = [&](int at, std::vector<unsigned char>& m) {
                const lua_Integer n = luaL_len(lua, at);
                for (lua_Integer i = 1; i <= n; ++i) {
                    lua_geti(lua, at, i);
                    m.push_back(static_cast<unsigned char>(lua_tointeger(lua, -1) & 0xff));
                    lua_pop(lua, 1);
                }
            };
            bool ok = lua_istable(lua, -1);
            if (ok) {
                lua_geti(lua, -1, 1);
                const bool nested = lua_istable(lua, -1);
                lua_pop(lua, 1);
                if (nested) {   // several messages
                    const lua_Integer n = luaL_len(lua, -1);
                    for (lua_Integer i = 1; i <= n; ++i) {
                        lua_geti(lua, -1, i);
                        std::vector<unsigned char> m;
                        if (lua_istable(lua, -1)) bytes(lua_gettop(lua), m);
                        lua_pop(lua, 1);
                        if (!m.empty()) out.push_back(std::move(m));
                    }
                } else {
                    std::vector<unsigned char> m;
                    bytes(lua_gettop(lua), m);
                    out.push_back(std::move(m));
                }
            } else if (error) {
                *error = p.id + ": the script returned no table of bytes";
            }
            lua_pop(lua, 1);
            return ok;
        }
        std::vector<unsigned char> m;   // the static convention
        for (const std::string& t : p.sysex) {
            if (isHexByte(t)) m.push_back(static_cast<unsigned char>(std::stoi(t, nullptr, 16)));
            else if (t == "ch") m.push_back(ch);
            else if (t == "pp" || t == "ppl") m.push_back(b(p.number));
            else if (t == "pph") m.push_back(b(p.number >> 7));
            else if (t == "vv" || t == "v7l") m.push_back(b(v));
            else if (t == "v7h") m.push_back(b(v >> 7));
            else if (t == "vl") m.push_back(static_cast<unsigned char>(v & 0x0f));
            else if (t == "vh") m.push_back(static_cast<unsigned char>((v >> 4) & 0x0f));
        }
        out.push_back(std::move(m));
        return true;
    }
    case Type::none: return true;
    }
    return false;
}

/// @brief Reads ctrlr6 documents into Devices (a friend of Device, for its Lua state).
struct Loader {
    static std::unique_ptr<Device> parse(const json& j, const std::string& path, const std::vector<Param>* given, std::string& error);
};

/// @brief Make a Device of the ctrlr6 document @p j, read from @p path (resources are looked for
///        beside it). With @p given, the parameters are those and not the file's: a panel for
///        parameters someone else owns, which needs no "device" or "midi" and may run no scripts.
std::unique_ptr<Device> Loader::parse(const json& j, const std::string& path, const std::vector<Param>* given, std::string& error)
{
    if (j.value("format", "") != "ctrlr6") {
        error = path + ": not a ctrlr6 file (\"format\": \"ctrlr6\")";
        return nullptr;
    }
    auto d = std::make_unique<Device>();
    d->path = path;
    d->dir = given ? std::string() : std::filesystem::path(path).parent_path().string();
    try {
        if (given) {
            for (const char* key : {"hooks", "midi"})
                if (j.contains(key)) throw std::runtime_error(std::string("\"") + key + "\" is not for a panel of given parameters (its scripts are its own)");
        }
        static const json none = json::object();
        const json& dev = given && !j.contains("device") ? none : j.at("device");
        d->id = dev.value("id", std::filesystem::path(path).stem().string());
        d->name = dev.value("name", d->id);
        d->manufacturer = dev.value("manufacturer", "");
        d->model = dev.value("model", "");
        d->channel = std::clamp(dev.value("channel", 1), 1, 16);
        d->programs = std::max(0, dev.value("programs", 0));
        d->banks = std::clamp(dev.value("banks", 0), 0, 128);
        d->bankCc = std::clamp(dev.value("bankCc", 0), 0, 127);
        d->port = dev.value("port", "");
        d->channelPerInstance = dev.value("channelPerInstance", false);
        d->maxInstances = std::max(0, dev.value("maxInstances", 0));

        if (given) {
            for (const Param& q : *given) {
                if (d->byId.count(q.id)) throw std::runtime_error("parameter " + q.id + " is there twice");
                d->byId[q.id] = static_cast<int>(d->params.size());
                d->params.push_back(q);
                d->params.back().scriptRef = d->params.back().displayRef = -1;
                d->params.back().script.clear();
                d->params.back().display.clear();
            }
        }
        if (!given)
        for (const json& p : j.at("midi").at("parameters")) {
            Param q;
            q.id = p.at("id").get<std::string>();
            q.name = p.value("name", q.id);
            q.type = typeOf(p.value("type", "cc"));
            if (q.type == Type::none) throw std::runtime_error("parameter " + q.id + ": unknown type \"" + p.value("type", "") + "\"");
            q.number = p.value("number", 0);
            q.min = p.value("min", 0);
            q.max = p.value("max", q.type == Type::pitchbend ? 16383 : 127);
            q.def = std::clamp(p.value("default", q.min), q.min, q.max);
            q.center = p.value("center", -1);
            q.group = p.value("group", "");
            q.display = p.value("display", "");
            if (p.contains("options")) q.options = p.at("options").get<std::vector<std::string>>();
            if (q.type == Type::sysex) {
                if (p.contains("script")) {
                    q.script = p.at("script").get<std::string>();
                } else {
                    q.sysex = p.at("sysex").get<std::vector<std::string>>();
                    for (const std::string& t : q.sysex)
                        if (!knownToken(t)) throw std::runtime_error("parameter " + q.id + ": unknown sysex token \"" + t + "\"");
                }
            }
            if (d->byId.count(q.id)) throw std::runtime_error("parameter " + q.id + " is there twice");
            d->byId[q.id] = static_cast<int>(d->params.size());
            d->params.push_back(std::move(q));
        }

        // the scripts, compiled once: each the body of a function (value, channel, number)
        d->lua = newLua();
        lua_pushlightuserdata(d->lua, d.get());   // param.list reads the parameters of this device
        lua_setfield(d->lua, LUA_REGISTRYINDEX, deviceKey);
        for (Param& q : d->params)
            if (!q.script.empty()) q.scriptRef = compile(d->lua, q.script, "parameter " + q.id, "value, channel, number");
        for (Param& q : d->params)
            if (!q.display.empty()) q.displayRef = compile(d->lua, q.display, "parameter " + q.id + " display", "value");
        // "lib": helpers for the other scripts, defined once as the file loads (nothing to reach yet)
        if (j.contains("hooks") && j.at("hooks").contains("lib")) {
            const int lib = compile(d->lua, j.at("hooks").at("lib").get<std::string>(), "hook lib", "value");
            arm(d->lua);
            lua_rawgeti(d->lua, LUA_REGISTRYINDEX, lib);
            lua_pushinteger(d->lua, 0);
            if (lua_pcall(d->lua, 1, 0, 0) != LUA_OK) {
                const std::string why = lua_tostring(d->lua, -1);
                lua_pop(d->lua, 1);
                throw std::runtime_error("hook lib: " + why);
            }
        }
        if (j.contains("presets")) readPresets(*d, j.at("presets"), false);
        if (j.contains("looks"))
            for (const json& l : j.at("looks")) {
                Look look;
                look.name = l.value("name", "LOOK " + std::to_string(d->looks.size() + 1));
                look.background = l.value("background", "");
                if (l.contains("theme")) look.theme = l.at("theme").get<std::map<std::string, std::string>>();
                look.ink = l.value("ink", "");
                look.panelBackground = l.value("panelBackground", "");
                look.accent = l.value("accent", "");
                look.texture = l.value("texture", "");
                d->looks.push_back(std::move(look));
            }

        // the panel's vars and hooks
        if (j.contains("vars"))
            for (const auto& [name, value] : j.at("vars").items()) d->vars[name] = value.get<int>();
        if (j.contains("hooks")) {
            const json& h = j.at("hooks");
            if (h.contains("onLoad")) d->onLoad = compile(d->lua, h.at("onLoad").get<std::string>(), "hook onLoad", "value");
            if (h.contains("onTick")) d->onTick = compile(d->lua, h.at("onTick").get<std::string>(), "hook onTick", "value");
            if (h.contains("onProgramIn")) d->onProgramIn = compile(d->lua, h.at("onProgramIn").get<std::string>(), "hook onProgramIn", "value");
            if (h.contains("onSysex")) d->onSysex = compile(d->lua, h.at("onSysex").get<std::string>(), "hook onSysex", "bytes");
            if (h.contains("onNrpn")) d->onNrpn = compile(d->lua, h.at("onNrpn").get<std::string>(), "hook onNrpn", "bytes");
            if (h.contains("onVar"))
                for (const auto& [name, code] : h.at("onVar").items()) {
                    if (!d->vars.count(name)) throw std::runtime_error("hook onVar." + name + ": no such var in \"vars\"");
                    d->onVar[name] = compile(d->lua, code.get<std::string>(), "hook onVar." + name, "value");
                }
            if (h.contains("onParam"))
                for (const auto& [name, code] : h.at("onParam").items()) {
                    if (d->find(name) < 0) throw std::runtime_error("hook onParam." + name + ": no such parameter");
                    d->onParam[name] = compile(d->lua, code.get<std::string>(), "hook onParam." + name, "value");
                }
        }

        const json& ui = j.at("ui");
        if (ui.contains("targets"))
            for (const json& t : ui.at("targets"))
                d->targets.push_back({t.value("name", "desktop"), t.value("width", 0), t.value("height", 0),
                                      t.value("capabilities", std::vector<std::string>{})});
        if (ui.contains("resources"))
            for (const auto& [key, value] : ui.at("resources").items()) {   // files beside the device file, nowhere else
                if (d->dir.empty()) throw std::runtime_error("resource " + key + ": a panel not read from a file has none");
                const std::filesystem::path r = std::filesystem::path(d->dir) / value.get<std::string>();
                const std::filesystem::path canon = std::filesystem::weakly_canonical(r), base = std::filesystem::weakly_canonical(d->dir);
                if (canon.string().rfind(base.string(), 0) != 0) throw std::runtime_error("resource " + key + " is outside the device's directory");
                if (!std::filesystem::exists(canon)) throw std::runtime_error("resource " + key + ": " + canon.string() + " is missing");
                d->resources[key] = canon.string();
            }
        d->noteMaps = ui.value("noteMaps", std::vector<std::string>{});
        d->keyboard = ui.value("keyboard", false);
        for (const json& pg : ui.at("pages")) {
            Page page;
            page.name = pg.value("name", "");
            if (pg.value("layout", "") == "absolute") {   // a front panel: everything where it is put
                page.absolute = true;
                const auto design = pg.value("design", std::vector<float>{1900, 900});
                if (design.size() != 2 || design[0] <= 0 || design[1] <= 0) throw std::runtime_error("page " + page.name + ": \"design\" is [w, h]");
                page.designW = design[0];
                page.designH = design[1];
                if (pg.contains("cell")) {
                    const auto cell = pg.at("cell").get<std::vector<float>>();
                    if (cell.size() == 2) page.cellW = cell[0], page.cellH = cell[1];
                }
                page.background = pg.value("background", "");
                if (pg.contains("theme")) page.theme = pg.at("theme").get<std::map<std::string, std::string>>();
                static const char* types[] = {"section", "knob", "choice", "key", "led", "text", "list", "display", "keyboard",
                                              "slider", "switch", "title", "line", "wave", "joystick", "meter", "canvas"};
                for (const json& e : pg.at("elements")) {
                    Element el;
                    el.type = e.at("type").get<std::string>();
                    if (std::none_of(std::begin(types), std::end(types), [&](const char* t) { return el.type == t; }))
                        throw std::runtime_error("page " + page.name + ": unknown element type \"" + el.type + "\"");
                    el.id = e.value("id", "");
                    const std::string what = "page " + page.name + ", " + el.type + (el.id.empty() ? "" : " " + el.id);
                    const auto numbers = [&](const char* key, std::size_t n) {
                        const auto v = e.at(key).get<std::vector<float>>();
                        if (v.size() != n) throw std::runtime_error(what + ": \"" + key + "\" takes " + std::to_string(n) + " numbers");
                        return v;
                    };
                    if (e.contains("rect")) {
                        const auto r = numbers("rect", 4);
                        el.x = r[0], el.y = r[1], el.w = r[2], el.h = r[3];
                    } else if (e.contains("pos")) {
                        const auto p = numbers("pos", 2);
                        el.x = p[0], el.y = p[1];
                        el.w = page.cellW, el.h = page.cellH;
                    } else {
                        throw std::runtime_error(what + ": no \"rect\" or \"pos\"");
                    }
                    el.param = e.value("param", "");
                    el.meter = e.value("meter", "");
                    if (el.type == "meter" && el.meter.empty()) throw std::runtime_error(what + ": a meter needs a \"meter\"");
                    if (el.type == "canvas" && el.id.empty()) throw std::runtime_error(what + ": a canvas needs an \"id\" (onDraw gets it)");
                    el.paramY = e.value("paramY", "");
                    el.var = e.value("var", "");
                    el.value = e.value("value", 0);
                    el.min = e.value("min", 0);
                    el.max = e.value("max", 127);
                    if (e.contains("items")) el.items = e.at("items").get<std::vector<std::string>>();
                    if (e.contains("options")) el.items = e.at("options").get<std::vector<std::string>>();
                    el.label = e.value("label", "");
                    el.text = e.value("text", e.value("title", ""));   // a section's title
                    el.colour = e.value("colour", "");
                    el.align = e.value("align", "left");
                    el.led = e.value("led", "red");
                    el.style = e.value("style", "");
                    el.action = e.value("action", "");
                    el.size = e.value("size", 12.0f);
                    el.rows = e.value("rows", 0);
                    el.wheels = e.value("wheels", false);
                    el.bipolar = e.value("bipolar", false);
                    el.cap = e.value("cap", "");
                    el.table = e.value("table", "");
                    if (el.type == "wave" && !d->resources.count(el.table))
                        throw std::runtime_error("page " + page.name + ": a wave's table " + el.table + " is not one of the resources");
                    if (given && (e.contains("lit") || e.contains("tap")))
                        throw std::runtime_error(what + ": its scripts go in the panel's Lua (lit, onTap)");
                    if (e.contains("lit")) el.litRef = compile(d->lua, e.at("lit").get<std::string>(), what + " lit", "value");
                    if (e.contains("tap")) el.tapRef = compile(d->lua, e.at("tap").get<std::string>(), what + " tap", "value");
                    if (e.contains("when")) {
                        el.whenVar = e.at("when").at("var").get<std::string>();
                        el.whenIn = e.at("when").at("in").get<std::vector<int>>();
                    }
                    // what it names must be there: a var in "vars", a parameter (unless it names a var itself)
                    for (const std::string* v : {&el.var, &el.whenVar})
                        if (!v->empty() && !d->vars.count(*v)) throw std::runtime_error(what + ": no var \"" + *v + "\" in \"vars\"");
                    if (!el.param.empty() && el.param.find('{') == std::string::npos && d->find(el.param) < 0)
                        throw std::runtime_error(what + ": no such parameter " + el.param);
                    if (!el.paramY.empty() && d->find(el.paramY) < 0) throw std::runtime_error(what + ": no such parameter " + el.paramY);
                    if (el.type == "joystick" && (el.param.empty() || el.paramY.empty()))
                        throw std::runtime_error(what + ": a joystick needs a \"param\" (left-right) and a \"paramY\" (up-down)");
                    for (std::size_t at = el.param.find('{'); at != std::string::npos; at = el.param.find('{', at + 1)) {
                        const std::size_t end = el.param.find('}', at);
                        if (end == std::string::npos || !d->vars.count(el.param.substr(at + 1, end - at - 1)))
                            throw std::runtime_error(what + ": " + el.param + " names no var");
                    }
                    if ((el.type == "knob" || el.type == "choice" || el.type == "slider" || el.type == "switch") && el.param.empty() && el.var.empty() && el.id.empty())
                        throw std::runtime_error(what + ": a " + el.type + " needs a \"param\", a \"var\" or an \"id\" for a hook to bind");
                    page.elements.push_back(std::move(el));
                }
                d->pages.push_back(std::move(page));
                continue;
            }
            for (const json& pn : pg.at("panels")) {
                Panel panel;
                panel.title = pn.value("title", "");
                panel.width = pn.value("width", 1.0f);
                panel.ink = pn.value("ink", "");
                panel.background = pn.value("background", "");
                panel.accent = pn.value("accent", "");
                for (const json& g : pn.at("groups")) {
                    Group group;
                    group.title = g.value("title", "");
                    if (g.contains("notes")) group.notes = g.at("notes").get<std::vector<int>>();
                    else if (g.contains("note")) group.notes = {g.at("note").get<int>()};
                    for (const json& c : g.at("controls")) {
                        Control control;
                        control.widget = c.value("widget", "knob");
                        if (given && (control.widget == "canvas" || control.widget == "meter")) {
                            // a panel of given parameters: an area its Lua draws (onDraw), or a meter
                            control.param = c.value(control.widget == "meter" ? "meter" : "id", "");
                            if (control.param.empty())
                                throw std::runtime_error("a " + control.widget + " control needs an \"" + (control.widget == "meter" ? "meter" : "id") + "\"");
                            // a meter with no "label" is called by its id; "" calls it nothing
                            control.label = c.value("label", control.widget == "meter" ? control.param : std::string());
                            control.style = c.value("style", "");
                            group.controls.push_back(std::move(control));
                            continue;
                        }
                        control.param = c.at("param").get<std::string>();
                        control.index = d->find(control.param);
                        if (control.index < 0) throw std::runtime_error("control " + control.param + ": no such parameter");
                        control.label = c.value("label", d->params[static_cast<std::size_t>(control.index)].name);
                        if (!c.contains("widget") && given) control.widget = "";   // the parameter's own
                        control.style = c.value("style", "");
                        group.controls.push_back(std::move(control));
                    }
                    panel.groups.push_back(std::move(group));
                }
                page.panels.push_back(std::move(panel));
            }
            d->pages.push_back(std::move(page));
        }
        if (d->pages.empty()) throw std::runtime_error("no pages in \"ui\"");
    } catch (const std::exception& e) {
        error = path + ": " + e.what();
        return nullptr;
    }
    return d;
}

std::unique_ptr<Device> load(const std::string& path, std::string& error)
{
    std::ifstream f(path);
    if (!f) {
        error = path + ": cannot read";
        return nullptr;
    }
    json j;
    try {
        j = json::parse(f, nullptr, true, true);   // comments allowed
    } catch (const json::exception& e) {
        error = path + ": " + e.what();
        return nullptr;
    }
    return Loader::parse(j, path, nullptr, error);
}

std::unique_ptr<Device> loadPanel(const std::string& text, const std::string& name, const std::vector<Param>& params, std::string& error)
{
    json j;
    try {
        j = json::parse(text, nullptr, true, true);
    } catch (const json::exception& e) {
        error = name + ": " + e.what();
        return nullptr;
    }
    return Loader::parse(j, name, &params, error);
}

std::vector<std::string> catalogue(const std::string& dir)
{
    std::vector<std::string> files;
    std::error_code ec;
    for (const auto& sub : std::filesystem::directory_iterator(dir, ec)) {
        if (!sub.is_directory()) continue;
        for (const auto& file : std::filesystem::directory_iterator(sub.path(), ec))
            if (file.path().extension() == ".json") files.push_back(file.path().string());
    }
    std::sort(files.begin(), files.end());
    return files;
}

}  // namespace ctrlr
