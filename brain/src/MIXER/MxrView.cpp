#include "MxrView.hpp"

#include "MxrControl.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"
#include "UI/Widgets/Hardware.hpp"
#include "UI/Widgets/Touch.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

/// @file MxrView.cpp
/// @brief The MXR screen.

namespace {
using widgets::KnobStyle;

ImVec4 panelColour() { return Theme::isDark() ? ImVec4(0.17f, 0.17f, 0.18f, 1.0f) : ImVec4(0.84f, 0.84f, 0.82f, 1.0f); }
ImVec4 inkColour() { return Theme::isDark() ? ImVec4(0.88f, 0.88f, 0.86f, 1.0f) : ImVec4(0.13f, 0.13f, 0.14f, 1.0f); }
constexpr ImU32 analogColour = IM_COL32(74, 118, 70, 255);
constexpr ImU32 coreColour = IM_COL32(70, 96, 120, 255);
constexpr ImU32 chosenColour = IM_COL32(236, 112, 50, 255);
constexpr ImU32 mainColour = IM_COL32(20, 20, 22, 255);
constexpr ImU32 cutColour = IM_COL32(176, 30, 28, 255);

struct Placed { std::uint8_t param; KnobStyle style; };

/// @brief "IN 3", or "CORE 3" for one of the core's channels.
std::string stripName(int strip)
{
    return strip < gmix::analogCount ? "IN " + std::to_string(strip + 1) : "CORE " + std::to_string(strip - gmix::analogCount + 1);
}

/// @brief What an output can play.
std::string sourceName(int source)
{
    static constexpr const char* fixed[] = {"OFF", "MAIN L", "MAIN R", "AUX 1", "AUX 2", "DELAY L", "DELAY R", "REVERB L", "REVERB R"};
    if (source < gmix::srcRaw) return fixed[std::max(0, source)];
    if (source < gmix::srcDirect) return stripName(source - gmix::srcRaw) + "  as it comes in";
    if (source < gmix::srcPost) return stripName(source - gmix::srcDirect) + "  before the fader";
    return stripName(source - gmix::srcPost) + "  after the fader";
}

/// @brief A value as it reads on the panel.
std::string valueText(const gmix::ParamSpec& s, float v)
{
    char t[24];
    const std::string unit = s.unit;
    if (unit == "dB") {
        if (s.min <= -59.9f && s.max > -1.0f && std::string(s.name) != "THRESH" && v <= -59.9f) return "OFF";
        std::snprintf(t, sizeof t, v == 0.0f ? "0 dB" : "%+.1f dB", static_cast<double>(v));
    } else if (unit == "Hz") {
        if (v >= 1000.0f) std::snprintf(t, sizeof t, "%.1f kHz", static_cast<double>(v / 1000.0f));
        else std::snprintf(t, sizeof t, "%.0f Hz", static_cast<double>(v));
    } else if (unit == "ms") {
        if (v >= 1000.0f) std::snprintf(t, sizeof t, "%.2f s", static_cast<double>(v / 1000.0f));
        else std::snprintf(t, sizeof t, v < 10.0f ? "%.1f ms" : "%.0f ms", static_cast<double>(v));
    } else if (unit == "s") {
        std::snprintf(t, sizeof t, "%.1f s", static_cast<double>(v));
    } else if (unit == ":1") {
        std::snprintf(t, sizeof t, "%.1f:1", static_cast<double>(v));
    } else if (s.min == -1.0f && s.max == 1.0f) {   // a pan
        if (std::fabs(v) < 0.02f) return "C";
        std::snprintf(t, sizeof t, "%s %.0f", v < 0.0f ? "L" : "R", static_cast<double>(std::fabs(v) * 100.0f));
    } else {
        std::snprintf(t, sizeof t, "%.2f", static_cast<double>(v));
    }
    return t;
}

constexpr float floorDb = -60.0f, topDb = 12.0f;   ///< the faders' scale
float scaled(float db) { return std::clamp((db - floorDb) / (topDb - floorDb), 0.0f, 1.0f); }

void panel(ImVec2 pos, ImVec2 size)
{
    ImDrawList* d = ImGui::GetWindowDrawList();
    const ImVec2 end(pos.x + size.x, pos.y + size.y);
    d->AddRectFilled(pos, end, ImGui::GetColorU32(panelColour()), Theme::px(4.0f));
    d->AddRect(pos, end, IM_COL32(0, 0, 0, 160), Theme::px(4.0f), Theme::px(1.0f));
}

void title(ImVec2 pos, float width, const char* text, ImU32 colour, float height)
{
    ImGui::GetWindowDrawList()->AddRectFilled(pos, ImVec2(pos.x + width, pos.y + height), colour, Theme::px(3.0f));
    widgets::textCentered(pos, ImVec2(pos.x + width, pos.y + height), text, Theme::px(12.0f), IM_COL32(250, 250, 250, 255));
}
}  // namespace

void MxrView::knob(std::uint8_t target, std::uint8_t index, ImVec2 pos, ImVec2 size, int style, const char* label)
{
    const gmix::ParamSpec* s = gmix::spec(target, index);
    if (!s) return;
    float t = static_cast<float>(mxr.raw(target, index)) / gmix::rawMax;
    const std::string text = valueText(*s, mxr.value(target, index));
    ImGui::SetCursorScreenPos(pos);
    ImGui::PushID(target * 64 + index);
    if (widgets::knob("k", size, &t, label ? label : s->name, text.c_str(), static_cast<KnobStyle>(style), size.y < Theme::px(90.0f)))
        mxr.setRaw(target, index, static_cast<int>(std::lround(t * gmix::rawMax)));
    ImGui::PopID();
}

void MxrView::key(std::uint8_t target, std::uint8_t index, ImVec2 pos, ImVec2 size, const char* label, ImU32 text)
{
    const bool on = mxr.value(target, index) >= 0.5f;
    ImGui::SetCursorScreenPos(pos);
    ImGui::PushID(target * 64 + index);
    if (widgets::squareKey("b", size, label, on, text)) mxr.set(target, index, on ? 0.0f : 1.0f);
    ImGui::PopID();
}

void MxrView::fader(std::uint8_t target, std::uint8_t index, ImVec2 pos, ImVec2 end, const float* meters, int count, float* shown, float reduction)
{
    ImDrawList* d = ImGui::GetWindowDrawList();
    const gmix::ParamSpec* s = gmix::spec(target, index);
    if (!s) return;
    const float dt = ImGui::GetIO().DeltaTime;
    const float w = end.x - pos.x;
    const std::string text = valueText(*s, mxr.value(target, index));
    widgets::textCentered(pos, ImVec2(end.x, pos.y + Theme::px(14.0f)), text.c_str(), Theme::px(11.0f), Theme::ink(Theme::textAlpha));

    const float meterW = w * 0.24f;
    const float capW = std::clamp((w - meterW) * 0.42f, Theme::px(18.0f), Theme::px(28.0f)), capH = capW * 2.2f;
    const float top = pos.y + Theme::px(18.0f) + capH * 0.5f, bottom = end.y, travel = bottom - capH * 0.5f - top;
    const auto yOf = [&](float f) { return top + (1.0f - f) * travel; };

    // the meters: a column each, orange, red above 0 dB
    const float gap = Theme::px(2.0f), barW = (meterW - gap * static_cast<float>(count - 1)) / static_cast<float>(count);
    for (int c = 0; c < count; ++c) {
        const float now = scaled(meters[c]);
        shown[c] = now > shown[c] ? now : std::max(now, shown[c] - dt * 0.5f);
        const float x0 = pos.x + static_cast<float>(c) * (barW + gap), zero = yOf(scaled(0.0f)), y = yOf(shown[c]);
        d->AddRectFilled(ImVec2(x0, yOf(1.0f)), ImVec2(x0 + barW, yOf(0.0f)), IM_COL32(40, 26, 22, 255), Theme::px(2.0f));
        if (shown[c] > 0.0f) {
            d->AddRectFilled(ImVec2(x0, std::max(y, zero)), ImVec2(x0 + barW, yOf(0.0f)), IM_COL32(236, 112, 70, 255), Theme::px(2.0f));
            if (y < zero) d->AddRectFilled(ImVec2(x0, y), ImVec2(x0 + barW, zero), IM_COL32(255, 70, 50, 255), Theme::px(2.0f));
        }
    }
    if (reduction > 0.1f)   // the compressor's, from the top down
        d->AddRectFilled(ImVec2(pos.x, yOf(1.0f)), ImVec2(pos.x + meterW, yOf(std::max(0.0f, 1.0f - reduction / (topDb - floorDb)))), IM_COL32(70, 150, 230, 220), Theme::px(2.0f));

    // the slot, its scale, and the cap
    const float slotX = pos.x + meterW + Theme::px(6.0f) + capW * 0.5f;
    d->AddRectFilled(ImVec2(slotX - Theme::px(2.5f), top - Theme::px(4.0f)), ImVec2(slotX + Theme::px(2.5f), bottom - Theme::px(4.0f)), IM_COL32(8, 8, 10, 255), Theme::px(2.5f));
    for (float db : {12.0f, 6.0f, 0.0f, -6.0f, -12.0f, -20.0f, -30.0f, -40.0f, -50.0f}) {
        char mark[8];
        std::snprintf(mark, sizeof mark, "%.0f", static_cast<double>(std::fabs(db)));
        const float y = yOf(scaled(db)), mx = slotX + capW * 0.5f + Theme::px(4.0f);
        d->AddCircleFilled(ImVec2(mx, y), Theme::px(db == 0.0f ? 2.2f : 1.3f), Theme::ink(Theme::labelAlpha), 8);
        widgets::textLeft(ImVec2(mx + Theme::px(4.0f), y - Theme::px(6.0f)), ImVec2(end.x, y + Theme::px(6.0f)), mark, Theme::px(10.0f), Theme::ink(Theme::labelAlpha));
    }
    float t = static_cast<float>(mxr.raw(target, index)) / gmix::rawMax;
    ImGui::SetCursorScreenPos(ImVec2(pos.x + meterW, top - capH * 0.5f));
    ImGui::PushID(target * 64 + index);
    ImGui::InvisibleButton("fader", ImVec2(w - meterW, bottom - (top - capH * 0.5f)));
    const widgets::touch::Finger* finger = widgets::touch::drag();   // a fader each, for as many fingers
    const bool held = ImGui::IsItemActive() || finger;
    // where the drag has got to, unrounded: 0 dB holds it a moment, and slow moves add up
    ImGuiStorage* kept = ImGui::GetStateStorage();
    const ImGuiID dragId = ImGui::GetID("drag");
    if (ImGui::IsItemActivated() || (finger && finger->fresh)) kept->SetFloat(dragId, t);
    if (held) {
        const float dy = finger ? finger->delta.y : ImGui::GetIO().MouseDelta.y;
        if (dy != 0.0f) {
            t = std::clamp(kept->GetFloat(dragId, t) - dy / travel, 0.0f, 1.0f);
            kept->SetFloat(dragId, t);
            const float db = gmix::toValue(*s, static_cast<int>(std::lround(t * gmix::rawMax)));
            mxr.set(target, index, std::fabs(db) < 0.4f ? 0.0f : db);
        }
    }
    t = static_cast<float>(mxr.raw(target, index)) / gmix::rawMax;
    ImGui::PopID();
    const float y = yOf(t);
    const ImVec2 c0(slotX - capW * 0.5f, y - capH * 0.5f), c1(slotX + capW * 0.5f, y + capH * 0.5f);
    const int lift = held ? 18 : 0;
    d->AddRectFilled(ImVec2(c0.x + Theme::px(1.0f), c0.y + Theme::px(3.0f)), ImVec2(c1.x + Theme::px(2.0f), c1.y + Theme::px(4.0f)), IM_COL32(0, 0, 0, 110), Theme::px(3.0f));
    d->AddRectFilled(c0, c1, IM_COL32(150 + lift, 152 + lift, 156 + lift, 255), Theme::px(3.0f));
    d->AddRectFilled(c0, ImVec2(c1.x, c0.y + capH * 0.2f), IM_COL32(186 + lift, 188 + lift, 190 + lift, 255), Theme::px(3.0f), ImDrawFlags_RoundCornersTop);
    d->AddRectFilled(ImVec2(c0.x, y - Theme::px(2.5f)), ImVec2(c1.x, y + Theme::px(2.5f)), IM_COL32(26, 26, 28, 255));
    d->AddLine(ImVec2(c0.x + Theme::px(1.0f), y), ImVec2(c1.x - Theme::px(1.0f), y), IM_COL32(245, 245, 245, 255), Theme::px(1.5f));
    d->AddRect(c0, c1, IM_COL32(30, 30, 34, 255), Theme::px(3.0f), Theme::px(1.0f));
}

void MxrView::draw(ImVec2 pos, ImVec2 size)
{
    mxr.shown();
    const float pad = Theme::px(6.0f), rowH = Theme::px(36.0f), w = Theme::px(130.0f);
    static constexpr const char* names[pageCount] = {"INPUTS", "CORE", "OUTPUTS", "EFFECTS"};
    for (int k = 0; k < pageCount; ++k) {
        ImGui::SetCursorScreenPos(ImVec2(pos.x + pad + static_cast<float>(k) * (w + pad), pos.y + pad));
        ImGui::PushID(9400 + k);
        if (widgets::button("page", names[k], ImVec2(w, rowH), page == k)) page = k;
        ImGui::PopID();
    }
    const bool here = mxr.connected();
    const float storeW = Theme::px(150.0f), sx = pos.x + size.x - pad - storeW;
    ImGui::SetCursorScreenPos(ImVec2(sx, pos.y + pad));
    if (widgets::button("store", "STORE", ImVec2(storeW, rowH), mxr.unsaved(), !here)) mxr.store();
    char line[160];
    const MxrControl::Status st = mxr.status();
    if (here)
        std::snprintf(line, sizeof line, "%d board%s     %d kHz     CPU %d%%%s", st.boards, st.boards == 1 ? "" : "s", st.kHz, st.cpu,
                      mxr.unsaved() ? "     changed: STORE keeps it in the mixer" : "");
    else
        std::snprintf(line, sizeof line, "not connected");
    widgets::textLeft(ImVec2(pos.x + pad + pageCount * (w + pad) + Theme::px(12.0f), pos.y + pad), ImVec2(sx - pad, pos.y + pad + rowH), line,
                      Theme::px(14.0f), Theme::ink(Theme::labelAlpha));
    const ImVec2 at(pos.x + pad, pos.y + rowH + pad * 2.0f), room(size.x - pad * 2.0f, size.y - rowH - pad * 3.0f);
    if (!here) {
        widgets::textCentered(at, ImVec2(at.x + room.x, at.y + room.y), "The twonk mixer is not connected.", Theme::px(18.0f), Theme::ink(Theme::labelAlpha));
        return;
    }
    switch (page) {
    case inputs: drawStrips(at, room, 0); break;
    case core: drawStrips(at, room, gmix::analogCount); break;
    case outputs: drawOutputs(at, room); break;
    default: drawEffects(at, room); break;
    }
}

void MxrView::drawStrips(ImVec2 pos, ImVec2 size, int first)
{
    const float gap = Theme::px(4.0f), detailW = std::min(Theme::px(460.0f), size.x * 0.28f);
    const float stripW = (size.x - detailW - gap * 18.0f) / 17.0f;
    const bool analog = first == 0;
    const int there = analog ? std::clamp(mxr.status().boards * 8, 0, gmix::analogCount) : gmix::usbCount;   // a board: eight inputs
    for (int k = 0; k < 16; ++k) {
        const ImVec2 at(pos.x + static_cast<float>(k) * (stripW + gap), pos.y);
        drawStrip(first + k, at, ImVec2(stripW, size.y));
        if (k >= there)   // no board for it: dimmed
            ImGui::GetWindowDrawList()->AddRectFilled(at, ImVec2(at.x + stripW, at.y + size.y), (Theme::background() & 0x00FFFFFFu) | 0x90000000u, Theme::px(4.0f));
    }
    drawMain(ImVec2(pos.x + 16.0f * (stripW + gap), pos.y), ImVec2(stripW, size.y));
    drawDetail(chosen[analog ? 0 : 1], ImVec2(pos.x + size.x - detailW, pos.y), ImVec2(detailW, size.y));
}

void MxrView::drawStrip(int strip, ImVec2 pos, ImVec2 size)
{
    const auto target = static_cast<std::uint8_t>(strip);
    int& pick = chosen[strip < gmix::analogCount ? 0 : 1];
    panel(pos, size);
    const Theme::PaletteScope colours(inkColour(), panelColour());
    const float pad = Theme::px(4.0f), gap = Theme::px(4.0f), x = pos.x + pad, w = size.x - 2.0f * pad, half = (w - gap) * 0.5f;
    float y = pos.y + pad;
    ImGui::PushID(strip);
    // its name: a tap puts it in the panel
    const float nameH = Theme::px(30.0f);
    title(ImVec2(x, y), w, stripName(strip).c_str(), pick == strip ? chosenColour : strip < gmix::analogCount ? analogColour : coreColour, nameH);
    ImGui::SetCursorScreenPos(ImVec2(x, y));
    if (ImGui::InvisibleButton("name", ImVec2(w, nameH)) && widgets::isTap()) pick = strip;
    y += nameH + gap;
    const float knobH = Theme::px(16.0f) + w * 0.55f + Theme::px(6.0f), sendH = Theme::px(16.0f) + w * 0.38f + Theme::px(6.0f);
    knob(target, gmix::inPan, ImVec2(x + w * 0.18f, y), ImVec2(w * 0.64f, knobH), static_cast<int>(KnobStyle::blue));
    y += knobH;
    static constexpr std::uint8_t sends[4] = {gmix::inSendDelay, gmix::inSendReverb, gmix::inSendAux1, gmix::inSendAux2};
    for (int k = 0; k < 4; ++k)
        knob(target, sends[k], ImVec2(x + static_cast<float>(k % 2) * w * 0.5f, y + static_cast<float>(k / 2) * sendH), ImVec2(w * 0.5f, sendH), static_cast<int>(KnobStyle::dark));
    y += 2.0f * sendH + gap;
    const float keyH = Theme::px(30.0f);
    key(target, gmix::inEqOn, ImVec2(x, y), ImVec2(half, keyH), "EQ");
    key(target, gmix::inCompOn, ImVec2(x + half + gap, y), ImVec2(half, keyH), "DYN");
    y += keyH + gap;
    key(target, gmix::inSolo, ImVec2(x, y), ImVec2(half, keyH), "SOLO");
    key(target, gmix::inMute, ImVec2(x + half + gap, y), ImVec2(half, keyH), "CUT", cutColour);
    y += keyH + gap;
    const float level = mxr.inputDb(strip);
    fader(target, gmix::inGain, ImVec2(x, y), ImVec2(x + w, pos.y + size.y - pad), &level, 1, &inShown[static_cast<std::size_t>(strip)], mxr.reductionDb(strip));
    ImGui::PopID();
}

void MxrView::drawMain(ImVec2 pos, ImVec2 size)
{
    panel(pos, size);
    const Theme::PaletteScope colours(inkColour(), panelColour());
    const float pad = Theme::px(4.0f), gap = Theme::px(4.0f), x = pos.x + pad, w = size.x - 2.0f * pad;
    float y = pos.y + pad;
    title(ImVec2(x, y), w, "MAIN", mainColour, Theme::px(30.0f));
    y += Theme::px(34.0f);
    const float knobH = Theme::px(16.0f) + w * 0.55f + Theme::px(6.0f);
    const auto one = [&](std::uint8_t target, std::uint8_t index, KnobStyle style, const char* label) {
        knob(target, index, ImVec2(x + w * 0.18f, y), ImVec2(w * 0.64f, knobH), static_cast<int>(style), label);
        y += knobH;
    };
    one(gmix::targetMaster, gmix::msAux1, KnobStyle::dark, nullptr);
    one(gmix::targetMaster, gmix::msAux2, KnobStyle::dark, nullptr);
    one(gmix::targetDelay, gmix::dlReturn, KnobStyle::red, "DELAY");
    one(gmix::targetReverb, gmix::rvReturn, KnobStyle::red, "REVERB");
    y += gap;
    // its level: the first output playing each side (none: no meter)
    float levels[2] = {-120.0f, -120.0f};
    for (int side = 0; side < 2; ++side)
        for (int o = 0; o < gmix::outputCount; ++o) {
            const auto t = static_cast<std::uint8_t>(gmix::targetOutput + o);
            if (static_cast<int>(mxr.value(t, gmix::outSource)) != gmix::srcMainL + side) continue;
            levels[side] = mxr.outputDb(o);
            break;
        }
    fader(gmix::targetMaster, gmix::msGain, ImVec2(x, y), ImVec2(x + w, pos.y + size.y - pad), levels, 2, mainShown.data());
}

void MxrView::drawDetail(int strip, ImVec2 pos, ImVec2 size)
{
    const auto target = static_cast<std::uint8_t>(strip);
    panel(pos, size);
    const Theme::PaletteScope colours(inkColour(), panelColour());
    const float pad = Theme::px(8.0f), x = pos.x + pad, w = size.x - 2.0f * pad, cell = w / 4.0f;
    const float keyW = Theme::px(76.0f), keyH = Theme::px(32.0f), titleH = Theme::px(30.0f);
    float y = pos.y + pad;
    title(ImVec2(x, y), w, (stripName(strip) + (strip < gmix::analogCount ? "   the input on the board" : "   from the core")).c_str(), chosenColour, titleH);
    y += titleH + pad;
    // what is left for the six rows of knobs: one for the input, two each for the EQ and the compressor, one for the sends
    const float headH = keyH + Theme::px(6.0f), knobH = std::clamp((pos.y + size.y - y - 3.0f * headH - pad * 4.0f) / 6.0f, Theme::px(60.0f), Theme::px(118.0f));
    const auto at = [&](int k, float top) { return ImVec2(x + static_cast<float>(k % 4) * cell, top + static_cast<float>(k / 4) * knobH); };
    const ImVec2 kn(cell, knobH);
    const auto heading = [&](const char* text) {
        widgets::textLeft(ImVec2(x + keyW + pad, y), ImVec2(x + w, y + keyH), text, Theme::px(14.0f), Theme::ink(Theme::labelAlpha));
        ImGui::GetWindowDrawList()->AddLine(ImVec2(x, y - Theme::px(4.0f)), ImVec2(x + w, y - Theme::px(4.0f)), Theme::ink(Theme::outlineAlpha), Theme::px(1.0f));
    };
    ImGui::PushID(1000 + strip);
    // the input: its analogue gain and its phase
    int k = 0;
    if (strip < gmix::analogCount) knob(target, gmix::inPga, at(k++, y), kn, static_cast<int>(KnobStyle::red), "PREAMP");
    knob(target, gmix::inGain, at(k++, y), kn, static_cast<int>(KnobStyle::red), "LEVEL");
    knob(target, gmix::inPan, at(k++, y), kn, static_cast<int>(KnobStyle::blue));
    key(target, gmix::inInvert, ImVec2(at(3, y).x + (cell - keyW) * 0.5f, y + (knobH - keyH) * 0.5f), ImVec2(keyW, keyH), "PHASE");
    y += knobH + pad;

    heading("EQ");
    key(target, gmix::inEqOn, ImVec2(x, y), ImVec2(keyW, keyH), "EQ");
    y += headH;
    static constexpr Placed eq[] = {
        {gmix::inLowGain, KnobStyle::red}, {gmix::inMidGain, KnobStyle::red}, {gmix::inHighGain, KnobStyle::red}, {gmix::inMidQ, KnobStyle::green},
        {gmix::inLowFreq, KnobStyle::blue}, {gmix::inMidFreq, KnobStyle::blue}, {gmix::inHighFreq, KnobStyle::blue}};
    k = 0;
    for (const Placed& e : eq) knob(target, e.param, at(k++, y), kn, static_cast<int>(e.style));
    y += 2.0f * knobH + pad;

    heading("COMPRESSOR");
    key(target, gmix::inCompOn, ImVec2(x, y), ImVec2(keyW, keyH), "DYN");
    {   // its gain reduction, right to left as it turns down
        const float bx = x + w * 0.5f, bw = w * 0.5f, f = std::clamp(mxr.reductionDb(strip) / 24.0f, 0.0f, 1.0f);
        ImDrawList* d = ImGui::GetWindowDrawList();
        d->AddRectFilled(ImVec2(bx, y + keyH * 0.3f), ImVec2(bx + bw, y + keyH * 0.7f), IM_COL32(24, 30, 40, 255), Theme::px(2.0f));
        d->AddRectFilled(ImVec2(bx + bw * (1.0f - f), y + keyH * 0.3f), ImVec2(bx + bw, y + keyH * 0.7f), IM_COL32(70, 150, 230, 255), Theme::px(2.0f));
    }
    y += headH;
    static constexpr Placed dyn[] = {
        {gmix::inThreshold, KnobStyle::red}, {gmix::inRatio, KnobStyle::green}, {gmix::inAttack, KnobStyle::white}, {gmix::inRelease, KnobStyle::white}, {gmix::inMakeup, KnobStyle::red}};
    k = 0;
    for (const Placed& e : dyn) knob(target, e.param, at(k++, y), kn, static_cast<int>(e.style));
    y += 2.0f * knobH + pad;

    heading("SENDS        PRE: before the fader");
    key(target, gmix::inSendsPre, ImVec2(x, y), ImVec2(keyW, keyH), "PRE");
    y += headH;
    k = 0;
    for (std::uint8_t p : {gmix::inSendDelay, gmix::inSendReverb, gmix::inSendAux1, gmix::inSendAux2}) knob(target, p, at(k++, y), kn, static_cast<int>(KnobStyle::dark));
    ImGui::PopID();
}

void MxrView::drawOutputs(ImVec2 pos, ImVec2 size)
{
    // the jacks on the left, the channels to the core on the right: what each plays, its level, its meter
    const float gap = Theme::px(12.0f), colW = (size.x - gap) * 0.5f, headH = Theme::px(32.0f);
    const float rowH = (size.y - headH) / 16.0f;
    const float dt = ImGui::GetIO().DeltaTime;
    ImDrawList* d = ImGui::GetWindowDrawList();
    for (int col = 0; col < 2; ++col) {
        const float x = pos.x + static_cast<float>(col) * (colW + gap);
        title(ImVec2(x, pos.y), colW, col == 0 ? "THE OUTPUTS ON THE BOARDS" : "TO THE CORE (its MXR strips)", col == 0 ? analogColour : coreColour, headH - Theme::px(4.0f));
        for (int k = 0; k < 16; ++k) {
            const int o = col * 16 + k;
            const auto target = static_cast<std::uint8_t>(gmix::targetOutput + o);
            const float y = pos.y + headH + static_cast<float>(k) * rowH, h = rowH - Theme::px(4.0f);
            d->AddRectFilled(ImVec2(x, y), ImVec2(x + colW, y + h), Theme::ink(0.08f), Theme::px(5.0f));
            const std::string name = (col == 0 ? "OUT " : "MXR ") + std::to_string(k + 1);
            widgets::textLeft(ImVec2(x + Theme::px(10.0f), y), ImVec2(x + Theme::px(90.0f), y + h), name.c_str(), Theme::px(15.0f), Theme::ink(Theme::textAlpha));
            ImGui::PushID(o);
            const float choiceX = x + Theme::px(90.0f), choiceW = colW * 0.42f;
            int source = static_cast<int>(mxr.value(target, gmix::outSource));
            ImGui::SetCursorScreenPos(ImVec2(choiceX, y + Theme::px(3.0f)));
            if (widgets::choice("source", (name + " PLAYS").c_str(), source, gmix::sourceCount, sourceName, ImVec2(choiceW, h - Theme::px(6.0f))))
                mxr.set(target, gmix::outSource, static_cast<float>(source));
            // the level, and under it the meter
            const float sx = choiceX + choiceW + Theme::px(10.0f), tw = Theme::px(80.0f), sw = x + colW - Theme::px(10.0f) - tw - sx;
            float t = static_cast<float>(mxr.raw(target, gmix::outGain)) / gmix::rawMax;
            ImGui::SetCursorScreenPos(ImVec2(sx, y + Theme::px(4.0f)));
            if (widgets::slider("level", ImVec2(sw, h * 0.62f), &t)) {
                const float db = gmix::toValue(gmix::outputParams[gmix::outGain], static_cast<int>(std::lround(t * gmix::rawMax)));
                mxr.set(target, gmix::outGain, std::fabs(db) < 0.4f ? 0.0f : db);
            }
            widgets::textLeft(ImVec2(sx + sw + Theme::px(8.0f), y), ImVec2(x + colW, y + h), valueText(gmix::outputParams[gmix::outGain], mxr.value(target, gmix::outGain)).c_str(),
                              Theme::px(13.0f), Theme::ink(Theme::textAlpha));
            float& shown = outShown[static_cast<std::size_t>(o)];
            const float now = scaled(mxr.outputDb(o));
            shown = now > shown ? now : std::max(now, shown - dt * 0.5f);
            const float my = y + h * 0.62f + Theme::px(8.0f), me = y + h - Theme::px(3.0f);
            d->AddRectFilled(ImVec2(sx, my), ImVec2(sx + sw, me), Theme::ink(Theme::idleAlpha), Theme::px(2.0f));
            if (shown > 0.0f)
                d->AddRectFilled(ImVec2(sx, my), ImVec2(sx + sw * shown, me), shown > scaled(0.0f) ? IM_COL32(255, 70, 50, 255) : IM_COL32(236, 112, 70, 255), Theme::px(2.0f));
            ImGui::PopID();
        }
    }
}

void MxrView::drawEffects(ImVec2 pos, ImVec2 size)
{
    const float gap = Theme::px(8.0f), pad = Theme::px(10.0f), titleH = Theme::px(34.0f);
    const float h = std::min((size.y - gap) * 0.5f, Theme::px(400.0f));
    const auto block = [&](ImVec2 at, ImVec2 room, const char* text, ImU32 colour) {
        panel(at, room);
        title(ImVec2(at.x + pad, at.y + pad), room.x - 2.0f * pad, text, colour, titleH);
    };
    const Theme::PaletteScope colours(inkColour(), panelColour());
    const float half = (size.x - gap) * 0.5f, top = pad * 2.0f + titleH;
    const float cell = (half - 2.0f * pad) / 4.0f, knobH = (h - top - pad) / 2.0f;
    const auto at = [&](ImVec2 o, int k) { return ImVec2(o.x + pad + static_cast<float>(k % 4) * cell, o.y + top + static_cast<float>(k / 4) * knobH); };
    const ImVec2 kn(cell, knobH);

    const ImVec2 dp = pos;
    block(dp, ImVec2(half, h), "DELAY", IM_COL32(150, 92, 60, 255));
    int k = 0;
    static constexpr Placed dl[] = {{gmix::dlTimeL, KnobStyle::white}, {gmix::dlTimeR, KnobStyle::white}, {gmix::dlFeedback, KnobStyle::brown},
        {gmix::dlDamp, KnobStyle::blue}, {gmix::dlReturn, KnobStyle::red}, {gmix::dlToReverb, KnobStyle::dark}};
    for (const Placed& e : dl) knob(gmix::targetDelay, e.param, at(dp, k++), kn, static_cast<int>(e.style));
    key(gmix::targetDelay, gmix::dlPingPong, ImVec2(at(dp, k).x + cell * 0.12f, at(dp, k).y + knobH * 0.5f - Theme::px(22.0f)), ImVec2(cell * 0.76f, Theme::px(44.0f)), "PING PONG");

    const ImVec2 rp(pos.x + half + gap, pos.y);
    block(rp, ImVec2(half, h), "REVERB", IM_COL32(70, 96, 150, 255));
    k = 0;
    static constexpr Placed rv[] = {{gmix::rvSize, KnobStyle::brown}, {gmix::rvDecay, KnobStyle::white}, {gmix::rvDamp, KnobStyle::blue},
        {gmix::rvPredelay, KnobStyle::white}, {gmix::rvWidth, KnobStyle::green}, {gmix::rvReturn, KnobStyle::red}};
    for (const Placed& e : rv) knob(gmix::targetReverb, e.param, at(rp, k++), kn, static_cast<int>(e.style));

    const ImVec2 mp(pos.x, pos.y + h + gap);
    block(mp, ImVec2(half, top + knobH + pad), "MASTER", mainColour);
    k = 0;
    for (std::uint8_t p : {gmix::msGain, gmix::msAux1, gmix::msAux2}) knob(gmix::targetMaster, p, at(mp, k++), kn, static_cast<int>(KnobStyle::red));
}
