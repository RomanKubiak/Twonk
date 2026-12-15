#include "VideoView.hpp"

#include "Widgets/Overlay.hpp"

#include "ModSources.hpp"
#include "Parameters.hpp"
#include "Theme.hpp"
#include "VideoCapture.hpp"
#include "VideoControl.hpp"
#include <SDL.h>
#include "Widgets.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>

/// @file VideoView.cpp
/// @brief Shader selection, the parameter grid, the route editor and the two pickers.

namespace {

using widgets::ScrollStyle;

/// @brief A thin horizontal level bar (live source / output readout).
void meter(ImVec2 min, ImVec2 max, float value01)
{
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->AddRectFilled(min, max, Theme::ink(Theme::idleAlpha), Theme::px(3.0f));
    const float x = min.x + (max.x - min.x) * std::clamp(value01, 0.0f, 1.0f);
    if (x > min.x + 1.0f)
        drawList->AddRectFilled(min, ImVec2(x, max.y), Theme::accent(0.85f), Theme::px(3.0f));
}

std::string upper(const std::string& s)
{
    std::string out = s;
    for (char& c : out)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

/// @brief "AUDIO  BASS" for a source, or "? key" when a saved source no longer exists.
std::string sourceName(const ModSources& sources, int source, const std::string& key)
{
    if (source < 0 || source >= sources.count())
        return "? " + key;
    const ModSource& s = sources.at(source);
    return s.group + "  " + s.label;
}

/// @brief Format a shader value compactly ("1.35", "12.0", "250").
void valueText(char* out, std::size_t size, float v)
{
    const float a = std::fabs(v);
    std::snprintf(out, size, a >= 100.0f ? "%.0f" : a >= 10.0f ? "%.1f" : "%.2f", static_cast<double>(v));
}

}  // namespace

VideoView::VideoView(VideoControl& video, ModSources& sources, VideoCapture& grabber)
    : video(video)
    , sources(sources)
    , grabber(grabber)
{
}

VideoView::~VideoView()
{
    if (texture) SDL_DestroyTexture(texture);
    if (streamTexture) SDL_DestroyTexture(streamTexture);
}

void VideoView::drawPreview(ImVec2 pos, ImVec2 size)
{
    const VideoCapture::Status st = grabber.status();
    // the grabber when it has frames; else the C2's own picture, smaller, over the network
    const bool grabbing = st.open && st.frames > 0 && st.fps >= 1.0;
    video.watch(!grabbing, statsShown);
    if (renderer && video.preview(streamPixels, streamW, streamH, streamSeen)) {
        int tw = 0, th = 0;
        if (streamTexture) SDL_QueryTexture(streamTexture, nullptr, nullptr, &tw, &th);
        if (!streamTexture || tw != streamW || th != streamH) {
            if (streamTexture) SDL_DestroyTexture(streamTexture);
            streamTexture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, streamW, streamH);
        }
        if (streamTexture) SDL_UpdateTexture(streamTexture, nullptr, streamPixels.data(), streamW * 4);
    }
    const bool streaming = !grabbing && streamTexture && video.previewLive();
    const ImVec4 in = widgets::groupBox(pos, size, streaming ? "PREVIEW  -  the C2 over the network (no grabber frames)"
                                                   : !st.open ? "GRABBER" : st.hdmi ? "GRABBER  -  HDMI (the C2's output)" : "GRABBER  -  analog");
    ImDrawList* d = ImGui::GetWindowDrawList();
    // the picture: the newest frame into the texture, drawn in the picture's shape (an HDMI
    // grabber squeezes 16:9 into its 720 x 576 frame) or the one picked
    if (renderer && grabber.latest(pixels, textureW, textureH, seenFrame)) {
        int tw = 0, th = 0;
        if (texture) SDL_QueryTexture(texture, nullptr, nullptr, &tw, &th);
        if (!texture || tw != textureW || th != textureH) {
            if (texture) SDL_DestroyTexture(texture);
            texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, textureW, textureH);
        }
        if (texture) SDL_UpdateTexture(texture, nullptr, pixels.data(), textureW * 4);
    }
    const float frameAspect = textureW > 0 && textureH > 0 ? static_cast<float>(textureW) / static_cast<float>(textureH) : 16.0f / 9.0f;
    const float aspect = previewAspect == 1 ? 16.0f / 9.0f
                         : previewAspect == 2 ? 4.0f / 3.0f
                         : streaming ? video.pictureAspect()
                         : previewAspect == 3 || st.aspect <= 0.0f ? frameAspect
                                                                   : st.aspect;
    const float statsH = Theme::px(150.0f);
    // a box the tallest shape (FRAME, 5:4) fills, so the numbers and ASPECT under it stay put
    const float boxH = std::min((in.z - in.x) / 1.25f, in.w - in.y - statsH);
    float pw = in.z - in.x, ph = pw / aspect;
    if (ph > boxH) ph = boxH, pw = ph * aspect;
    const ImVec2 p0(in.x + (in.z - in.x - pw) * 0.5f, in.y + (boxH - ph) * 0.5f), p1(p0.x + pw, p0.y + ph);
    d->AddRectFilled(p0, p1, IM_COL32(8, 8, 10, 255), Theme::px(4.0f));
    if (streaming)
        d->AddImage(static_cast<ImTextureID>(reinterpret_cast<std::intptr_t>(streamTexture)), p0, p1);
    else if (texture && st.open)
        d->AddImage(static_cast<ImTextureID>(reinterpret_cast<std::intptr_t>(texture)), p0, p1);
    // what is wrong, over the picture, in plain words
    const bool black = st.open && st.frames > 0 && st.lumaMax < 24.0f;
    const char* verdict = streaming ? nullptr
                          : !st.open ? "NO GRABBER" : st.frames == 0 || st.fps < 1.0 ? "NO FRAMES" : black ? "NO SIGNAL  -  the frames are pure black" : nullptr;
    if (verdict)
        widgets::textCentered(p0, p1, verdict, Theme::px(18.0f), IM_COL32(240, 120, 90, 255));
    // the C2's stats, top right over the picture (its own screen shows them only with C2 OSD)
    if (statsShown) {
        const std::vector<std::string> lines = video.stats();
        if (!lines.empty()) {
            const float lh = Theme::px(15.0f), fs = Theme::px(12.0f), bw = Theme::px(300.0f);
            const ImVec2 b0(std::max(p0.x, p1.x - bw - Theme::px(6.0f)), p0.y + Theme::px(6.0f));
            const ImVec2 b1(p1.x - Theme::px(6.0f), b0.y + lh * static_cast<float>(lines.size()) + Theme::px(8.0f));
            d->AddRectFilled(b0, b1, IM_COL32(0, 0, 0, 170), Theme::px(4.0f));
            for (std::size_t i = 0; i < lines.size(); ++i) {
                const float y = b0.y + Theme::px(4.0f) + lh * static_cast<float>(i);
                widgets::textLeft(ImVec2(b0.x + Theme::px(6.0f), y), ImVec2(b1.x, y + lh), lines[i].c_str(), fs, IM_COL32(235, 235, 235, 255));
            }
        }
    }

    // the numbers: device, format, rate, brightness - and the brightness histogram
    const float sy = in.y + boxH + Theme::px(8.0f);
    // the shape to show it in: the grabber's (AUTO) or one picked, for a source that isn't 16:9
    static const char* const aspects[] = {"AUTO", "16:9", "4:3", "FRAME"};
    const ImVec2 ab(Theme::px(96.0f), Theme::px(36.0f));
    ImGui::SetCursorScreenPos(ImVec2(in.z - ab.x, sy));
    if (widgets::button("aspect", aspects[previewAspect], ab, previewAspect != 0))
        previewAspect = (previewAspect + 1) % 4;
    // the C2's stats: over this preview, and on the C2's own screen
    const ImVec2 sb(Theme::px(96.0f), Theme::px(36.0f));
    ImGui::SetCursorScreenPos(ImVec2(in.z - ab.x - Theme::px(8.0f) - sb.x, sy));
    if (widgets::button("stats", "STATS", sb, statsShown))
        statsShown = !statsShown;
    ImGui::SetCursorScreenPos(ImVec2(in.z - ab.x - Theme::px(16.0f) - 2.0f * sb.x, sy));
    if (widgets::button("c2osd", "C2 OSD", sb, video.remoteHud()))
        video.setRemoteHud(!video.remoteHud());
    const float textEnd = in.z - ab.x - Theme::px(24.0f) - 2.0f * sb.x;
    char line[160];
    if (streaming)
        std::snprintf(line, sizeof line, "the C2's picture, %d x %d, over the network: %s", streamW, streamH,
                      st.open ? "the grabber has no frames" : "no grabber");
    else if (st.open)
        std::snprintf(line, sizeof line, "%s  %s  %s%s  %.1f fps  %llu frames", st.device.c_str(), st.card.c_str(), st.hdmi ? "HDMI " : "",
                      st.format.c_str(), st.fps, static_cast<unsigned long long>(st.frames));
    else
        std::snprintf(line, sizeof line, "%s", st.error.empty() ? "starting..." : st.error.c_str());
    widgets::textLeft(ImVec2(in.x, sy), ImVec2(textEnd, sy + Theme::px(18.0f)), line, Theme::px(12.0f), Theme::ink(Theme::textAlpha));
    std::snprintf(line, sizeof line, "LUMA  min %.0f  mean %.1f  max %.0f   (black is 16, white 235)", st.lumaMin, st.lumaMean, st.lumaMax);
    widgets::textLeft(ImVec2(in.x, sy + Theme::px(20.0f)), ImVec2(textEnd, sy + Theme::px(38.0f)), line, Theme::px(12.0f), Theme::ink(Theme::labelAlpha));
    const ImVec2 h0(in.x, sy + Theme::px(44.0f)), h1(in.z, in.w);
    d->AddRectFilled(h0, h1, Theme::ink(Theme::idleAlpha * 0.9f), Theme::px(4.0f));
    const float bw = (h1.x - h0.x) / static_cast<float>(st.histogram.size());
    for (std::size_t i = 0; i < st.histogram.size(); ++i) {
        const float h = (h1.y - h0.y - Theme::px(4.0f)) * st.histogram[i];
        d->AddRectFilled(ImVec2(h0.x + bw * static_cast<float>(i) + 1.0f, h1.y - h), ImVec2(h0.x + bw * static_cast<float>(i + 1) - 1.0f, h1.y),
                         Theme::accent(0.85f));
    }
    for (const float level : {16.0f, 235.0f}) {   // video black and white
        const float x = h0.x + (h1.x - h0.x) * level / 256.0f;
        d->AddLine(ImVec2(x, h0.y), ImVec2(x, h1.y), Theme::ink(Theme::labelAlpha), 1.0f);
    }
}

void VideoView::editSlot(int slot)
{
    editingSlot = slot;
    sourcePickerOpen = false;
}

void VideoView::draw(ImVec2 pos, ImVec2 size)
{
    // a different shader has different parameters: leave its editor (but not while the catalog
    // is still unknown, so an editor opened at launch survives until the Zero answers)
    const int shaderIndex = video.currentShader();
    if (shaderIndex >= 0 && shownShader >= 0 && shaderIndex != shownShader && editingSlot < VideoControl::maxParams)
        editSlot(-1);
    if (shaderIndex >= 0)
        shownShader = shaderIndex;
    // snapshot (BACK can clear it mid-frame); an effect's slot needs no shader catalog
    const int slot = video.current() || editingSlot >= VideoControl::maxParams ? editingSlot : -1;

    drawnAt = ImGui::GetTime();
    if (!grabber.running()) grabber.start();   // while this page is looked at (App stops it after)
    const float headerH = drawHeader(pos, size.x);
    const ImVec2 bodyPos(pos.x, pos.y + headerH);
    ImVec2 bodySize(size.x, size.y - headerH);
    // the grabber's preview at the right, when there is room for it beside the parameters
    if (previewShown && size.x > Theme::px(900.0f)) {
        const float pw = std::min(size.x * 0.42f, Theme::px(760.0f));
        drawPreview(ImVec2(pos.x + size.x - pw - Theme::px(8.0f), bodyPos.y + Theme::px(14.0f)), ImVec2(pw, bodySize.y - Theme::px(22.0f)));
        bodySize.x -= pw + Theme::px(16.0f);
    }
    if (slot >= 0)
        drawEditor(slot, bodyPos, bodySize);
    else if (effectsShown)
        drawEffects(bodyPos, bodySize);
    else
        drawOverview(bodyPos, bodySize);

    if (shaderPickerOpen)
        drawShaderPicker(pos, size);
    else if (sourcePickerOpen && slot >= 0)
        drawSourcePicker(slot, pos, size);
}

void VideoView::drawCameraChoice(ImVec2 pos, ImVec2 size)
{
    // AUTO, OFF, then what is connected to the C2 - and the chosen one when it is not
    const std::vector<VideoControl::Camera>& cameras = video.cameras();
    const std::string& chosen = video.cameraChoice();
    std::vector<std::string> ids{"auto", "off"}, names{"CAMERA AUTO", "CAMERA OFF"};
    for (const VideoControl::Camera& c : cameras) {
        ids.push_back(c.id);
        names.push_back(c.name);
        if (chosen == "auto" && c.id == video.cameraRunning()) names[0] = "AUTO: " + c.name;
    }
    int index = static_cast<int>(std::find(ids.begin(), ids.end(), chosen) - ids.begin());
    if (index == static_cast<int>(ids.size())) {
        ids.push_back(chosen);
        names.push_back(chosen.substr(0, 16) + " (UNPLUGGED)");
    }
    ImGui::SetCursorScreenPos(pos);
    if (widgets::choice("camera", "CAMERA ON THE C2", index, static_cast<int>(ids.size()),
                        [&names](int i) { return names[static_cast<std::size_t>(i)]; }, size, true))
        video.selectCamera(ids[static_cast<std::size_t>(index)]);
}

float VideoView::drawHeader(ImVec2 pos, float width)
{
    const float pad = Theme::px(10.0f);
    const float rowH = Theme::px(40.0f);
    const float font = ImGui::GetFontSize();
    const ImU32 labelColor = Theme::ink(Theme::labelAlpha);
    float x = pos.x + pad;
    const float y = pos.y + Theme::px(8.0f);

    widgets::textLeft(ImVec2(x, y), ImVec2(x + Theme::px(72.0f), y + rowH), "SHADER", Theme::px(12.0f), labelColor);
    x += Theme::px(72.0f);

    const std::vector<VideoControl::Shader>& shaders = video.shaders();
    const int current = video.currentShader();
    const int count = static_cast<int>(shaders.size());
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    int shader = std::max(current, 0);
    if (widgets::choice("shader", "SHADER", shader, count,
                        [&shaders](int i) { return shaders[static_cast<std::size_t>(i)].listName(); },
                        ImVec2(Theme::px(280.0f), rowH), true))
        video.selectShader(shader);
    x += Theme::px(280.0f) + Theme::px(8.0f);
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (widgets::button("shaderlist", "LIST", ImVec2(Theme::px(70.0f), rowH), false, count == 0))
        shaderPickerOpen = true;
    x += Theme::px(70.0f) + Theme::px(8.0f);
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (widgets::button("preview", "GRABBER", ImVec2(Theme::px(110.0f), rowH), previewShown))
        previewShown = !previewShown;
    x += Theme::px(110.0f) + Theme::px(8.0f);
    // the post effects: how many are on, and the page to set them
    int on = 0;
    for (int f = 0; f < VideoControl::fxCount; ++f) on += video.fxEnabled(f);
    char fxLabel[24];
    std::snprintf(fxLabel, sizeof fxLabel, on > 0 ? "EFFECTS %d" : "EFFECTS", on);
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (widgets::button("effects", fxLabel, ImVec2(Theme::px(130.0f), rowH), effectsShown)) {
        effectsShown = !effectsShown;
        editSlot(-1);
    }
    x += Theme::px(130.0f) + Theme::px(8.0f);
    if (width >= Theme::px(wideHeader)) drawCameraChoice(ImVec2(x, y), ImVec2(Theme::px(300.0f), rowH));

    // link status, right-aligned: a dot plus text
    const VideoControl::Link link = video.link();
    const char* status = link == VideoControl::Link::online    ? "C2 ONLINE"
                         : link == VideoControl::Link::offline ? "C2 OFFLINE"
                                                               : "NO OSC TARGET";
    const ImVec2 statusSize = widgets::textSize(status, font);
    const float statusX = pos.x + width - pad - statusSize.x;
    widgets::textLeft(ImVec2(statusX, y), ImVec2(pos.x + width - pad, y + rowH), status, font,
                      Theme::ink(link == VideoControl::Link::online ? Theme::textAlpha : Theme::labelAlpha));
    const float dotR = Theme::px(5.0f);
    ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(statusX - dotR - Theme::px(6.0f), y + rowH * 0.5f), dotR,
                                                link == VideoControl::Link::online ? Theme::ink(Theme::enabledAlpha)
                                                                                   : Theme::accent(0.9f));

    float height = Theme::px(8.0f) + rowH + Theme::px(6.0f);
    // the Zero's last error (e.g. a compile log), or its camera's, on its own line
    if (!video.lastError().empty() || !video.cameraError().empty()) {
        const float errH = Theme::px(20.0f);
        std::string err = video.lastError().empty() ? "CAMERA  -  " + video.cameraError() : video.lastError();
        std::replace(err.begin(), err.end(), '\n', ' ');
        if (err.size() > 110)
            err = err.substr(0, 107) + "...";
        widgets::textLeft(ImVec2(pos.x + pad, pos.y + height), ImVec2(pos.x + width - pad, pos.y + height + errH),
                          err.c_str(), Theme::px(12.0f), Theme::accent(1.0f));
        height += errH;
    }
    ImGui::GetWindowDrawList()->AddLine(ImVec2(pos.x + pad, pos.y + height - Theme::px(2.0f)),
                                        ImVec2(pos.x + width - pad, pos.y + height - Theme::px(2.0f)),
                                        Theme::ink(Theme::idleAlpha), 1.0f);
    return height;
}

void VideoView::baseSlider(const char* id, int slot, ImVec2 pos, ImVec2 size)
{
    Parameter& base = video.base(slot);
    ImGui::SetCursorScreenPos(pos);
    float t = base.value();
    if (widgets::slider(id, size, &t))
        base.set(t);
    // live, modulated value as an accent bar across the slider
    const float x = pos.x + size.x * video.output(slot);
    const float half = Theme::px(2.0f);
    ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(x - half, pos.y + size.y * 0.12f),
                                              ImVec2(x + half, pos.y + size.y * 0.88f), Theme::accent(1.0f));
}

void VideoView::drawOverview(ImVec2 pos, ImVec2 size)
{
    const VideoControl::Shader* shader = video.current();
    const float pad = Theme::px(10.0f);
    const float font = ImGui::GetFontSize();
    if (!shader) {
        const char* text = video.link() == VideoControl::Link::noTarget
            ? "set TWONK_OSC_TARGET=auto (or host:port) to reach the C2"
            : "waiting for the C2's shader list...";
        widgets::textCentered(pos, ImVec2(pos.x + size.x, pos.y + size.y), text, font, Theme::ink(Theme::labelAlpha));
        return;
    }
    if (shader->params.empty()) {
        widgets::textCentered(pos, ImVec2(pos.x + size.x, pos.y + size.y),
                              "this shader declares no @param uniforms", font, Theme::ink(Theme::labelAlpha));
        return;
    }

    ScrollStyle scroll;
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("videoparams", size, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    const ImVec2 origin = ImGui::GetCursorScreenPos();

    const float gap = Theme::px(8.0f);
    const float colGap = Theme::px(18.0f);
    const float rowH = Theme::px(38.0f);
    const float labelW = Theme::px(74.0f);
    const float valueW = Theme::px(50.0f);
    const float modW = Theme::px(70.0f);
    const float colW = (size.x - 2.0f * pad - colGap) / 2.0f;
    const ImU32 labelColor = Theme::ink(Theme::labelAlpha);

    for (std::size_t i = 0; i < shader->params.size(); ++i) {
        const int slot = static_cast<int>(i);
        const VideoControl::ShaderParam& p = shader->params[i];
        const float cx = origin.x + pad + static_cast<float>(i % 2) * (colW + colGap);
        const float cy = origin.y + pad + static_cast<float>(i / 2) * (rowH + gap);
        ImGui::PushID(slot);

        widgets::textLeft(ImVec2(cx, cy), ImVec2(cx + labelW, cy + rowH), upper(p.label).c_str(), Theme::px(12.0f), labelColor);
        const float sliderW = colW - labelW - valueW - modW - gap;
        baseSlider("base", slot, ImVec2(cx + labelW, cy), ImVec2(sliderW, rowH));
        char value[24];
        valueText(value, sizeof value, video.outputValue(slot));
        widgets::textLeft(ImVec2(cx + labelW + sliderW + Theme::px(6.0f), cy), ImVec2(cx + colW - modW - gap, cy + rowH),
                          value, Theme::px(13.0f), Theme::ink(Theme::textAlpha));

        const int routes = video.routeCount(slot);
        char mod[16];
        if (routes > 0)
            std::snprintf(mod, sizeof mod, "MOD %d", routes);
        else
            std::snprintf(mod, sizeof mod, "MOD");
        ImGui::SetCursorScreenPos(ImVec2(cx + colW - modW, cy));
        if (widgets::button("mod", mod, ImVec2(modW, rowH), routes > 0))
            editSlot(slot);
        ImGui::PopID();
    }
    const int rows = (static_cast<int>(shader->params.size()) + 1) / 2;
    ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + pad + static_cast<float>(rows) * (rowH + gap)));
    ImGui::Dummy(ImVec2(size.x, gap));
    ImGui::EndChild();
}

void VideoView::drawEffects(ImVec2 pos, ImVec2 size)
{
    ScrollStyle scroll;
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("videoeffects", size, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float pad = Theme::px(10.0f), gap = Theme::px(8.0f), rowH = Theme::px(38.0f);
    const float nameW = Theme::px(150.0f), moveW = Theme::px(56.0f);
    const float labelW = Theme::px(78.0f), valueW = Theme::px(50.0f), modW = Theme::px(64.0f);
    const float left = origin.x + pad, width = size.x - 2.0f * pad - scroll.width;
    const float paramsX = left + nameW + 2.0f * (moveW + gap) + gap;
    const float colW = (left + width - paramsX - gap) / 2.0f;
    const ImU32 labelColor = Theme::ink(Theme::labelAlpha);
    float y = origin.y + pad;
    widgets::textLeft(ImVec2(left, y), ImVec2(left + width, y + Theme::px(20.0f)),
                      "ON TOP OF THE SHADER, TOP ONE FIRST  -  ALL OFF: NO EXTRA WORK ON THE C2", Theme::px(12.0f), labelColor);
    y += Theme::px(26.0f);
    if (size.x < Theme::px(wideHeader) && !previewShown) {   // no room for it in a narrow screen's header
        drawCameraChoice(ImVec2(left, y), ImVec2(Theme::px(300.0f), rowH));
        y += rowH + gap;
    }

    const std::array<int, VideoControl::fxCount> order = video.fxOrder();   // a copy: UP/DOWN change it
    int position = 0;
    for (int row = 0; row < VideoControl::fxCount; ++row) {
        const int f = order[static_cast<std::size_t>(row)];
        const VideoControl::Fx& e = VideoControl::fx(f);
        const bool on = video.fxEnabled(f);
        ImGui::PushID(f);
        char name[40];
        if (on) std::snprintf(name, sizeof name, "%d  %s", ++position, e.name);
        else std::snprintf(name, sizeof name, "%s", e.name);
        ImGui::SetCursorScreenPos(ImVec2(left, y));
        if (widgets::button("on", name, ImVec2(nameW, rowH), on))
            video.setFxEnabled(f, !on);
        ImGui::SetCursorScreenPos(ImVec2(left + nameW + gap, y));
        if (widgets::button("up", "UP", ImVec2(moveW, rowH), false, row == 0))
            video.moveFx(f, -1);
        ImGui::SetCursorScreenPos(ImVec2(left + nameW + moveW + 2.0f * gap, y));
        if (widgets::button("down", "DOWN", ImVec2(moveW, rowH), false, row == VideoControl::fxCount - 1))
            video.moveFx(f, 1);
        for (int p = 0; p < e.count; ++p) {
            const int slot = VideoControl::fxSlot(f, p);
            const float cx = paramsX + static_cast<float>(p) * (colW + gap);
            ImGui::PushID(p);
            widgets::textLeft(ImVec2(cx, y), ImVec2(cx + labelW, y + rowH), e.params[p].label, Theme::px(12.0f),
                              on ? Theme::ink(Theme::textAlpha) : labelColor);
            const float sliderW = colW - labelW - valueW - modW - gap;
            baseSlider("base", slot, ImVec2(cx + labelW, y), ImVec2(sliderW, rowH));
            char value[24];
            const float v = video.outputValue(slot);
            if (std::string(e.id) == "mirror") {
                static const char* axes[] = {"L>R", "T>B", "QUAD"};
                std::snprintf(value, sizeof value, "%s", axes[std::clamp(static_cast<int>(v), 0, 2)]);
            } else {
                valueText(value, sizeof value, v);
            }
            widgets::textLeft(ImVec2(cx + labelW + sliderW + Theme::px(6.0f), y), ImVec2(cx + colW - modW - gap, y + rowH),
                              value, Theme::px(13.0f), Theme::ink(Theme::textAlpha));
            const int routes = video.routeCount(slot);
            char mod[16];
            std::snprintf(mod, sizeof mod, routes > 0 ? "MOD %d" : "MOD", routes);
            ImGui::SetCursorScreenPos(ImVec2(cx + colW - modW, y));
            if (widgets::button("mod", mod, ImVec2(modW, rowH), routes > 0))
                editSlot(slot);
            ImGui::PopID();
        }
        ImGui::PopID();
        y += rowH + gap;
    }
    ImGui::SetCursorScreenPos(ImVec2(origin.x, y));
    ImGui::Dummy(ImVec2(size.x, gap));
    ImGui::EndChild();
}

void VideoView::drawEditor(int slot, ImVec2 pos, ImVec2 size)
{
    const std::string slotName = video.slotLabel(slot);
    if (slotName.empty())
        return;
    // an effect's parameter is titled with the effect: "PIXELATE  SIZE"
    const std::string title = slot >= VideoControl::maxParams
        ? std::string(VideoControl::fx((slot - VideoControl::maxParams) / VideoControl::fxParams).name) + "  " + slotName
        : upper(slotName);

    ScrollStyle scroll;
    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("videoeditor", size, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysVerticalScrollbar);
    const ImVec2 origin = ImGui::GetCursorScreenPos();

    const float pad = Theme::px(10.0f);
    const float gap = Theme::px(8.0f);
    const float rowH = Theme::px(36.0f);
    const float font = ImGui::GetFontSize();
    const ImU32 labelColor = Theme::ink(Theme::labelAlpha);
    const float left = origin.x + pad;
    const float width = size.x - 2.0f * pad - scroll.width;
    float y = origin.y + pad;
    char text[96];

    // BACK + title + live value
    ImGui::SetCursorScreenPos(ImVec2(left, y));
    if (widgets::button("back", "BACK", ImVec2(Theme::px(80.0f), rowH)))
        editingSlot = -1;
    std::snprintf(text, sizeof text, "%s", title.c_str());
    widgets::textLeft(ImVec2(left + Theme::px(96.0f), y), ImVec2(left + width, y + rowH), text, Theme::px(17.0f),
                      Theme::ink(Theme::textAlpha));
    char value[24];
    valueText(value, sizeof value, video.outputValue(slot));
    char lo[16], hi[16];
    valueText(lo, sizeof lo, video.slotMin(slot));
    valueText(hi, sizeof hi, video.slotMax(slot));
    std::snprintf(text, sizeof text, "= %s    (%s .. %s)", value, lo, hi);
    const ImVec2 ts = widgets::textSize(text, font);
    widgets::textLeft(ImVec2(left + width - ts.x, y), ImVec2(left + width, y + rowH), text, font, labelColor);
    y += rowH + gap;

    // BASE
    const float labelW = Theme::px(84.0f);
    widgets::textLeft(ImVec2(left, y), ImVec2(left + labelW, y + rowH), "BASE", Theme::px(12.0f), labelColor);
    baseSlider("base", slot, ImVec2(left + labelW, y), ImVec2(width - labelW - Theme::px(60.0f), rowH));
    std::snprintf(text, sizeof text, "%d%%", static_cast<int>(std::lround(video.base(slot).value() * 100.0f)));
    widgets::textLeft(ImVec2(left + width - Theme::px(52.0f), y), ImVec2(left + width, y + rowH), text,
                      Theme::px(13.0f), Theme::ink(Theme::textAlpha));
    y += rowH + gap * 1.5f;

    // ROUTES: source | live meter | amount | value | remove
    const int routes = video.routeCount(slot);
    std::snprintf(text, sizeof text, "MODULATION  %d / %d", routes, VideoControl::maxRoutes);
    widgets::textLeft(ImVec2(left, y), ImVec2(left + width, y + Theme::px(20.0f)), text, Theme::px(12.0f), labelColor);
    y += Theme::px(22.0f);

    const float sourceW = Theme::px(230.0f);
    const float meterW = Theme::px(44.0f);
    const float amountTextW = Theme::px(56.0f);
    const float removeW = rowH;
    int removeIndex = -1;
    for (int r = 0; r < routes; ++r) {
        ImGui::PushID(r);
        const int source = video.routeSource(slot, r);
        const std::string label = sourceName(sources, source, video.routeKey(slot, r));
        ImGui::SetCursorScreenPos(ImVec2(left, y));
        if (widgets::button("src", label.c_str(), ImVec2(sourceW, rowH))) {
            sourcePickerOpen = true;
            pickerRoute = r;
            const std::vector<std::string>& groups = sources.groups();
            const auto g = source >= 0 ? std::find(groups.begin(), groups.end(), sources.at(source).group) : groups.end();
            pickerGroup = g != groups.end() ? static_cast<int>(g - groups.begin()) : 0;
        }
        float x = left + sourceW + gap;
        meter(ImVec2(x, y + rowH * 0.38f), ImVec2(x + meterW, y + rowH * 0.62f), sources.value(source));
        x += meterW + gap;

        Parameter& amount = video.amount(slot, r);
        const float sliderW = left + width - x - amountTextW - removeW - gap;
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        float a = amount.value();
        if (widgets::bipolarSlider("amount", ImVec2(sliderW, rowH), &a))
            amount.set(a);
        std::snprintf(text, sizeof text, "%+d%%", static_cast<int>(std::lround(amount.value() * 100.0f)));
        widgets::textLeft(ImVec2(x + sliderW + Theme::px(6.0f), y), ImVec2(x + sliderW + amountTextW, y + rowH), text,
                          Theme::px(13.0f), Theme::ink(Theme::textAlpha));
        ImGui::SetCursorScreenPos(ImVec2(left + width - removeW, y));
        if (widgets::button("remove", "X", ImVec2(removeW, rowH)))
            removeIndex = r;
        ImGui::PopID();
        y += rowH + gap;
    }
    if (removeIndex >= 0)
        video.removeRoute(slot, removeIndex);

    ImGui::SetCursorScreenPos(ImVec2(left, y));
    if (widgets::button("add", "+ ADD SOURCE", ImVec2(sourceW, rowH), false, routes >= VideoControl::maxRoutes)) {
        sourcePickerOpen = true;
        pickerRoute = -1;
    }
    y += rowH + gap;

    ImGui::SetCursorScreenPos(ImVec2(left, y));
    ImGui::Dummy(ImVec2(width, gap));
    ImGui::EndChild();
}

void VideoView::drawShaderPicker(ImVec2 pos, ImVec2 size)
{
    const ImVec4 in = widgets::beginOverlay("shaderpicker", pos, size, "SHADER", shaderPickerOpen);
    const ImVec2 listMin(in.x, in.y);
    const ImVec2 listSize(in.z - in.x, in.w - in.y);
    {
        ScrollStyle scroll;
        ImGui::SetCursorScreenPos(listMin);
        ImGui::BeginChild("shaderlist", listSize, ImGuiChildFlags_None,
                          ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysVerticalScrollbar);
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const std::vector<VideoControl::Shader>& shaders = video.shaders();
        const int cols = 3;
        const float gap = Theme::px(6.0f);
        const float cellW = (listSize.x - scroll.width - static_cast<float>(cols - 1) * gap) / static_cast<float>(cols);
        const float cellH = Theme::px(44.0f);
        for (std::size_t i = 0; i < shaders.size(); ++i) {
            const int col = static_cast<int>(i) % cols;
            const int row = static_cast<int>(i) / cols;
            ImGui::SetCursorScreenPos(ImVec2(origin.x + static_cast<float>(col) * (cellW + gap),
                                             origin.y + static_cast<float>(row) * (cellH + gap)));
            ImGui::PushID(static_cast<int>(i));
            if (widgets::button("item", shaders[i].listName().c_str(), ImVec2(cellW, cellH),
                                static_cast<int>(i) == video.currentShader())) {
                video.selectShader(static_cast<int>(i));
                shaderPickerOpen = false;
            }
            ImGui::PopID();
        }
        const int rows = (static_cast<int>(shaders.size()) + cols - 1) / cols;
        ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + static_cast<float>(rows) * (cellH + gap)));
        ImGui::Dummy(ImVec2(listSize.x, gap));
        ImGui::EndChild();
    }
    ImGui::EndChild();  // overlay
}

void VideoView::drawSourcePicker(int slot, ImVec2 pos, ImVec2 size)
{
    const ImVec4 in = widgets::beginOverlay("sourcepicker", pos, size, "SOURCE", sourcePickerOpen);
    const std::vector<std::string>& groups = sources.groups();
    pickerGroup = std::clamp(pickerGroup, 0, std::max(0, static_cast<int>(groups.size()) - 1));
    const int selected = video.routeSource(slot, pickerRoute);
    const float gap = Theme::px(6.0f);

    // left: the groups
    const float groupW = Theme::px(150.0f);
    {
        ImGui::SetCursorScreenPos(ImVec2(in.x, in.y));
        ImGui::BeginChild("groups", ImVec2(groupW, in.w - in.y), ImGuiChildFlags_None,
                          ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const float cellH = Theme::px(36.0f);
        for (std::size_t g = 0; g < groups.size(); ++g) {
            ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + static_cast<float>(g) * (cellH + gap)));
            ImGui::PushID(static_cast<int>(g));
            if (widgets::button("group", groups[g].c_str(), ImVec2(groupW - Theme::px(4.0f), cellH),
                                static_cast<int>(g) == pickerGroup))
                pickerGroup = static_cast<int>(g);
            ImGui::PopID();
        }
        ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + static_cast<float>(groups.size()) * (cellH + gap)));
        ImGui::Dummy(ImVec2(groupW, gap));
        // touch: drag the group column to scroll it
        if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
            ImGui::IsMouseDragging(ImGuiMouseButton_Left, Theme::px(14.0f)))
            ImGui::SetScrollY(ImGui::GetScrollY() - ImGui::GetIO().MouseDelta.y);
        ImGui::EndChild();
    }

    // right: the group's sources, each with a live meter
    {
        ScrollStyle scroll;
        const ImVec2 listMin(in.x + groupW + Theme::px(10.0f), in.y);
        const ImVec2 listSize(in.z - listMin.x, in.w - in.y);
        ImGui::SetCursorScreenPos(listMin);
        ImGui::BeginChild("sources", listSize, ImGuiChildFlags_None,
                          ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysVerticalScrollbar);
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const int cols = 2;
        const float cellW = (listSize.x - scroll.width - static_cast<float>(cols - 1) * gap) / static_cast<float>(cols);
        const float cellH = Theme::px(42.0f);
        const std::string& group = groups.empty() ? std::string() : groups[static_cast<std::size_t>(pickerGroup)];
        int n = 0;
        for (int i = 0; i < sources.count(); ++i) {
            if (sources.at(i).group != group || !sources.listed(i))
                continue;
            const ImVec2 cell(origin.x + static_cast<float>(n % cols) * (cellW + gap),
                              origin.y + static_cast<float>(n / cols) * (cellH + gap));
            ImGui::SetCursorScreenPos(cell);
            ImGui::PushID(i);
            if (widgets::button("source", sources.at(i).label.c_str(), ImVec2(cellW, cellH), i == selected)) {
                if (pickerRoute < 0)
                    video.addRoute(slot, i);
                else
                    video.setRouteSource(slot, pickerRoute, i);
                sourcePickerOpen = false;
            }
            const float inset = Theme::px(8.0f);
            meter(ImVec2(cell.x + inset, cell.y + cellH - Theme::px(7.0f)),
                  ImVec2(cell.x + cellW - inset, cell.y + cellH - Theme::px(4.0f)), sources.value(i));
            ImGui::PopID();
            ++n;
        }
        const int rows = (n + cols - 1) / cols;
        ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + static_cast<float>(rows) * (cellH + gap)));
        ImGui::Dummy(ImVec2(listSize.x, gap));
        ImGui::EndChild();
    }
    ImGui::EndChild();  // overlay
}
