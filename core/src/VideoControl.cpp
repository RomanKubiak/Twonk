#include "VideoControl.hpp"

#include "ModSources.hpp"
#include "Parameters.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <utility>

/// @file VideoControl.cpp
/// @brief Zero catalog protocol, the per-frame modulation sum, and routing persistence.

namespace {

constexpr auto pingInterval = std::chrono::seconds(3);  ///< /zero/list keep-alive period.
constexpr auto onlineTimeout = std::chrono::seconds(7); ///< No reply for this long = offline.
constexpr auto saveDelay = std::chrono::seconds(1);     ///< Debounce for writing the config.

/// @brief "rgb_axes.frag" -> "RGB AXES".
std::string displayName(const std::string& file)
{
    std::string name = file.substr(0, file.rfind('.'));
    for (char& c : name)
        c = c == '_' || c == '-' ? ' ' : static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return name;
}

}  // namespace

VideoControl::VideoControl(Parameters& params, ModSources& sources, OscSender& osc)
    : params(params)
    , sources(sources)
    , osc(osc)
{
}

void VideoControl::registerParameters()
{
    shaderParam = &params.add("video.shader", "Shader", ParamKind::integer, 0, 0, 1, 0, ParamRole::none, -1);
    for (int s = 0; s < maxParams; ++s) {
        const std::string id = "video.param." + std::to_string(s);
        baseParams[s] = &params.add(id, "P" + std::to_string(s + 1), ParamKind::real, 0, 1, 0.01f, 0.5f,
                                    ParamRole::none, s);
        for (int r = 0; r < maxRoutes; ++r)
            amountParams[s][r] = &params.add(id + ".mod." + std::to_string(r),
                                             "P" + std::to_string(s + 1) + " Mod " + std::to_string(r + 1),
                                             ParamKind::real, -1, 1, 0.05f, 0.0f, ParamRole::none, s);
    }
    resyncGenerations();
}

void VideoControl::setConfigPath(std::string path)
{
    configPath = std::move(path);
    load();
}

// ---- link ------------------------------------------------------------------

void VideoControl::refresh()
{
    osc.send("/zero/list");
    lastPing = SteadyClock::now();
    everPinged = true;
}

VideoControl::Link VideoControl::link() const
{
    if (!osc.active())
        return Link::noTarget;
    return everReplied && SteadyClock::now() - lastReply < onlineTimeout ? Link::online : Link::offline;
}

void VideoControl::requestShader()
{
    if (!currentFile.empty() && zeroCurrent != currentFile)
        osc.send("/zero/shader", {OscArg::text(currentFile)});
}

void VideoControl::handle(const OscMessage& m)
{
    lastReply = SteadyClock::now();
    everReplied = true;

    if (m.path == "/zero/begin" && m.matches("ii")) {
        pending.clear();
        pendingParamCounts.clear();
        pendingCount = m.args[0].i;
        pendingCurrentIndex = m.args[1].i;
    } else if (m.path == "/zero/item" && m.matches("isi")) {
        if (pendingCount >= 0 && m.args[0].i == static_cast<int>(pending.size())) {
            pending.push_back(Shader{m.args[1].s, displayName(m.args[1].s), {}});
            pendingParamCounts.push_back(std::clamp(m.args[2].i, 0, maxParams));
        }
    } else if (m.path == "/zero/param" && m.matches("iisfffs")) {
        const int s = m.args[0].i;
        if (pendingCount >= 0 && s >= 0 && s < static_cast<int>(pending.size())) {
            std::vector<ShaderParam>& list = pending[static_cast<std::size_t>(s)].params;
            if (m.args[1].i == static_cast<int>(list.size()) && m.args[1].i < maxParams)
                list.push_back(ShaderParam{m.args[2].s, m.args[6].s, m.args[3].f, m.args[4].f, m.args[5].f});
        }
    } else if (m.path == "/zero/end" && m.matches("i")) {
        // UDP may drop a packet: only adopt a catalog that arrived complete; else wait for the next ping.
        bool complete = pendingCount >= 0 && m.args[0].i == pendingCount &&
                        static_cast<int>(pending.size()) == pendingCount;
        for (std::size_t i = 0; complete && i < pending.size(); ++i)
            complete = static_cast<int>(pending[i].params.size()) == pendingParamCounts[i];
        if (complete)
            commitCatalog();
        pendingCount = -1;
    } else if (m.path == "/zero/size" && m.matches("ii")) {
        if (m.args[0].i > 0 && m.args[1].i > 0) aspect = static_cast<float>(m.args[0].i) / static_cast<float>(m.args[1].i);
    } else if (m.path == "/zero/current" && m.matches("s")) {
        zeroCurrent = m.args[0].s;
        if (zeroCurrent == currentFile)
            zeroError.clear();
    } else if (m.path == "/zero/error" && m.matches("s")) {
        zeroError = m.args[0].s;
    }
}

void VideoControl::commitCatalog()
{
    catalog = std::move(pending);
    pending.clear();
    const int n = static_cast<int>(catalog.size());
    zeroCurrent = pendingCurrentIndex >= 0 && pendingCurrentIndex < n
        ? catalog[static_cast<std::size_t>(pendingCurrentIndex)].file : std::string();
    shaderParam->setRange(0.0f, static_cast<float>(std::max(0, n - 1)));
    if (n == 0) {
        resyncGenerations();
        return;
    }

    int index = findShader(currentFile);
    if (index < 0) {
        // nothing chosen yet, or the chosen shader is gone: follow what the Zero runs
        index = pendingCurrentIndex >= 0 && pendingCurrentIndex < n ? pendingCurrentIndex : 0;
        switchTo(catalog[static_cast<std::size_t>(index)].file);
    } else if (liveFromDefaults) {
        loadLive();  // now that the shader's own defaults are known
    }
    shaderParam->set(static_cast<float>(index));
    resyncGenerations();
    requestShader();
}

int VideoControl::findShader(const std::string& file) const
{
    for (std::size_t i = 0; i < catalog.size(); ++i)
        if (catalog[i].file == file)
            return static_cast<int>(i);
    return -1;
}

int VideoControl::currentShader() const
{
    return findShader(currentFile);
}

const VideoControl::Shader* VideoControl::current() const
{
    const int i = currentShader();
    return i >= 0 ? &catalog[static_cast<std::size_t>(i)] : nullptr;
}

void VideoControl::selectShader(int index)
{
    if (index >= 0 && index < static_cast<int>(catalog.size()))
        shaderParam->set(static_cast<float>(index));  // applied in update(), like a MIDI/HUI change
}

// ---- presets ---------------------------------------------------------------

void VideoControl::switchTo(const std::string& file)
{
    if (file == currentFile)
        return;
    storeLive();
    currentFile = file;
    loadLive();
    markDirty();
}

void VideoControl::storeLive()
{
    if (currentFile.empty())
        return;
    // placeholder values from before the catalog arrived, untouched: not worth remembering
    if (liveFromDefaults && !dirty && presets.find(currentFile) == presets.end())
        return;
    Preset& preset = presets[currentFile];
    for (int s = 0; s < maxParams; ++s) {
        preset.base[s] = baseParams[s]->value();
        preset.routes[s].clear();
        for (std::size_t r = 0; r < routes[s].size(); ++r)
            preset.routes[s].emplace_back(routes[s][r].key, amountParams[s][r]->value());
    }
}

void VideoControl::loadLive()
{
    const Shader* meta = current();
    const auto it = presets.find(currentFile);
    for (int s = 0; s < maxParams; ++s) {
        routes[s].clear();
        float base = 0.5f;
        if (it != presets.end()) {
            base = it->second.base[s];
            for (const auto& [key, value] : it->second.routes[s]) {
                if (static_cast<int>(routes[s].size()) >= maxRoutes)
                    break;
                amountParams[s][routes[s].size()]->set(value);
                routes[s].push_back(Route{key, sources.find(key)});
            }
        } else if (meta && s < static_cast<int>(meta->params.size())) {
            const ShaderParam& p = meta->params[static_cast<std::size_t>(s)];
            base = p.max > p.min ? (p.def - p.min) / (p.max - p.min) : 0.0f;
        }
        baseParams[s]->set(base);
        for (std::size_t r = routes[s].size(); r < static_cast<std::size_t>(maxRoutes); ++r)
            amountParams[s][r]->set(0.0f);
    }
    liveFromDefaults = it == presets.end() && meta == nullptr;
    resyncGenerations();
}

void VideoControl::resyncGenerations()
{
    if (shaderParam)
        shaderGen = shaderParam->generation();
    for (int s = 0; s < maxParams; ++s) {
        if (!baseParams[s])
            continue;
        baseGen[s] = baseParams[s]->generation();
        for (int r = 0; r < maxRoutes; ++r)
            amountGen[s][r] = amountParams[s][r]->generation();
    }
}

void VideoControl::markDirty()
{
    ++editCount;
    if (!dirty)
        dirtySince = SteadyClock::now();
    dirty = true;
}

// ---- routes ----------------------------------------------------------------

Parameter& VideoControl::base(int slot)
{
    return *baseParams[static_cast<std::size_t>(std::clamp(slot, 0, maxParams - 1))];
}

Parameter& VideoControl::amount(int slot, int route)
{
    return *amountParams[static_cast<std::size_t>(std::clamp(slot, 0, maxParams - 1))]
                        [static_cast<std::size_t>(std::clamp(route, 0, maxRoutes - 1))];
}

int VideoControl::routeCount(int slot) const
{
    return slot >= 0 && slot < maxParams ? static_cast<int>(routes[slot].size()) : 0;
}

int VideoControl::routeSource(int slot, int route) const
{
    return route >= 0 && route < routeCount(slot) ? routes[slot][static_cast<std::size_t>(route)].source : -1;
}

const std::string& VideoControl::routeKey(int slot, int route) const
{
    static const std::string none;
    return route >= 0 && route < routeCount(slot) ? routes[slot][static_cast<std::size_t>(route)].key : none;
}

int VideoControl::addRoute(int slot, int source)
{
    if (slot < 0 || slot >= maxParams || routeCount(slot) >= maxRoutes || source < 0 || source >= sources.count())
        return -1;
    const int r = routeCount(slot);
    routes[slot].push_back(Route{sources.at(source).key, source});
    amountParams[slot][r]->set(0.5f);
    markDirty();
    return r;
}

void VideoControl::setRouteSource(int slot, int route, int source)
{
    if (route < 0 || route >= routeCount(slot) || source < 0 || source >= sources.count())
        return;
    routes[slot][static_cast<std::size_t>(route)] = Route{sources.at(source).key, source};
    markDirty();
}

void VideoControl::removeRoute(int slot, int route)
{
    const int n = routeCount(slot);
    if (route < 0 || route >= n)
        return;
    routes[slot].erase(routes[slot].begin() + route);
    for (int r = route; r < n - 1; ++r)
        amountParams[slot][r]->set(amountParams[slot][r + 1]->value());
    amountParams[slot][n - 1]->set(0.0f);
    markDirty();
}

float VideoControl::output(int slot) const
{
    return slot >= 0 && slot < maxParams ? outputs[slot] : 0.0f;
}

float VideoControl::outputValue(int slot) const
{
    const Shader* shader = current();
    if (!shader || slot < 0 || slot >= static_cast<int>(shader->params.size()))
        return 0.0f;
    const ShaderParam& p = shader->params[static_cast<std::size_t>(slot)];
    return p.min + outputs[slot] * (p.max - p.min);
}

// ---- per frame -------------------------------------------------------------

void VideoControl::update()
{
    if (!shaderParam)
        return;
    const SteadyClock::time_point now = SteadyClock::now();

    OscMessage message;
    while (osc.receive(message))
        handle(message);
    if (osc.active() && (!everPinged || now - lastPing >= pingInterval))
        refresh();

    // the shader choice arrives as a parameter change (UI, MIDI, HUI alike)
    if (shaderParam->generation() != shaderGen) {
        shaderGen = shaderParam->generation();
        const int index = shaderParam->intValue();
        if (index >= 0 && index < static_cast<int>(catalog.size()) &&
            catalog[static_cast<std::size_t>(index)].file != currentFile) {
            switchTo(catalog[static_cast<std::size_t>(index)].file);
            requestShader();
        }
    }
    for (int s = 0; s < maxParams; ++s) {
        if (baseParams[s]->generation() != baseGen[s]) {
            baseGen[s] = baseParams[s]->generation();
            markDirty();
        }
        for (int r = 0; r < maxRoutes; ++r) {
            if (amountParams[s][r]->generation() != amountGen[s][r]) {
                amountGen[s][r] = amountParams[s][r]->generation();
                if (r < routeCount(s))
                    markDirty();
            }
        }
    }

    // base + sum(amount * source), clamped, then sent in the shader's own units
    const Shader* shader = current();
    for (int s = 0; s < maxParams; ++s) {
        float t = baseParams[s]->value();
        for (std::size_t r = 0; r < routes[s].size(); ++r)
            t += amountParams[s][r]->value() * sources.value(routes[s][r].source);
        outputs[s] = std::clamp(t, 0.0f, 1.0f);
        if (shader && s < static_cast<int>(shader->params.size())) {
            const ShaderParam& p = shader->params[static_cast<std::size_t>(s)];
            osc.sendFloat("/" + p.uniform, p.min + outputs[s] * (p.max - p.min));
        }
    }

    if (dirty && now - dirtySince >= saveDelay)
        save();
}

// ---- persistence -----------------------------------------------------------

std::string VideoControl::routingText()
{
    storeLive();
    std::ostringstream out;
    out << "shader=" << currentFile << "\n";
    for (const auto& [file, preset] : presets) {
        out << "[" << file << "]\nbase";
        for (float b : preset.base)
            out << ' ' << b;
        out << '\n';
        for (int s = 0; s < maxParams; ++s)
            for (const auto& [key, value] : preset.routes[s])
                out << "route " << s << ' ' << key << ' ' << value << '\n';
    }
    return out.str();
}

void VideoControl::setRoutingText(const std::string& text)
{
    std::istringstream in(text);
    readRouting(in);
    loadLive();
    const int index = findShader(currentFile);
    if (index >= 0 && shaderParam)
        shaderParam->set(static_cast<float>(index));
    resyncGenerations();
    requestShader();
    markDirty();  // so video.conf follows the session that was opened
}

void VideoControl::save()
{
    const std::string text = routingText();
    dirty = false;
    if (configPath.empty())
        return;
    std::ofstream out(configPath);
    if (out)
        out << "# groovecan visualizer routing (VideoControl)\n" << text;
}

void VideoControl::readRouting(std::istream& in)
{
    presets.clear();
    Preset* preset = nullptr;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        if (line.rfind("shader=", 0) == 0) {
            currentFile = line.substr(7);
        } else if (line.front() == '[' && line.back() == ']') {
            preset = &presets[line.substr(1, line.size() - 2)];
        } else if (preset) {
            std::istringstream fields(line);
            std::string kind;
            fields >> kind;
            if (kind == "base") {
                for (float& b : preset->base)
                    if (!(fields >> b))
                        break;
            } else if (kind == "route") {
                int slot = -1;
                std::string key;
                float value = 0.0f;
                if (fields >> slot >> key >> value && slot >= 0 && slot < maxParams)
                    preset->routes[slot].emplace_back(key, std::clamp(value, -1.0f, 1.0f));
            }
        }
    }
}

void VideoControl::load()
{
    if (configPath.empty())
        return;
    std::ifstream in(configPath);
    if (!in)
        return;
    readRouting(in);
    loadLive();
    dirty = false;
}
