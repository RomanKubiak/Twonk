#include "UI/GlDraw.hpp"
#include "CellPanelView.hpp"

#include "UI/Theme.hpp"
#include "UI/Widgets/Button.hpp"
#include "UI/Widgets/Choice.hpp"
#include "UI/Widgets/Group.hpp"
#include "UI/Widgets/Knob.hpp"
#include "UI/Widgets/PanelSwitch.hpp"
#include "UI/Widgets/Slider.hpp"
#include "UI/Widgets/Text.hpp"
#include "UI/Widgets/Touch.hpp"

#include <algorithm>
#include <cmath>
#include <cfloat>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string>

/// @file CellPanelView.cpp
/// @brief A cell's panel on the screen; see CellPanelView.hpp and scripture/brain/cells.md.

namespace cellpanel {

namespace {

ImU32 colourOf(const CellUi::Colour& c)
{
    switch (c.theme) {
    case CellUi::Colour::literal:
        return IM_COL32((c.rgba >> 24) & 0xFF, (c.rgba >> 16) & 0xFF, (c.rgba >> 8) & 0xFF, c.rgba & 0xFF);
    case CellUi::Colour::dim: return Theme::ink(Theme::labelAlpha);
    case CellUi::Colour::accent: return Theme::accent(1.0f);
    case CellUi::Colour::panel: return Theme::background();
    case CellUi::Colour::well: return Theme::ink(0.08f);
    case CellUi::Colour::ink: break;
    }
    return Theme::ink(Theme::textAlpha);
}

/// @brief A rectangle's light: three soft ones round it, each further out.
void glowRound(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 col, float round, float reach)
{
    const ImU32 alpha = static_cast<ImU32>(static_cast<float>(col >> IM_COL32_A_SHIFT) * 0.13f);
    const ImU32 soft = (col & ~IM_COL32_A_MASK) | (alpha << IM_COL32_A_SHIFT);
    for (int k = 3; k > 0; --k) {
        const float out = reach * static_cast<float>(k) / 3.0f;
        dl->AddRectFilled(ImVec2(a.x - out, a.y - out), ImVec2(b.x + out, b.y + out), soft, round + out);
    }
}

/// @brief A script's bitmap: each row's runs of pixels as one rectangle.
void pixels(ImDrawList* dl, const std::string& rows, ImVec2 at, float size, ImU32 col, float glow)
{
    const auto runs = [&](const auto& each) {
        float y = at.y;
        std::size_t line = 0;
        for (std::size_t i = 0; i <= rows.size(); ++i) {
            if (i == rows.size() || rows[i] == '\n') {
                y += size;
                line = i + 1;
                continue;
            }
            if (rows[i] == ' ') continue;
            std::size_t end = i;
            while (end < rows.size() && rows[end] != ' ' && rows[end] != '\n') ++end;
            each(ImVec2(at.x + static_cast<float>(i - line) * size, y), ImVec2(at.x + static_cast<float>(end - line) * size, y + size));
            i = end - 1;
        }
    };
    // the glow: one soft halo round the whole bitmap - a halo a run made a line of pixel text into
    // thousands of rounded rectangles (a METASONIX panel past 100k vertices a frame on the Pi)
    if (glow > 0.0f) {
        ImVec2 lo(FLT_MAX, FLT_MAX), hi(-FLT_MAX, -FLT_MAX);
        runs([&](ImVec2 a, ImVec2 b) {
            lo = ImVec2(std::min(lo.x, a.x), std::min(lo.y, a.y));
            hi = ImVec2(std::max(hi.x, b.x), std::max(hi.y, b.y));
        });
        if (lo.x < hi.x) glowRound(dl, lo, hi, col, size, glow);
    }
    runs([&](ImVec2 a, ImVec2 b) { dl->AddRectFilled(a, b, col); });
}

/// @brief A picture, a rectangle for each run of dots of one colour (in draw.keep that is made once).
void image(ImDrawList* dl, const Picture& p, ImVec2 at, float size)
{
    for (int y = 0; y < p.h; ++y) {
        const std::uint32_t* row = &p.dots[static_cast<std::size_t>(y) * static_cast<std::size_t>(p.w)];
        for (int x = 0; x < p.w;) {
            const std::uint32_t v = row[x];
            int end = x + 1;
            while (end < p.w && row[end] == v) ++end;
            if ((v & 0xFF) != 0)
                dl->AddRectFilled(ImVec2(at.x + static_cast<float>(x) * size, at.y + static_cast<float>(y) * size), ImVec2(at.x + static_cast<float>(end) * size, at.y + static_cast<float>(y + 1) * size), IM_COL32(v >> 24, v >> 16 & 255, v >> 8 & 255, v & 255));
            x = end;
        }
    }
}

/// @brief Grey out what is drawn in a rectangle (ui.dim): the background over it, half through.
void dimOver(ImVec2 a, ImVec2 b)
{
    const ImU32 bg = Theme::background();
    ImGui::GetWindowDrawList()->AddRectFilled(a, b, (bg & 0x00FFFFFF) | (150u << IM_COL32_A_SHIFT));
}

/// @brief How wide a control is next to a knob.
float unitsOf(const CellUi& ui, const ctrlr::Control& c)
{
    if (c.widget == "meter") return 0.35f;
    if (c.widget == "canvas") return 3.0f;
    switch (ui.widgetOf(c.index, c.widget)) {
    case cell::slider: return 1.5f;
    case cell::list: return 1.6f;
    case cell::combo: return 1.6f;
    case cell::radio: {
        const cell::ParamInfo& p = ui.descriptor().params[std::max(c.index, 0)];
        return std::max(1.5f, 0.55f * static_cast<float>(p.options));
    }
    default: return 1.0f;
    }
}

constexpr long long pointerFinger = -1;   ///< the pointer's number among a canvas's fingers

struct Drawer {
    CellUi& ui;
    CellUi::Host& host;

    /// @brief Parameter @p index as widget @p widget, labelled @p label ("" for its own), in a..b;
    ///        a knob in @p style.
    void param(int index, int widget, const std::string& label, ImVec2 a, ImVec2 b, widgets::KnobStyle style = widgets::KnobStyle::silver)
    {
        if (index < 0 || index >= static_cast<int>(ui.descriptor().paramCount) || b.x - a.x < 4.0f || b.y - a.y < 4.0f)
            return;
        const cell::ParamInfo& p = ui.descriptor().params[index];
        const std::string name = ui.label(p.id, label.empty() ? std::string(p.label) : label);
        const std::string text = host.text(index);
        const float v = host.value(index);
        const ImVec2 size(b.x - a.x, b.y - a.y);
        const float labelH = Theme::px(16.0f);
        ImGui::PushID(index);
        ImGui::PushID(widget);
        switch (widget) {
        case cell::knob:
        default: {
            float t = (v - p.min) / (p.max - p.min);
            ImGui::SetCursorScreenPos(a);
            if (widgets::knob("k", size, &t, name.c_str(), text.c_str(), style)) {
                float nv = p.min + std::clamp(t, 0.0f, 1.0f) * (p.max - p.min);
                if (p.kind == cell::option) nv = std::round(nv);
                host.setValue(index, nv);
            }
            break;
        }
        case cell::slider: {
            widgets::textCentered(a, ImVec2(b.x, a.y + labelH), name.c_str(), Theme::px(11.0f), Theme::ink(Theme::labelAlpha));
            widgets::textCentered(ImVec2(a.x, b.y - labelH), b, text.c_str(), Theme::px(12.0f), Theme::ink(Theme::textAlpha));
            float t = (v - p.min) / (p.max - p.min);
            const float h = std::min(Theme::px(44.0f), size.y - 2.0f * labelH);
            ImGui::SetCursorScreenPos(ImVec2(a.x, a.y + (size.y - h) * 0.5f));
            if (h > 4.0f && widgets::slider("s", ImVec2(size.x, h), &t)) host.setValue(index, p.min + std::clamp(t, 0.0f, 1.0f) * (p.max - p.min));
            break;
        }
        case cell::list: {
            widgets::textLeft(a, ImVec2(b.x, a.y + labelH), name.c_str(), Theme::px(11.0f), Theme::ink(Theme::labelAlpha));
            int chosen = static_cast<int>(std::lround(v));
            const float h = std::min(Theme::px(44.0f), size.y - labelH);
            ImGui::SetCursorScreenPos(ImVec2(a.x, a.y + labelH));
            const cell::ParamInfo* info = &p;
            if (p.options > 0 &&
                widgets::choice("l", name.c_str(), chosen, static_cast<int>(p.options), [info](int o) { return std::string(info->optionNames[o]); },
                                ImVec2(size.x, h)))
                host.setValue(index, static_cast<float>(chosen));
            break;
        }
        case cell::combo: {
            widgets::textLeft(a, ImVec2(b.x, a.y + labelH), name.c_str(), Theme::px(11.0f), Theme::ink(Theme::labelAlpha));
            int chosen = static_cast<int>(std::lround(v));
            const float h = std::min(Theme::px(40.0f), size.y - labelH);
            ImGui::SetCursorScreenPos(ImVec2(a.x, a.y + labelH));
            const cell::ParamInfo* info = &p;
            if (p.options > 0 &&
                widgets::combo("c", chosen, static_cast<int>(p.options), [info](int o) { return std::string(info->optionNames[o]); }, ImVec2(size.x, h)))
                host.setValue(index, static_cast<float>(chosen));
            break;
        }
        case cell::radio: {
            widgets::textLeft(a, ImVec2(b.x, a.y + labelH), name.c_str(), Theme::px(11.0f), Theme::ink(Theme::labelAlpha));
            const int n = std::max(1, static_cast<int>(p.options));
            const float gap = Theme::px(3.0f);
            const float w = (size.x - gap * static_cast<float>(n - 1)) / static_cast<float>(n);
            const float h = std::min(Theme::px(40.0f), size.y - labelH);
            for (int o = 0; o < n; ++o) {
                ImGui::SetCursorScreenPos(ImVec2(a.x + static_cast<float>(o) * (w + gap), a.y + labelH));
                ImGui::PushID(o);
                if (widgets::button("o", p.optionNames[o], ImVec2(w, h), std::lround(v) == o)) host.setValue(index, static_cast<float>(o));
                ImGui::PopID();
            }
            break;
        }
        case cell::button: {
            // momentary: the last option (or max) while held
            const float h = std::min(Theme::px(44.0f), size.y);
            ImGui::SetCursorScreenPos(ImVec2(a.x, a.y + (size.y - h) * 0.5f));
            const bool on = v > p.min;
            widgets::button("b", name.c_str(), ImVec2(size.x, h), on);
            const bool held = widgets::touch::hold().held;
            if (held != on) host.setValue(index, held ? p.max : p.min);
            break;
        }
        case cell::toggle: {
            const int n = p.options > 0 ? static_cast<int>(p.options) : 2;
            const char* names[cell::maxOptions];
            static const char* const offOn[2] = {"OFF", "ON"};
            for (int o = 0; o < n && o < cell::maxOptions; ++o) names[o] = p.options > 0 ? p.optionNames[o] : offOn[o];
            int at = std::clamp(static_cast<int>(std::lround(p.options > 0 ? v : (v - p.min) / (p.max - p.min))), 0, n - 1);
            ImGui::SetCursorScreenPos(a);
            if (widgets::panelSwitch("t", size, name.c_str(), names, n, &at))
                host.setValue(index, p.options > 0 ? static_cast<float>(at) : (at ? p.max : p.min));
            break;
        }
        }
        ImGui::PopID();
        ImGui::PopID();
        if (ui.dimmed(p.id)) dimOver(a, b);
    }

    /// @brief Meter @p index in a..b: a level fills up (-60..0 dB), a gain reduction down from the top (0..24 dB).
    ///        @p label under it ("" for none; the row is kept so meters side by side line up).
    void meter(int index, const std::string& label, ImVec2 a, ImVec2 b)
    {
        if (index < 0 || index >= static_cast<int>(ui.descriptor().meterCount))
            return;
        const cell::MeterInfo& m = ui.descriptor().meters[index];
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float labelH = Theme::px(14.0f);
        const ImVec2 wellA(a.x, a.y), wellB(b.x, b.y - labelH);
        dl->AddRectFilled(wellA, wellB, colourOf({CellUi::Colour::well, 0}), Theme::px(2.0f));
        const float v = std::max(host.meter(index), 1e-6f);
        const float h = wellB.y - wellA.y;
        if (m.kind == cell::gain) {
            const float dB = std::clamp(-20.0f * std::log10(std::min(v, 1.0f)), 0.0f, 24.0f);
            dl->AddRectFilled(wellA, ImVec2(wellB.x, wellA.y + h * dB / 24.0f), IM_COL32(240, 160, 32, 255), Theme::px(2.0f));
        } else {
            const float dB = 20.0f * std::log10(v);
            const float t = std::clamp((dB + 60.0f) / 60.0f, 0.0f, 1.0f);
            dl->AddRectFilled(ImVec2(wellA.x, wellB.y - h * t), wellB, dB > 0.0f ? IM_COL32(226, 58, 40, 255) : IM_COL32(60, 200, 100, 255),
                              Theme::px(2.0f));
        }
        const std::string name = ui.label(m.id, label);
        if (!name.empty())
            widgets::textCentered(ImVec2(a.x - Theme::px(8.0f), b.y - labelH), ImVec2(b.x + Theme::px(8.0f), b.y), name.c_str(), Theme::px(9.5f),
                                  Theme::ink(Theme::labelAlpha));
    }

    /// @brief The Lua's canvas @p id ("" for the whole panel) in a..b.
    void canvas(const std::string& id, ImVec2 a, ImVec2 b)
    {
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        CellUi::Pointer pointer;
        pointer.x = mouse.x - a.x;
        pointer.y = mouse.y - a.y;
        const bool over = ImGui::IsWindowHovered() && mouse.x >= a.x && mouse.x < b.x && mouse.y >= a.y && mouse.y < b.y;
        // a drag that began on this canvas stays its own until it is let go, wherever it goes
        ImGuiStorage* kept = ImGui::GetStateStorage();
        const ImGuiID heldId = ImGui::GetID((id + "##held").c_str());
        bool mine = kept->GetBool(heldId);
        if (over && ImGui::IsMouseClicked(0)) mine = true;
        else if (!ImGui::IsMouseDown(0)) mine = false;
        kept->SetBool(heldId, mine);
        pointer.inside = over || mine;
        pointer.down = pointer.inside && ImGui::IsMouseDown(0);
        pointer.pressed = over && ImGui::IsMouseClicked(0);
        // every finger on it. While the pointer plays the keys beside the canvas, the first of the others is the one that
        // draw.pointer tells of, until it is lifted
        if (pointer.down) pointer.id = pointerFinger;
        std::vector<CellUi::Pointer::Other>& others = pointer.others;
        if (!ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId))
            for (const widgets::touch::Finger* f : widgets::touch::down())   // one that a widget on the canvas has is that one's
                if (f->owner == 0 && f->start.x >= a.x && f->start.x < b.x && f->start.y >= a.y && f->start.y < b.y) others.push_back({f->pos.x - a.x, f->pos.y - a.y, f->id + 1, f->fresh});
        int& leads = *kept->GetIntRef(ImGui::GetID((id + "##leads").c_str()), 0);   // that finger, 0 for none
        auto lead = std::find_if(others.begin(), others.end(), [&](const CellUi::Pointer::Other& o) { return static_cast<int>(o.id) == leads; });
        if (lead == others.end()) {
            leads = 0;
            if (!pointer.down) lead = std::find_if(others.begin(), others.end(), [](const CellUi::Pointer::Other& o) { return o.pressed; });
        }
        if (lead != others.end()) {
            const CellUi::Pointer::Other f = *lead;
            leads = static_cast<int>(f.id);
            others.erase(lead);
            if (pointer.down) others.push_back({pointer.x, pointer.y, pointerFinger, pointer.pressed});   // it came later
            pointer.x = f.x, pointer.y = f.y, pointer.id = f.id;
            pointer.inside = pointer.down = true;
            pointer.pressed = f.pressed;
        }
        if (static const char* const taps = std::getenv("TWONK_CELL_TAPS"); taps) {   // screenshots: "0.2,0.3 0.5,0.7", taps in shares of the canvas
            const int frame = ImGui::GetFrameCount() - 60;
            float tx = 0.0f, ty = 0.0f;
            int used = 0, n = 0;
            for (const char* at = taps; frame >= 0 && std::sscanf(at, " %f,%f%n", &tx, &ty, &used) == 2; at += used, ++n)
                if (frame / 8 == n && frame % 8 < 2) {
                    pointer.x = tx * (b.x - a.x), pointer.y = ty * (b.y - a.y);
                    pointer.inside = pointer.down = true;
                    pointer.pressed = frame % 8 == 0;
                }
        }
        // its own list, as a widget may draw a canvas again; the room of the last one is used again
        static std::vector<std::vector<CellUi::Command>> spare;
        std::vector<CellUi::Command> list;
        if (!spare.empty()) list = std::move(spare.back()), spare.pop_back();
        ui.draw(id, b.x - a.x, b.y - a.y, pointer, list);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->PushClipRect(a, b, true);
        ImGui::PushID(id.c_str());
        int n = 0;
        things(list, a, n, dl);
        ImGui::PopID();
        dl->PopClipRect();
        spare.push_back(std::move(list));
    }

    /// @brief The triangles of what draw.keep has: made once, and drawn anywhere while the colours and the font's
    ///        picture are the same.
    struct Made {
        ImU32 ink = 0, accent = 0;
        int atlas = -1;
        std::unique_ptr<gldraw::Still> shape;
    };
    static bool plainShapes(const std::vector<CellUi::Command>& list)
    {
        using Kind = CellUi::Command::Kind;
        return std::all_of(list.begin(), list.end(), [](const CellUi::Command& c) {
            return c.kind == Kind::rect || c.kind == Kind::line || c.kind == Kind::circle || c.kind == Kind::pixels || c.kind == Kind::path || c.kind == Kind::image;
        });
    }
    void still(CellUi::Kept& k, ImVec2 a, int& n)
    {
        if (!plainShapes(k.list)) return things(k.list, a, n, ImGui::GetWindowDrawList());
        const int atlas = ImGui::GetIO().Fonts->TexData ? ImGui::GetIO().Fonts->TexData->UniqueID : 0;
        Made* m = static_cast<Made*>(k.made.get());
        if (!m || m->atlas != atlas || m->ink != Theme::ink(1.0f) || m->accent != Theme::accent(1.0f)) {
            ImDrawList own(ImGui::GetDrawListSharedData());
            own._ResetForNewFrame();
            own.PushTexture(ImGui::GetIO().Fonts->TexRef);
            own.PushClipRect(ImVec2(-1e5f, -1e5f), ImVec2(1e5f, 1e5f));
            own.Flags = ImGui::GetWindowDrawList()->Flags;
            things(k.list, ImVec2(0.0f, 0.0f), n, &own);
            const auto made = std::make_shared<Made>();
            made->ink = Theme::ink(1.0f), made->accent = Theme::accent(1.0f), made->atlas = atlas, made->shape = std::make_unique<gldraw::Still>(own);
            k.made = made, m = made.get();
        }
        m->shape->draw(ImGui::GetWindowDrawList(), a);
    }

    /// @brief What a script drew, on a canvas from @p a on; @p n: how many before, for the widgets' names.
    void things(const std::vector<CellUi::Command>& list, ImVec2 a, int& n, ImDrawList* dl)
    {
        for (const CellUi::Command& c : list) {
            const ImU32 col = colourOf(c.colour);
            std::optional<Theme::PaletteScope> dark;
            if (c.dark) dark.emplace(ImVec4(0.94f, 0.94f, 0.92f, 1.0f), ImVec4(0.05f, 0.05f, 0.055f, 1.0f));
            const ImVec2 p0(a.x + c.x, a.y + c.y), p1(a.x + c.x + c.w, a.y + c.y + c.h);
            switch (c.kind) {
            case CellUi::Command::Kind::kept: still(*c.kept, a, n); break;
            case CellUi::Command::Kind::rect:
                if (c.glow > 0.0f) glowRound(dl, p0, p1, col, c.round, c.glow);
                if (c.fill) dl->AddRectFilled(p0, p1, col, c.round);
                else dl->AddRect(p0, p1, col, c.round, c.thick);
                break;
            case CellUi::Command::Kind::line:
                if (c.glow > 0.0f) {
                    const ImU32 soft = (col & ~IM_COL32_A_MASK) | (static_cast<ImU32>(static_cast<float>(col >> IM_COL32_A_SHIFT) * 0.13f) << IM_COL32_A_SHIFT);
                    for (int k = 3; k > 0; --k) dl->AddLine(p0, ImVec2(a.x + c.w, a.y + c.h), soft, c.thick + c.glow * 2.0f * static_cast<float>(k) / 3.0f);
                }
                dl->AddLine(p0, ImVec2(a.x + c.w, a.y + c.h), col, c.thick);
                break;
            case CellUi::Command::Kind::image: image(dl, *c.picture, p0, c.size); break;
            case CellUi::Command::Kind::pixels: pixels(dl, c.text, p0, c.size, col, c.glow); break;
            case CellUi::Command::Kind::path: {
                static std::vector<ImVec2> way;
                way.clear();
                for (std::size_t i = 0; i + 1 < c.points.size(); i += 2) way.emplace_back(a.x + c.points[i], a.y + c.points[i + 1]);
                if (way.size() < 2) break;
                if (c.base >= 0.0f) {
                    const float base = a.y + c.base;
                    const ImU32 shade = colourOf(c.band);
                    for (std::size_t i = 0; i + 1 < way.size(); ++i)
                        dl->AddQuadFilled(way[i], way[i + 1], ImVec2(way[i + 1].x, base), ImVec2(way[i].x, base), shade);
                }
                if (c.glow > 0.0f) {
                    const ImU32 soft = (col & ~IM_COL32_A_MASK) | (static_cast<ImU32>(static_cast<float>(col >> IM_COL32_A_SHIFT) * 0.13f) << IM_COL32_A_SHIFT);
                    for (int k = 3; k > 0; --k) dl->AddPolyline(way.data(), static_cast<int>(way.size()), soft, c.thick + c.glow * 2.0f * static_cast<float>(k) / 3.0f);
                }
                dl->AddPolyline(way.data(), static_cast<int>(way.size()), col, c.thick);
                break;
            }
            case CellUi::Command::Kind::circle:
                if (c.fill) dl->AddCircleFilled(p0, c.w, col);
                else dl->AddCircle(p0, c.w, col, 0, c.thick);
                break;
            case CellUi::Command::Kind::text: {
                const float size = c.size > 0.0f ? c.size : Theme::px(13.0f);
                if (c.w <= 0.0f) {
                    widgets::text(p0, c.text.c_str(), size, col);
                } else {
                    const ImVec2 q1(p0.x + c.w, p0.y + (c.h > 0.0f ? c.h : size * 1.3f));
                    if (c.align == 1) widgets::textCentered(p0, q1, c.text.c_str(), size, col);
                    else if (c.align == 2) {
                        const float tw = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, c.text.c_str()).x;
                        widgets::text(ImVec2(q1.x - tw, p0.y), c.text.c_str(), size, col);
                    } else widgets::textLeft(p0, q1, c.text.c_str(), size, col);
                }
                break;
            }
            case CellUi::Command::Kind::widget:
                ImGui::PushID(n);
                param(c.index, c.widget >= 0 ? c.widget : ui.widgetOf(c.index, ""), c.text, p0, p1,
                      c.dark ? widgets::KnobStyle::evolver : widgets::KnobStyle::silver);
                ImGui::PopID();
                break;
            case CellUi::Command::Kind::knob: {
                if (c.index < 0 || c.index >= static_cast<int>(ui.descriptor().paramCount) || c.w < 4.0f) break;
                const cell::ParamInfo& p = ui.descriptor().params[c.index];
                float t = (host.value(c.index) - p.min) / (p.max - p.min);
                ImGui::PushID(n);
                if (widgets::bandKnob("b", p0, c.w, &t, colourOf(c.band), col, colourOf(c.cap))) {
                    const float v = p.min + std::clamp(t, 0.0f, 1.0f) * (p.max - p.min);
                    host.setValue(c.index, p.kind == cell::option ? std::round(v) : v);
                }
                ImGui::PopID();
                break;
            }
            case CellUi::Command::Kind::meter: meter(c.index, c.text, p0, p1); break;
            case CellUi::Command::Kind::button:
                ImGui::SetCursorScreenPos(p0);
                ImGui::PushID(n);
                widgets::button("b", c.text.c_str(), ImVec2(c.w, c.h), c.lit);   // the tap is the Lua's (draw.button's answer)
                ImGui::PopID();
                break;
            }
            ++n;
        }
    }

    /// @brief A plain page: its panels in rows of boxes, the rows chosen so the knobs come out biggest.
    void plain(const ctrlr::Page& page, ImVec2 pos, ImVec2 size)
    {
        struct Box { const ctrlr::Panel* panel; float units; };
        std::vector<Box> boxes;
        for (const ctrlr::Panel& pn : page.panels) {
            if (!ui.shown(pn.title)) continue;
            float u = 0.0f;
            for (const ctrlr::Group& g : pn.groups)
                for (const ctrlr::Control& c : g.controls)
                    if (ui.shown(c.param)) u += unitsOf(ui, c);
            if (u > 0.0f) boxes.push_back({&pn, u * std::max(0.1f, pn.width)});
        }
        if (boxes.empty()) return;
        const float gap = Theme::px(6.0f), inset = Theme::px(16.0f);
        // rows: the panels in order, split where a row's share is full
        std::vector<std::vector<int>> best;
        float bestScore = -1.0f;
        float total = 0.0f;
        for (const Box& b : boxes) total += b.units;
        for (int rows = 1; rows <= std::min<int>(3, static_cast<int>(boxes.size())); ++rows) {
            std::vector<std::vector<int>> split(1);
            float acc = 0.0f;
            for (int i = 0; i < static_cast<int>(boxes.size()); ++i) {
                if (acc >= total / static_cast<float>(rows) * static_cast<float>(split.size()) - 0.01f && static_cast<int>(split.size()) < rows &&
                    !split.back().empty())
                    split.emplace_back();
                split.back().push_back(i);
                acc += boxes[static_cast<std::size_t>(i)].units;
            }
            const float rowH = (size.y - gap * static_cast<float>(split.size() - 1)) / static_cast<float>(split.size()) - inset;
            float unitW = 1e9f;
            for (const auto& row : split) {
                float u = 0.0f;
                for (const int i : row) u += boxes[static_cast<std::size_t>(i)].units;
                unitW = std::min(unitW, (size.x - (gap + inset) * static_cast<float>(row.size())) / u);
            }
            const float score = std::min(unitW, rowH * 0.8f);
            if (score > bestScore + 0.5f) bestScore = score, best = split;
        }
        const float rowH = (size.y - gap * static_cast<float>(best.size() - 1)) / static_cast<float>(best.size());
        for (std::size_t r = 0; r < best.size(); ++r) {
            float u = 0.0f;
            for (const int i : best[r]) u += boxes[static_cast<std::size_t>(i)].units;
            const float unitW = (size.x - gap * static_cast<float>(best[r].size() - 1)) / u;
            float x = pos.x;
            const float y = pos.y + static_cast<float>(r) * (rowH + gap);
            for (const int i : best[r]) {
                const Box& bx = boxes[static_cast<std::size_t>(i)];
                const float w = bx.units * unitW;
                const ImVec4 in = widgets::groupBox(ImVec2(x, y), ImVec2(w, rowH), bx.panel->title.c_str());
                ImGui::PushID(bx.panel);
                float cu = 0.0f;
                for (const ctrlr::Group& g : bx.panel->groups)
                    for (const ctrlr::Control& c : g.controls)
                        if (ui.shown(c.param)) cu += unitsOf(ui, c);
                const float each = (in.z - in.x) / cu;
                float cx = in.x;
                int k = 0;
                for (const ctrlr::Group& g : bx.panel->groups)
                    for (const ctrlr::Control& c : g.controls) {
                        if (!ui.shown(c.param)) continue;
                        const float cw = unitsOf(ui, c) * each;
                        const ImVec2 a(cx + Theme::px(2.0f), in.y), b(cx + cw - Theme::px(2.0f), in.w);
                        ImGui::PushID(k++);
                        if (c.widget == "meter") meter(ui.findMeter(c.param), c.label, a, b);
                        else if (c.widget == "canvas") canvas(c.param, a, b);
                        else param(c.index, ui.widgetOf(c.index, c.widget), c.label, a, b);
                        ImGui::PopID();
                        cx += cw;
                    }
                ImGui::PopID();
                x += w + gap;
            }
        }
    }

    /// @brief "{var}" in @p s replaced by the vars' values.
    std::string resolve(const std::string& s) const
    {
        std::string out;
        for (std::size_t i = 0; i < s.size(); ++i) {
            const std::size_t end = s[i] == '{' ? s.find('}', i) : std::string::npos;
            if (end == std::string::npos) {
                out += s[i];
                continue;
            }
            out += std::to_string(ui.var(s.substr(i + 1, end - i - 1)));
            i = end;
        }
        return out;
    }

    /// @brief A front panel: its elements where the design puts them, scaled to fit.
    void absolute(const ctrlr::Page& page, ImVec2 pos, ImVec2 size)
    {
        const float s = std::min(size.x / page.designW, size.y / page.designH);
        const ImVec2 o(pos.x + (size.x - page.designW * s) * 0.5f, pos.y + (size.y - page.designH * s) * 0.5f);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        int k = 0;
        for (const ctrlr::Element& e : page.elements) {
            ++k;
            if (!e.id.empty() && !ui.shown(e.id)) continue;
            if (!e.whenVar.empty() && std::find(e.whenIn.begin(), e.whenIn.end(), ui.var(e.whenVar)) == e.whenIn.end()) continue;
            const ImVec2 a(o.x + e.x * s, o.y + e.y * s), b(o.x + (e.x + e.w) * s, o.y + (e.y + e.h) * s);
            const std::string label = e.id.empty() ? e.label : ui.label(e.id, e.label);
            ImGui::PushID(k);
            const int index = e.param.empty() ? -1 : ui.find(resolve(e.param));
            if (e.type == "section") {
                dl->AddRect(a, b, Theme::ink(0.25f), Theme::px(6.0f));
                widgets::text(ImVec2(a.x + Theme::px(8.0f), a.y + Theme::px(4.0f)), e.text.c_str(), Theme::px(11.0f), Theme::ink(Theme::labelAlpha));
            } else if (e.type == "knob" || e.type == "slider" || e.type == "choice" || e.type == "switch") {
                const int w = e.type == "knob" ? cell::knob : e.type == "slider" ? cell::slider : e.type == "choice" ? cell::list : cell::toggle;
                param(index, e.style.empty() ? w : ui.widgetOf(index, e.style), label, a, b);
            } else if (e.type == "key") {
                int lit = e.id.empty() ? -1 : ui.lit(e.id);
                if (lit < 0) lit = !e.var.empty() ? ui.var(e.var) == e.value : index >= 0 ? host.value(index) > ui.descriptor().params[index].min : 0;
                ImGui::SetCursorScreenPos(a);
                if (widgets::button("key", label.c_str(), ImVec2(b.x - a.x, b.y - a.y), lit != 0)) {
                    if (!e.var.empty()) ui.setVar(e.var, e.value);
                    if (index >= 0) {
                        const cell::ParamInfo& p = ui.descriptor().params[index];
                        const float v = host.value(index);
                        host.setValue(index, p.kind == cell::option ? std::fmod(std::round(v) + 1.0f, static_cast<float>(std::max(1u, p.options)))
                                                                    : (v > p.min ? p.min : p.max));
                    }
                    if (e.action.rfind("page:", 0) == 0) {
                        const auto& pages = ui.pages();
                        for (std::size_t p = 0; p < pages.size(); ++p)
                            if (pages[p].name == e.action.substr(5)) ui.setPage(static_cast<int>(p));
                    }
                    if (!e.id.empty()) ui.tap(e.id);
                }
            } else if (e.type == "led") {
                const bool on = !e.var.empty() && ui.var(e.var) == e.value;
                const ImU32 col = e.led == "blue" ? IM_COL32(60, 130, 230, 255) : IM_COL32(226, 58, 40, 255);
                dl->AddCircleFilled(ImVec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f), std::min(b.x - a.x, b.y - a.y) * 0.18f, on ? col : Theme::ink(0.15f));
            } else if (e.type == "text" || e.type == "title") {
                const float size = e.size * s;
                const ImU32 col = colourOf(CellUi::colour(e.colour));
                const std::string t = e.id.empty() ? e.text : ui.label(e.id, e.text);
                if (e.align == "center") widgets::textCentered(a, b, t.c_str(), size, col);
                else widgets::textLeft(a, b, t.c_str(), size, col);
            } else if (e.type == "line") {
                dl->AddLine(a, b, Theme::ink(0.3f), std::max(1.0f, s * 2.0f));
            } else if (e.type == "list" && !e.var.empty()) {
                const int n = static_cast<int>(e.items.size());
                const float h = (b.y - a.y) / static_cast<float>(std::max(1, n));
                for (int i = 0; i < n; ++i) {
                    ImGui::SetCursorScreenPos(ImVec2(a.x, a.y + static_cast<float>(i) * h));
                    ImGui::PushID(i);
                    if (widgets::button("i", e.items[static_cast<std::size_t>(i)].c_str(), ImVec2(b.x - a.x, h - Theme::px(2.0f)), ui.var(e.var) == i))
                        ui.setVar(e.var, i);
                    ImGui::PopID();
                }
            } else if (e.type == "meter") {
                meter(ui.findMeter(e.meter), label, a, b);
            } else if (e.type == "canvas") {
                canvas(e.id, a, b);
            }
            if (!e.id.empty() && ui.dimmed(e.id)) dimOver(a, b);
            ImGui::PopID();
        }
    }
};

}  // namespace

void draw(CellRack::Panel& panel, ImVec2 pos, ImVec2 size, bool rack)
{
    if (!panel.ui || !panel.host) {
        const std::string what = panel.event.empty() ? "STARTING..." : "DOWN: " + panel.event;
        widgets::textLeft(pos, ImVec2(pos.x + size.x, pos.y + Theme::px(20.0f)), what.c_str(), Theme::px(13.0f), Theme::ink(Theme::labelAlpha));
        return;
    }
    CellUi& ui = *panel.ui;
    Drawer d{ui, *panel.host};
    ImGui::PushID(&ui);
    // under it: the first thing that went wrong with the panel, or a down cell
    const std::string note = !panel.live ? "DOWN" + (panel.event.empty() ? std::string() : ": " + panel.event) : ui.error();
    if (!note.empty()) {
        const float h = Theme::px(16.0f);
        size.y -= h;
        widgets::textLeft(ImVec2(pos.x, pos.y + size.y), ImVec2(pos.x + size.x, pos.y + size.y + h), note.c_str(), Theme::px(11.0f),
                          IM_COL32(226, 58, 40, 255));
    }
    if (rack && ui.hasRack()) {
        d.canvas("rack", pos, ImVec2(pos.x + size.x, pos.y + size.y));
        ImGui::PopID();
        return;
    }
    if (ui.luaPanel()) {
        d.canvas("", pos, ImVec2(pos.x + size.x, pos.y + size.y));
        ImGui::PopID();
        return;
    }
    const auto& pages = ui.pages();
    if (pages.size() > 1) {   // a tab per page
        const float h = Theme::px(30.0f), w = std::min(Theme::px(140.0f), size.x / static_cast<float>(pages.size()));
        for (std::size_t p = 0; p < pages.size(); ++p) {
            ImGui::SetCursorScreenPos(ImVec2(pos.x + static_cast<float>(p) * w, pos.y));
            ImGui::PushID(static_cast<int>(p));
            if (widgets::button("page", pages[p].name.c_str(), ImVec2(w - Theme::px(4.0f), h), static_cast<int>(p) == ui.page()))
                ui.setPage(static_cast<int>(p));
            ImGui::PopID();
        }
        pos.y += h + Theme::px(4.0f);
        size.y -= h + Theme::px(4.0f);
    }
    if (!pages.empty()) {
        const ctrlr::Page& page = pages[static_cast<std::size_t>(std::clamp(ui.page(), 0, static_cast<int>(pages.size()) - 1))];
        if (page.absolute) d.absolute(page, pos, size);
        else d.plain(page, pos, size);
    }
    ImGui::PopID();
}

}  // namespace cellpanel
