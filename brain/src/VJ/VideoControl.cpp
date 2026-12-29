#include "VideoControl.hpp"

#include "MOD/ModSources.hpp"
#include "CORE/Parameters.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <utility>

/// @file VideoControl.cpp
/// @brief The C2's catalog protocol, the per-frame modulation sum, and routing persistence.

namespace {

constexpr auto pingInterval = std::chrono::seconds(3);  ///< /c2/list keep-alive period.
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

/// @brief The post effects, in their default order: the picture moved first, then recoloured.
/// The ids, keys and ranges must match the GLSL in eyes/c2/src/main.c (fx_<id>_<key>).
const VideoControl::Fx fxCatalog[VideoControl::fxCount] = {
    {"pixelate", "PIXELATE", 1, {{"size", "SIZE", 1.0f, 64.0f, 12.0f}, {}}},
    {"kaleido", "KALEIDO", 2, {{"segments", "SEGMENTS", 2.0f, 16.0f, 6.0f}, {"turn", "TURN", 0.0f, 1.0f, 0.0f}}},
    {"mirror", "MIRROR", 1, {{"axis", "AXIS", 0.0f, 2.99f, 0.0f}, {}}},
    {"zoom", "ZOOM", 2, {{"amount", "ZOOM", 0.25f, 4.0f, 1.0f}, {"turn", "TURN", -0.5f, 0.5f, 0.0f}}},
    {"wave", "WAVE", 2, {{"amount", "AMOUNT", 0.0f, 0.08f, 0.02f}, {"freq", "FREQ", 0.5f, 20.0f, 4.0f}}},
    {"vhs", "VHS", 2, {{"wear", "WEAR", 0.0f, 1.0f, 0.5f}, {"lines", "LINES", 0.0f, 1.0f, 0.5f}}},
    {"noise", "NOISE", 1, {{"amount", "AMOUNT", 0.0f, 1.0f, 0.25f}, {}}},
    {"solarize", "SOLARIZE", 1, {{"threshold", "THRESHOLD", 0.0f, 1.0f, 0.5f}, {}}},
    {"negative", "NEGATIVE", 1, {{"mix", "MIX", 0.0f, 1.0f, 1.0f}, {}}},
    {"posterize", "POSTERIZE", 1, {{"levels", "LEVELS", 2.0f, 16.0f, 4.0f}, {}}},
    {"hue", "HUE", 1, {{"shift", "SHIFT", 0.0f, 1.0f, 0.25f}, {}}},
    {"levels", "LEVELS", 2, {{"bright", "BRIGHT", -0.5f, 0.5f, 0.0f}, {"contrast", "CONTRAST", 0.0f, 3.0f, 1.0f}}},
    // the C2's analog grabber (a camera): MIX of it over the picture, KEY above 0 only where it is brighter
    {"camera", "CAMERA", 2, {{"mix", "MIX", 0.0f, 1.0f, 1.0f}, {"key", "KEY", 0.0f, 1.0f, 0.0f}}},
};

/// @brief Whether slot @p s exists: every shader slot, and the parameters an effect uses.
bool slotUsed(int s)
{
    if (s < 0 || s >= VideoControl::slotCount) return false;
    if (s < VideoControl::maxParams) return true;
    const int f = (s - VideoControl::maxParams) / VideoControl::fxParams;
    return (s - VideoControl::maxParams) % VideoControl::fxParams < fxCatalog[f].count;
}

int fxIndex(const std::string& id)
{
    for (int i = 0; i < VideoControl::fxCount; ++i)
        if (id == fxCatalog[i].id) return i;
    return -1;
}

}  // namespace

const VideoControl::Fx& VideoControl::fx(int index)
{
    return fxCatalog[std::clamp(index, 0, fxCount - 1)];
}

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
    // the post effects: an on/off switch each, and a slot per parameter it uses
    for (int f = 0; f < fxCount; ++f) {
        const Fx& e = fxCatalog[f];
        const std::string id = std::string("video.fx.") + e.id;
        fxOn[f] = &params.add(id, e.name, ParamKind::boolean, 0, 1, 1, 0, ParamRole::none, f);
        order[f] = f;
        for (int p = 0; p < e.count; ++p) {
            const FxParam& q = e.params[p];
            const int s = fxSlot(f, p);
            const std::string label = std::string(e.name) + " " + q.label;
            baseParams[s] = &params.add(id + "." + q.key, label, ParamKind::real, 0, 1, 0.01f,
                                        (q.def - q.min) / (q.max - q.min), ParamRole::none, s);
            for (int r = 0; r < maxRoutes; ++r)
                amountParams[s][r] = &params.add(id + "." + q.key + ".mod." + std::to_string(r),
                                                 label + " Mod " + std::to_string(r + 1),
                                                 ParamKind::real, -1, 1, 0.05f, 0.0f, ParamRole::none, s);
        }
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
    osc.send("/c2/list");
    osc.send("/c2/hud", {OscArg::real(remoteHudOn ? 1.0f : 0.0f)});   // again: the C2 may have restarted
    osc.send("/c2/camera", {OscArg::text(cameraWanted)});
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
        osc.send("/c2/shader", {OscArg::text(currentFile)});
}

void VideoControl::handle(const OscMessage& m)
{
    lastReply = SteadyClock::now();
    everReplied = true;

    if (m.path == "/c2/begin" && m.matches("ii")) {
        pending.clear();
        pendingParamCounts.clear();
        pendingCount = m.args[0].i;
        pendingCurrentIndex = m.args[1].i;
    } else if (m.path == "/c2/item" && (m.matches("isi") || m.matches("isif"))) {   // isif: with its average fps
        if (pendingCount >= 0 && m.args[0].i == static_cast<int>(pending.size())) {
            pending.push_back(Shader{m.args[1].s, displayName(m.args[1].s), {}, m.args.size() > 3 ? m.args[3].f : 0.0f});
            pendingParamCounts.push_back(std::clamp(m.args[2].i, 0, maxParams));
        }
    } else if (m.path == "/c2/param" && m.matches("iisfffs")) {
        const int s = m.args[0].i;
        if (pendingCount >= 0 && s >= 0 && s < static_cast<int>(pending.size())) {
            std::vector<ShaderParam>& list = pending[static_cast<std::size_t>(s)].params;
            if (m.args[1].i == static_cast<int>(list.size()) && m.args[1].i < maxParams)
                list.push_back(ShaderParam{m.args[2].s, m.args[6].s, m.args[3].f, m.args[4].f, m.args[5].f});
        }
    } else if (m.path == "/c2/end" && m.matches("i")) {
        // UDP may drop a packet: only adopt a catalog that arrived complete; else wait for the next ping.
        bool complete = pendingCount >= 0 && m.args[0].i == pendingCount &&
                        static_cast<int>(pending.size()) == pendingCount;
        for (std::size_t i = 0; complete && i < pending.size(); ++i)
            complete = static_cast<int>(pending[i].params.size()) == pendingParamCounts[i];
        if (complete)
            commitCatalog();
        pendingCount = -1;
    } else if (m.path == "/c2/touch" && m.matches("fff")) {
        touchX = std::clamp(m.args[0].f, 0.0f, 1.0f);
        touchY = std::clamp(m.args[1].f, 0.0f, 1.0f);
        touchDown = m.args[2].f > 0.5f;
        ++touchCount;
    } else if (m.path == "/c2/sfx" && m.matches("ifff")) {
        if (sfx.size() < 64)   // a flood from a confused peer stays bounded
            sfx.push_back(Sfx{m.args[0].i, std::clamp(m.args[1].f, -1.0f, 1.0f), std::clamp(m.args[2].f, 0.25f, 4.0f), std::clamp(m.args[3].f, 0.0f, 2.0f)});
    } else if (m.path == "/c2/pv" && m.matches("iiiib")) {
        // rows of the C2's picture, RGB565 big-endian; a frame is done with its last rows (a lost
        // packet leaves the rows from the frame before)
        const int w = m.args[1].i, h = m.args[2].i, row = m.args[3].i;
        const std::string& b = m.args[4].s;
        if (w <= 0 || h <= 0 || w > 640 || h > 480 || row < 0 || row >= h || b.size() % (static_cast<std::size_t>(w) * 2) != 0)
            return;
        if (w != pvWidth || h != pvHeight) {
            pvWidth = w, pvHeight = h;
            pvPixels.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4, 0);
        }
        pvFrame = m.args[0].i;
        const int rows = std::min(static_cast<int>(b.size() / (static_cast<std::size_t>(w) * 2)), h - row);
        const auto* in = reinterpret_cast<const unsigned char*>(b.data());
        std::uint8_t* out = pvPixels.data() + static_cast<std::size_t>(row) * static_cast<std::size_t>(w) * 4;
        for (int i = 0; i < rows * w; ++i, in += 2, out += 4) {
            const unsigned v = static_cast<unsigned>(in[0]) << 8 | in[1];
            const unsigned r = v >> 11, g = (v >> 5) & 63u, bl = v & 31u;
            out[0] = static_cast<std::uint8_t>(r << 3 | r >> 2);
            out[1] = static_cast<std::uint8_t>(g << 2 | g >> 4);
            out[2] = static_cast<std::uint8_t>(bl << 3 | bl >> 2);
            out[3] = 255;
        }
        if (row + rows >= h) {
            ++pvDone;
            pvAt = SteadyClock::now();
        }
    } else if (m.path == "/c2/stats" && m.matches("ssssssss")) {
        statLines.clear();
        for (const OscArg& a : m.args)
            statLines.push_back(a.s);
        statsAt = SteadyClock::now();
    } else if (m.path == "/c2/cams" && m.args.size() >= 3 && m.args.size() % 2 == 1 && m.matches(std::string(m.args.size(), 's').c_str())) {
        cameraOpen = m.args[1].s;
        cameraFault = m.args[2].s;
        cameraList.clear();
        for (std::size_t i = 3; i + 1 < m.args.size(); i += 2)
            cameraList.push_back(Camera{m.args[i].s, m.args[i + 1].s});
    } else if (m.path == "/c2/size" && m.matches("ii")) {
        if (m.args[0].i > 0 && m.args[1].i > 0) aspect = static_cast<float>(m.args[0].i) / static_cast<float>(m.args[1].i);
    } else if (m.path == "/c2/current" && m.matches("s")) {
        zeroCurrent = m.args[0].s;
        if (zeroCurrent == currentFile)
            c2Error.clear();
    } else if (m.path == "/c2/error" && m.matches("s")) {
        c2Error = m.args[0].s;
    }
}

void VideoControl::watch(bool preview, bool stats)
{
    watchPreview = preview;
    watchStats = stats;
    watchedAt = SteadyClock::now();
}

bool VideoControl::preview(std::vector<std::uint8_t>& rgba, int& width, int& height, std::uint64_t& seen) const
{
    if (pvDone == seen || pvPixels.empty())
        return false;
    seen = pvDone;
    rgba = pvPixels;
    width = pvWidth;
    height = pvHeight;
    return true;
}

bool VideoControl::previewLive() const
{
    return pvDone > 0 && SteadyClock::now() - pvAt < std::chrono::seconds(1);
}

std::vector<std::string> VideoControl::stats() const
{
    if (statLines.empty() || SteadyClock::now() - statsAt > std::chrono::seconds(2))
        return {};
    return statLines;
}

void VideoControl::selectCamera(const std::string& id)
{
    const std::string wanted = id.empty() ? "auto" : id;
    if (wanted != cameraWanted) {
        cameraWanted = wanted;
        save();
    }
    osc.send("/c2/camera", {OscArg::text(cameraWanted)});
}

void VideoControl::setRemoteHud(bool on)
{
    remoteHudOn = on;
    osc.send("/c2/hud", {OscArg::real(on ? 1.0f : 0.0f)});
}

std::string VideoControl::Shader::listName() const
{
    if (fps < 0.5f)
        return name;
    char text[16];
    std::snprintf(text, sizeof text, "%.0f FPS  ", static_cast<double>(fps));
    return text + name;   // in front: the lists cut a long name short at its end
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
        // nothing chosen yet, or the chosen shader is gone: follow what the C2 runs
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

void VideoControl::resolveSources()
{
    for (auto& slot : routes)
        for (Route& r : slot)
            if (r.source < 0) r.source = sources.find(r.key);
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
    for (int f = 0; f < fxCount; ++f)
        if (fxOn[f]) fxOnGen[f] = fxOn[f]->generation();
    for (int s = 0; s < slotCount; ++s) {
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
    return *baseParams[static_cast<std::size_t>(slotUsed(slot) ? slot : 0)];
}

Parameter& VideoControl::amount(int slot, int route)
{
    return *amountParams[static_cast<std::size_t>(slotUsed(slot) ? slot : 0)]
                        [static_cast<std::size_t>(std::clamp(route, 0, maxRoutes - 1))];
}

int VideoControl::slotOf(const std::string& id) const
{
    for (int s = 0; s < slotCount; ++s)
        if (slotUsed(s) && baseParams[static_cast<std::size_t>(s)] && baseParams[static_cast<std::size_t>(s)]->id() == id) return s;
    return -1;
}

int VideoControl::routeCount(int slot) const
{
    return slotUsed(slot) ? static_cast<int>(routes[static_cast<std::size_t>(slot)].size()) : 0;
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
    if (!slotUsed(slot) || routeCount(slot) >= maxRoutes || source < 0 || source >= sources.count())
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
    return slotUsed(slot) ? outputs[static_cast<std::size_t>(slot)] : 0.0f;
}

float VideoControl::outputValue(int slot) const
{
    return slotUsed(slot) ? slotMin(slot) + output(slot) * (slotMax(slot) - slotMin(slot)) : 0.0f;
}

std::string VideoControl::slotLabel(int slot) const
{
    if (!slotUsed(slot)) return std::string();
    if (slot >= maxParams)
        return fxCatalog[(slot - maxParams) / fxParams].params[(slot - maxParams) % fxParams].label;
    const Shader* shader = current();
    return shader && slot < static_cast<int>(shader->params.size()) ? shader->params[static_cast<std::size_t>(slot)].label : std::string();
}

float VideoControl::slotMin(int slot) const
{
    if (slot >= maxParams && slotUsed(slot))
        return fxCatalog[(slot - maxParams) / fxParams].params[(slot - maxParams) % fxParams].min;
    const Shader* shader = current();
    return shader && slot >= 0 && slot < static_cast<int>(shader->params.size()) ? shader->params[static_cast<std::size_t>(slot)].min : 0.0f;
}

float VideoControl::slotMax(int slot) const
{
    if (slot >= maxParams && slotUsed(slot))
        return fxCatalog[(slot - maxParams) / fxParams].params[(slot - maxParams) % fxParams].max;
    const Shader* shader = current();
    return shader && slot >= 0 && slot < static_cast<int>(shader->params.size()) ? shader->params[static_cast<std::size_t>(slot)].max : 1.0f;
}

// ---- post effects ----------------------------------------------------------

bool VideoControl::fxEnabled(int index) const
{
    return index >= 0 && index < fxCount && fxOn[index] && fxOn[index]->boolValue();
}

void VideoControl::setFxEnabled(int index, bool on)
{
    if (index >= 0 && index < fxCount && fxOn[index])
        fxOn[index]->set(on ? 1.0f : 0.0f);   // noticed (and saved) in update()
}

Parameter& VideoControl::fxSwitch(int index)
{
    return *fxOn[static_cast<std::size_t>(std::clamp(index, 0, fxCount - 1))];
}

void VideoControl::moveFx(int index, int delta)
{
    const auto at = std::find(order.begin(), order.end(), index);
    if (at == order.end()) return;
    const int from = static_cast<int>(at - order.begin());
    const int to = std::clamp(from + delta, 0, fxCount - 1);
    if (to == from) return;
    const int moved = order[from];
    if (to > from) std::copy(order.begin() + from + 1, order.begin() + to + 1, order.begin() + from);
    else std::copy_backward(order.begin() + to, order.begin() + from, order.begin() + from + 1);
    order[to] = moved;
    markDirty();
}

std::string VideoControl::fxChain() const
{
    std::string chain;
    for (int f : order)
        if (fxEnabled(f)) chain += (chain.empty() ? "" : " ") + std::string(fxCatalog[f].id);
    return chain;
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
    // the picture and the stats, while the VIDEO page shows them: asked again every second
    const bool watched = now - watchedAt < std::chrono::milliseconds(500) && (watchPreview || watchStats);
    if (osc.active() && watched && now - watchSentAt >= std::chrono::seconds(1)) {
        watchSentAt = now;
        osc.send("/c2/watch", {OscArg::integer(watchPreview ? 1 : 0), OscArg::integer(watchStats ? 1 : 0)});
    }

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
    for (int f = 0; f < fxCount; ++f)
        if (fxOn[f]->generation() != fxOnGen[f]) {
            fxOnGen[f] = fxOn[f]->generation();
            markDirty();
        }
    for (int s = 0; s < slotCount; ++s) {
        if (!slotUsed(s)) continue;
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
    // the post effects: the chain when it changes (and now and then, for a C2 that restarted),
    // then the enabled ones' parameters
    const std::string chain = fxChain();
    if (osc.active() && (chain != fxSent || now - fxSentAt >= pingInterval)) {
        osc.send("/c2/fx", {OscArg::text(chain)});
        fxSent = chain;
        fxSentAt = now;
    }
    for (int f = 0; f < fxCount; ++f) {
        const bool on = fxEnabled(f);
        for (int p = 0; p < fxCatalog[f].count; ++p) {
            const int s = fxSlot(f, p);
            float t = baseParams[s]->value();
            for (std::size_t r = 0; r < routes[s].size(); ++r)
                t += amountParams[s][r]->value() * sources.value(routes[s][r].source);
            outputs[s] = std::clamp(t, 0.0f, 1.0f);
            if (on)
                osc.sendFloat(std::string("/fx_") + fxCatalog[f].id + "_" + fxCatalog[f].params[p].key, outputValue(s));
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
    // the post effects (every shader shares them), before any shader's section
    out << "fxorder";
    for (int f : order) out << ' ' << fxCatalog[f].id;
    out << '\n';
    for (int f = 0; f < fxCount; ++f) {
        const Fx& e = fxCatalog[f];
        out << "fx " << e.id << ' ' << (fxEnabled(f) ? 1 : 0);
        for (int p = 0; p < e.count; ++p) out << ' ' << baseParams[fxSlot(f, p)]->value();
        out << '\n';
        for (int p = 0; p < e.count; ++p) {
            const int s = fxSlot(f, p);
            for (std::size_t r = 0; r < routes[s].size(); ++r)
                out << "fxroute " << e.id << ' ' << p << ' ' << routes[s][r].key << ' ' << amountParams[s][r]->value() << '\n';
        }
    }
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
        out << "# twonk visualizer routing (VideoControl)\n" << "camera=" << cameraWanted << '\n' << text;
}

void VideoControl::readFx(const std::string& line, bool& seen)
{
    std::istringstream fields(line);
    std::string kind, id;
    fields >> kind;
    if (kind == "fxorder") {
        std::array<int, fxCount> next{};
        std::array<bool, fxCount> placed{};
        int n = 0;
        while (fields >> id) {
            const int f = fxIndex(id);
            if (f >= 0 && !placed[f]) next[n++] = f, placed[f] = true;
        }
        for (int f = 0; f < fxCount; ++f)   // effects the text does not know (newer ones): last
            if (!placed[f]) next[n++] = f;
        order = next;
        return;
    }
    if (!(fields >> id)) return;
    const int f = fxIndex(id);
    if (f < 0 || !fxOn[f]) return;
    if (!seen) {   // the text has effects: they replace the live ones (switches, bases, routes)
        seen = true;
        for (int g = 0; g < fxCount; ++g) {
            fxOn[g]->set(0.0f);
            for (int p = 0; p < fxCatalog[g].count; ++p) {
                const int s = fxSlot(g, p);
                routes[s].clear();
                for (Parameter* a : amountParams[s]) a->set(0.0f);
            }
        }
    }
    if (kind == "fx") {
        int on = 0;
        fields >> on;
        fxOn[f]->set(on ? 1.0f : 0.0f);
        for (int p = 0; p < fxCatalog[f].count; ++p) {
            float b = 0.0f;
            if (fields >> b) baseParams[fxSlot(f, p)]->set(std::clamp(b, 0.0f, 1.0f));
        }
    } else if (kind == "fxroute") {
        int p = -1;
        std::string key;
        float value = 0.0f;
        if (fields >> p >> key >> value && p >= 0 && p < fxCatalog[f].count) {
            const int s = fxSlot(f, p);
            if (static_cast<int>(routes[s].size()) < maxRoutes) {
                amountParams[s][routes[s].size()]->set(std::clamp(value, -1.0f, 1.0f));
                routes[s].push_back(Route{key, sources.find(key)});
            }
        }
    }
}

void VideoControl::readRouting(std::istream& in)
{
    presets.clear();
    bool fxSeen = false;
    Preset* preset = nullptr;
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#')
            continue;
        if (line.rfind("shader=", 0) == 0) {
            currentFile = line.substr(7);
        } else if (line.rfind("fx", 0) == 0) {
            readFx(line, fxSeen);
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
    in.clear();
    in.seekg(0);
    for (std::string line; std::getline(in, line);)
        if (line.rfind("camera=", 0) == 0 && line.size() > 7) cameraWanted = line.substr(7);
    loadLive();
    dirty = false;
}
