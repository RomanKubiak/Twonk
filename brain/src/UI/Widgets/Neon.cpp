#include "Neon.hpp"

#include "Touch.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>

/// @file Neon.cpp
/// @brief The neon letters, boxes and controls.

namespace widgets {

namespace {
struct Letter { char of; std::array<std::uint8_t, 5> rows; };
constexpr Letter letters[] = {   // neon.lua's
    {'A', {0x0E, 0x11, 0x1F, 0x11, 0x11}}, {'B', {0x1E, 0x11, 0x1E, 0x11, 0x1E}}, {'C', {0x0F, 0x10, 0x10, 0x10, 0x0F}}, {'D', {0x1E, 0x11, 0x11, 0x11, 0x1E}},
    {'E', {0x1F, 0x10, 0x1E, 0x10, 0x1F}}, {'F', {0x1F, 0x10, 0x1E, 0x10, 0x10}}, {'G', {0x0F, 0x10, 0x13, 0x11, 0x0F}}, {'H', {0x11, 0x11, 0x1F, 0x11, 0x11}},
    {'I', {0x0E, 0x04, 0x04, 0x04, 0x0E}}, {'J', {0x07, 0x02, 0x02, 0x12, 0x0C}}, {'K', {0x11, 0x12, 0x1C, 0x12, 0x11}}, {'L', {0x10, 0x10, 0x10, 0x10, 0x1F}},
    {'M', {0x11, 0x1B, 0x15, 0x11, 0x11}}, {'N', {0x11, 0x19, 0x15, 0x13, 0x11}}, {'O', {0x0E, 0x11, 0x11, 0x11, 0x0E}}, {'P', {0x1E, 0x11, 0x1E, 0x10, 0x10}},
    {'Q', {0x0E, 0x11, 0x15, 0x12, 0x0D}}, {'R', {0x1E, 0x11, 0x1E, 0x12, 0x11}}, {'S', {0x0F, 0x10, 0x0E, 0x01, 0x1E}}, {'T', {0x1F, 0x04, 0x04, 0x04, 0x04}},
    {'U', {0x11, 0x11, 0x11, 0x11, 0x0E}}, {'V', {0x11, 0x11, 0x11, 0x0A, 0x04}}, {'W', {0x11, 0x11, 0x15, 0x1B, 0x11}}, {'X', {0x11, 0x0A, 0x04, 0x0A, 0x11}},
    {'Y', {0x11, 0x0A, 0x04, 0x04, 0x04}}, {'Z', {0x1F, 0x02, 0x04, 0x08, 0x1F}}, {'0', {0x0E, 0x13, 0x15, 0x19, 0x0E}}, {'1', {0x04, 0x0C, 0x04, 0x04, 0x0E}},
    {'2', {0x1E, 0x01, 0x0E, 0x10, 0x1F}}, {'3', {0x1E, 0x01, 0x0E, 0x01, 0x1E}}, {'4', {0x11, 0x11, 0x1F, 0x01, 0x01}}, {'5', {0x1F, 0x10, 0x1E, 0x01, 0x1E}},
    {'6', {0x0E, 0x10, 0x1E, 0x11, 0x0E}}, {'7', {0x1F, 0x01, 0x02, 0x04, 0x08}}, {'8', {0x0E, 0x11, 0x0E, 0x11, 0x0E}}, {'9', {0x0E, 0x11, 0x0F, 0x01, 0x0E}},
    {'-', {0x00, 0x00, 0x0E, 0x00, 0x00}}, {'+', {0x00, 0x04, 0x0E, 0x04, 0x00}}, {'/', {0x01, 0x02, 0x04, 0x08, 0x10}}, {'.', {0x00, 0x00, 0x00, 0x00, 0x04}},
    {'%', {0x19, 0x02, 0x04, 0x10, 0x13}}, {'<', {0x02, 0x04, 0x08, 0x04, 0x02}}, {'>', {0x08, 0x04, 0x02, 0x04, 0x08}}, {'#', {0x0A, 0x1F, 0x0A, 0x1F, 0x0A}},
    {':', {0x00, 0x04, 0x00, 0x04, 0x00}}, {'(', {0x04, 0x08, 0x08, 0x08, 0x04}}, {')', {0x04, 0x02, 0x02, 0x02, 0x04}}, {'=', {0x00, 0x0E, 0x00, 0x0E, 0x00}},
    {'\'', {0x04, 0x04, 0x00, 0x00, 0x00}}, {'!', {0x04, 0x04, 0x04, 0x00, 0x04}}, {'*', {0x15, 0x0E, 0x1F, 0x0E, 0x15}}, {'_', {0x00, 0x00, 0x00, 0x00, 0x1F}},
    {'?', {0x0E, 0x11, 0x06, 0x00, 0x04}}, {',', {0x00, 0x00, 0x00, 0x04, 0x08}}, {'|', {0x04, 0x04, 0x04, 0x04, 0x04}}, {'&', {0x0C, 0x12, 0x0C, 0x15, 0x0E}},
    {'^', {0x04, 0x0A, 0x11, 0x00, 0x00}}, {'~', {0x00, 0x08, 0x15, 0x02, 0x00}}};
const std::uint8_t* rowsOf(char c)
{
    static const std::array<const std::uint8_t*, 128> table = [] {
        std::array<const std::uint8_t*, 128> t{};
        for (const Letter& l : letters) t[static_cast<std::size_t>(l.of)] = l.rows.data();
        return t;
    }();
    const int u = std::toupper(static_cast<unsigned char>(c));
    return u < 128 ? table[static_cast<std::size_t>(u)] : nullptr;
}
}  // namespace

ImU32 Neon::tint(ImU32 c, float a)
{
    const auto alpha = static_cast<ImU32>(std::clamp(a, 0.0f, 1.0f) * static_cast<float>(c >> IM_COL32_A_SHIFT & 255u) + 0.5f);
    return (c & ~IM_COL32_A_MASK) | alpha << IM_COL32_A_SHIFT;
}
ImU32 Neon::mix(ImU32 a, ImU32 b, float x)
{
    const ImVec4 u = ImGui::ColorConvertU32ToFloat4(a), v = ImGui::ColorConvertU32ToFloat4(b);
    x = std::clamp(x, 0.0f, 1.0f);
    return ImGui::ColorConvertFloat4ToU32(ImVec4(u.x + (v.x - u.x) * x, u.y + (v.y - u.y) * x, u.z + (v.z - u.z) * x, u.w + (v.w - u.w) * x));
}
float Neon::share(int k)
{
    const double x = std::sin(static_cast<double>(k) * 12.9898) * 43758.5453;
    return static_cast<float>(x - std::floor(x));
}

void Neon::fit(ImVec2 pos, ImVec2 size, float w, float h)
{
    s = std::min(size.x / w, size.y / h);
    wide = 1.0f;
    origin = ImVec2(pos.x + (size.x - w * s) * 0.5f, pos.y + (size.y - h * s) * 0.5f);
    dl = ImGui::GetWindowDrawList();
}

void Neon::frame(float x, float y, float w, float h, ImU32 c, float thick, float glow) const
{
    const ImVec2 a = at(x, y), b = at(x + w, y + h);
    if (glow > 0.0f)
        for (int k = 1; k <= 3; ++k) dl->AddRect(a, b, tint(c, 0.10f), 0.0f, px(thick + glow * static_cast<float>(k) / 1.5f));
    dl->AddRect(a, b, c, 0.0f, std::max(1.0f, px(thick)));
}
void Neon::line(float x1, float y1, float x2, float y2, ImU32 c, float thick, float glow) const
{
    const ImVec2 p[2] = {at(x1, y1), at(x2, y2)};
    path(p, 2, c, thick, glow);
}
void Neon::path(const ImVec2* points, int count, ImU32 c, float thick, float glow, bool closed) const
{
    const ImDrawFlags flags = closed ? ImDrawFlags_Closed : ImDrawFlags_None;
    if (glow > 0.0f)
        for (int k = 1; k <= 3; ++k) dl->AddPolyline(points, count, tint(c, 0.10f), px(thick + glow * static_cast<float>(k) / 1.5f), flags);
    dl->AddPolyline(points, count, c, std::max(1.0f, px(thick)), flags);
}

void Neon::write(const std::string& text, float x, float y, float w, float dot, ImU32 c, int align, float glow) const
{
    if (text.empty()) return;
    const float wide = static_cast<float>(text.size()) * 6.0f - 1.0f, room = across(w);
    float d = std::max(2.0f, std::floor(px(dot) + 0.5f));   // never one: letters five pixels high cannot be read
    if (wide * d > room) d = room / wide;
    if (d >= 2.0f) d = std::floor(d);
    const ImVec2 to = at(x, y);
    const float left = std::floor(to.x + (room - wide * d) * static_cast<float>(align + 1) * 0.5f), top = std::floor(to.y - 2.5f * d);
    if (glow > 0.0f) {
        const float g = px(glow);
        for (int k = 1; k <= 3; ++k) {
            const float o = g * static_cast<float>(k) / 3.0f;
            dl->AddRectFilled(ImVec2(left - o, top - o), ImVec2(left + wide * d + o, top + 5.0f * d + o), tint(c, 0.07f), o + d);
        }
    }
    for (std::size_t i = 0; i < text.size(); ++i) {
        const std::uint8_t* const rows = rowsOf(text[i]);
        if (!rows) continue;
        const float gx = left + static_cast<float>(i) * 6.0f * d;
        for (int r = 0; r < 5; ++r)
            for (int b = 0; b < 5;) {
                if (!(rows[r] >> (4 - b) & 1)) { ++b; continue; }
                int e = b;
                while (e < 5 && rows[r] >> (4 - e) & 1) ++e;
                dl->AddRectFilled(ImVec2(gx + static_cast<float>(b) * d, top + static_cast<float>(r) * d), ImVec2(gx + static_cast<float>(e) * d, top + static_cast<float>(r + 1) * d), c);
                b = e;
            }
    }
}
void Neon::torn(const std::string& text, float x, float y, float w, float dot, ImU32 c, float apart, int align) const
{
    write(text, x - apart, y - 1.0f, w, dot, tint(cyan, 0.7f), align);
    write(text, x + apart, y + 1.0f, w, dot, tint(pink, 0.8f), align);
    write(text, x, y, w, dot, c, align, 8.0f);
}

void Neon::box(float x, float y, float w, float h, ImU32 c, bool lit) const
{
    fill(x, y, w, h, IM_COL32(12, 10, 34, 205));
    if (lit) fill(x, y, w, h, tint(c, 0.30f));
    frame(x, y, w, h, tint(c, lit ? 1.0f : 0.55f), 2.0f, lit ? 8.0f : 0.0f);
}
void Neon::group(const char* title, float x, float y, float w, float h, ImU32 c) const
{
    fill(x, y, w, h, IM_COL32(12, 10, 34, 190));
    fill(x, y, w, 20.0f, tint(c, 0.32f));
    frame(x, y, w, h, tint(c, 0.7f));
    write(title, x + 8.0f, y + 10.5f, w - 16.0f, 2.0f, Neon::mix(c, white, 0.35f), -1);
}

bool Neon::button(const char* id, const std::string& label, float x, float y, float w, float h, ImU32 c, bool lit, float dot, bool can) const
{
    ImGui::SetCursorScreenPos(at(x, y));
    const bool tapped = touch::button(id, ImVec2(std::max(1.0f, across(w)), std::max(1.0f, px(h)))) && can;
    box(x, y, w, h, can ? c : tint(dim, 0.4f), lit || (can && touch::hold().held));
    write(label, x + 5.0f, y + h * 0.5f, w - 10.0f, dot, !can ? tint(dim, 0.5f) : lit ? white : c, 0, lit ? 4.0f : 0.0f);
    return tapped;
}
int Neon::stepper(const char* id, const std::string& word, float x, float y, float w, float h, ImU32 c, float dot) const
{
    ImGui::SetCursorScreenPos(at(x, y));
    const bool tapped = touch::button(id, ImVec2(std::max(1.0f, across(w)), std::max(1.0f, px(h))));
    const touch::Hold on = touch::hold();
    const float mx = under(on.pos).x;
    box(x, y, w, h, c, false);
    const float side = std::min(h, w * 0.2f);
    const bool left = mx < x + std::max(side, w * 0.33f);
    if (on.held) fill(left ? x : x + w - side, y, side, h, tint(c, 0.4f));
    write("<", x, y + h * 0.5f, side, 2.5f, c);
    write(">", x + w - side, y + h * 0.5f, side, 2.5f, c);
    write(word, x + side, y + h * 0.5f, w - 2.0f * side, dot, white);
    return !tapped ? 0 : left ? -1 : 1;
}

bool Neon::turn(const char* id, float x, float y, float r, float& v, float def, float reach, bool& held) const
{
    ImGui::SetCursorScreenPos(at(x - r * 1.25f, y - r * 1.25f));
    ImGui::InvisibleButton(id, ImVec2(px(r * 2.5f), px(r * 2.5f)));
    float dy = 0.0f;
    bool turned = false;
    held = ImGui::IsItemActive();
    if (held) dy = ImGui::GetIO().MouseDelta.y;
    else if (const touch::Finger* f = touch::drag()) dy = f->delta.y;
    if (ImGui::IsItemHovered() && ImGui::GetIO().MouseWheel != 0.0f) dy = -ImGui::GetIO().MouseWheel * px(4.0f);
    if (dy != 0.0f) {
        const float to = std::clamp(v - dy / std::max(1.0f, px(reach)), 0.0f, 1.0f);
        turned = to != v;
        v = to;
    }
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && v != def) v = def, turned = true;
    return turned;
}

bool Neon::knob(const char* id, const char* label, const std::string& text, float x, float y, float r, ImU32 c, float& v, float def, float room) const
{
    if (wide != 1.0f) return round(x).knob(id, label, text, x, y, r, c, v, def, room * wide);
    if (room <= 0.0f) room = r * 3.2f;
    bool held = false;
    const bool turned = turn(id, x, y, r, v, def, 260.0f, held);
    // a ring of dots, lit as far as it is turned
    constexpr int dots = 15;
    for (int k = 0; k < dots; ++k) {
        const float p = static_cast<float>(k) / static_cast<float>(dots - 1), a = 2.356f + 4.712f * p, d = r * 0.085f;
        const float dx = x + std::cos(a) * r * 1.18f, dyy = y + std::sin(a) * r * 1.18f;
        const bool lit = p <= v + 0.01f;
        fill(dx - d, dyy - d, d * 2.0f, d * 2.0f, tint(lit ? c : dim, lit ? 1.0f : 0.25f));
    }
    dl->AddCircleFilled(at(x, y), px(r * 0.9f), IM_COL32(14, 12, 38, 255), 28);
    dl->AddCircleFilled(at(x, y), px(r * 0.9f), tint(c, held ? 0.45f : 0.22f), 28);
    dl->AddCircle(at(x, y), px(r * 0.9f), tint(c, held ? 1.0f : 0.75f), 28, std::max(1.0f, px(2.0f)));
    const float a = 2.356f + 4.712f * v;
    line(x + std::cos(a) * r * 0.25f, y + std::sin(a) * r * 0.25f, x + std::cos(a) * r * 0.78f, y + std::sin(a) * r * 0.78f, white, 4.0f, held ? 5.0f : 0.0f);
    write(label, x - room * 0.5f, y - r * 1.25f - 11.0f, room, 2.0f, tint(c, 0.95f));
    write(text, x - room * 0.5f, y + r * 1.25f + 8.0f, room, 2.0f, held ? white : tint(white, 0.75f), 0, held ? 5.0f : 0.0f);
    return turned;
}

bool Neon::bar(const char* id, const std::string& label, float x, float y, float w, float h, ImU32 c, float& v) const
{
    ImGui::SetCursorScreenPos(at(x, y));
    ImGui::InvisibleButton(id, ImVec2(std::max(1.0f, across(w)), std::max(1.0f, px(h))));
    bool moved = false;
    const touch::Finger* const f = touch::drag();
    if (ImGui::IsItemActive() || f) {
        const float to = std::clamp((under(ImGui::IsItemActive() ? ImGui::GetIO().MousePos : f->pos).x - x) / w, 0.0f, 1.0f);
        moved = to != v;
        v = to;
    }
    fill(x, y, w, h, IM_COL32(12, 10, 34, 205));
    const int parts = std::max(6, static_cast<int>(w / 14.0f));
    const float each = (w - 6.0f) / static_cast<float>(parts);
    for (int k = 0; k < parts; ++k)
        fill(x + 3.0f + static_cast<float>(k) * each, y + 4.0f, each - 2.0f, h - 8.0f, tint(c, (static_cast<float>(k) + 0.5f) / static_cast<float>(parts) <= v ? 0.75f : 0.12f));
    frame(x, y, w, h, tint(c, 0.7f));
    write(label, x + 6.0f, y + h * 0.5f, w - 12.0f, 2.5f, white, 0);
    return moved;
}

void Neon::scanlines(float x, float y, float w, float h, float alpha) const
{
    const ImVec2 a = at(x, y), b = at(x + w, y + h);
    const ImU32 c = IM_COL32(0, 0, 0, static_cast<int>(255.0f * alpha));
    for (float at = a.y; at < b.y; at += 4.0f) dl->AddRectFilled(ImVec2(a.x, at), ImVec2(b.x, std::min(at + 1.0f, b.y)), c);
}

}  // namespace widgets
