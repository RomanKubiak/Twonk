#include "DeviceIcons.hpp"

#include <algorithm>
#include <cmath>

/// @file DeviceIcons.cpp
/// @brief The transport bar's machines, as flat icons. Each is laid out in a box one unit high
///        and @ref icons::aspect wide, then scaled into the box it is given.

namespace icons {

namespace {

constexpr ImU32 rgb(int r, int g, int b) { return IM_COL32(r, g, b, 255); }

// the palette: the Raspberry Pi icon's (a bright green board, gold, slate, a light grey)
constexpr ImU32 board = rgb(76, 175, 80), gold = rgb(255, 193, 7), slate = rgb(55, 71, 79), silver = rgb(176, 190, 197);
constexpr ImU32 white = rgb(245, 245, 245), keyBlack = rgb(38, 38, 42);

/// @brief A unit box on screen: (x, y) in units, y down, one unit is @c s pixels.
struct Pen {
    ImDrawList* dl;
    ImVec2 o;
    float s;
    bool dim;
    ImU32 c(ImU32 colour) const
    {
        if (!dim) return colour;
        const unsigned a = (colour >> IM_COL32_A_SHIFT & 0xffu) * 2u / 5u;
        return (colour & ~IM_COL32_A_MASK) | (a << IM_COL32_A_SHIFT);
    }
    ImVec2 p(float x, float y) const { return ImVec2(o.x + x * s, o.y + y * s); }
    void rect(float x0, float y0, float x1, float y1, ImU32 col, float round = 0.0f) const
    {
        dl->AddRectFilled(p(x0, y0), p(x1, y1), c(col), round * s);
    }
    void dot(float x, float y, float r, ImU32 col) const { dl->AddCircleFilled(p(x, y), std::max(0.5f, r * s), c(col), 16); }
    void line(float x0, float y0, float x1, float y1, float w, ImU32 col) const { dl->AddLine(p(x0, y0), p(x1, y1), c(col), std::max(1.0f, w * s)); }
    void ring(float x, float y, float r, float w, ImU32 col) const { dl->AddCircle(p(x, y), r * s, c(col), 24, std::max(1.0f, w * s)); }
    /// @brief A keyboard: white keys across x0 - x1, the black ones in twos and threes.
    void keys(float x0, float y0, float x1, float y1, int whites) const
    {
        rect(x0, y0, x1, y1, white, 0.02f);
        const float w = (x1 - x0) / static_cast<float>(whites);
        for (int k = 1; k < whites; ++k) line(x0 + w * static_cast<float>(k), y0, x0 + w * static_cast<float>(k), y1, 0.008f, rgb(200, 200, 205));
        for (int k = 0; k < whites - 1; ++k) {
            const int n = k % 7;
            if (n == 2 || n == 6) continue;   // E-F, B-C: no black key between
            const float x = x0 + w * static_cast<float>(k + 1);
            rect(x - w * 0.3f, y0, x + w * 0.3f, y0 + (y1 - y0) * 0.6f, keyBlack, 0.01f);
        }
    }
};

void pi(const Pen& q)
{
    q.rect(0.0f, 0.03f, 1.35f, 0.85f, board, 0.1f);
    q.rect(0.22f, 0.85f, 0.4f, 0.95f, silver, 0.02f);   // the tab under it
    for (const ImVec2 h : {ImVec2(0.12f, 0.16f), ImVec2(1.23f, 0.16f), ImVec2(0.12f, 0.72f), ImVec2(1.23f, 0.72f)}) {
        q.dot(h.x, h.y, 0.075f, gold);
        q.dot(h.x, h.y, 0.035f, slate);
    }
    for (int k = 0; k < 5; ++k) q.dot(0.3f + 0.19f * static_cast<float>(k), 0.16f, 0.045f, gold);
    // the chip, its pins on all four sides
    for (int k = 0; k < 2; ++k) {
        const float x = 0.56f + 0.2f * static_cast<float>(k);
        q.rect(x - 0.025f, 0.28f, x + 0.025f, 0.36f, gold, 0.02f);
        q.rect(x - 0.025f, 0.68f, x + 0.025f, 0.76f, gold, 0.02f);
        const float y = 0.45f + 0.14f * static_cast<float>(k);
        q.rect(0.37f, y - 0.025f, 0.45f, y + 0.025f, gold, 0.02f);
        q.rect(0.91f, y - 0.025f, 0.99f, y + 0.025f, gold, 0.02f);
    }
    q.rect(0.43f, 0.33f, 0.93f, 0.71f, slate, 0.03f);
    q.rect(0.08f, 0.38f, 0.3f, 0.6f, silver, 0.03f);   // the ports
    q.rect(1.02f, 0.38f, 1.28f, 0.47f, silver, 0.03f);
    q.rect(1.02f, 0.52f, 1.28f, 0.6f, silver, 0.03f);
}

void chip(const Pen& q)
{
    for (int k = 0; k < 3; ++k) {
        const float a = 0.3f + 0.2f * static_cast<float>(k);
        q.rect(a - 0.05f, 0.04f, a + 0.05f, 0.22f, gold, 0.03f);
        q.rect(a - 0.05f, 0.78f, a + 0.05f, 0.96f, gold, 0.03f);
        q.rect(0.04f, a - 0.05f, 0.22f, a + 0.05f, gold, 0.03f);
        q.rect(0.78f, a - 0.05f, 0.96f, a + 0.05f, gold, 0.03f);
    }
    q.rect(0.17f, 0.17f, 0.83f, 0.83f, white, 0.08f);   // light: it sits on the coloured blocks
    q.rect(0.32f, 0.32f, 0.68f, 0.68f, slate, 0.04f);
}

void ram(const Pen& q)
{
    q.rect(0.0f, 0.1f, 2.2f, 0.74f, white, 0.06f);   // light: it sits on the coloured blocks
    for (int k = 0; k < 3; ++k) q.rect(0.18f + 0.66f * static_cast<float>(k), 0.22f, 0.66f + 0.66f * static_cast<float>(k), 0.56f, slate, 0.04f);
    for (int k = 0; k < 13; ++k) {
        const float x = 0.12f + 0.155f * static_cast<float>(k);
        if (x > 0.95f && x < 1.13f) continue;   // the notch
        q.rect(x, 0.74f, x + 0.09f, 0.95f, gold, 0.02f);
    }
}

void odyssey(const Pen& q)
{
    const ImU32 orange = rgb(236, 104, 44);
    q.rect(0.0f, 0.0f, 1.33f, 1.0f, rgb(48, 44, 44), 0.06f);
    q.rect(0.05f, 0.05f, 1.28f, 0.58f, rgb(28, 26, 26), 0.03f);
    // the panel: its orange module names in two rows, the sliders under them
    const float row1[] = {0.2f, 0.38f, 0.6f, 0.78f, 0.96f, 1.12f};
    for (float x : row1) q.rect(x, 0.2f, x + 0.12f, 0.27f, orange, 0.01f);
    for (int k = 0; k < 16; ++k) {
        const float x = 0.14f + 0.068f * static_cast<float>(k);
        q.line(x, 0.34f, x, 0.52f, 0.012f, rgb(120, 112, 108));
        q.rect(x - 0.02f, 0.4f + 0.04f * static_cast<float>(k % 3), x + 0.02f, 0.44f + 0.04f * static_cast<float>(k % 3), white, 0.005f);
    }
    q.rect(0.07f, 0.4f, 0.11f, 0.52f, orange, 0.01f);
    q.keys(0.06f, 0.63f, 1.27f, 0.96f, 17);
}

void evolver(const Pen& q)
{
    const ImU32 blue = rgb(36, 74, 168), light = rgb(118, 166, 236), red = rgb(236, 40, 32);
    q.rect(0.0f, 0.0f, 1.7f, 1.0f, blue, 0.08f);
    q.rect(0.0f, 0.0f, 1.7f, 0.13f, rgb(24, 46, 110), 0.08f);
    q.rect(0.0f, 0.88f, 1.7f, 1.0f, rgb(30, 32, 40), 0.06f);   // the wooden-less base
    for (int k = 0; k < 8; ++k) {
        const float x = 0.5f + 0.155f * static_cast<float>(k);
        q.dot(x, 0.27f, 0.055f, rgb(226, 230, 238));
        q.line(x, 0.27f, x, 0.22f, 0.02f, slate);
    }
    for (int r = 0; r < 4; ++r)
        for (int k = 0; k < 2; ++k) {
            const float x = 0.45f + 0.62f * static_cast<float>(k), y = 0.42f + 0.11f * static_cast<float>(r);
            q.rect(x, y, x + 0.56f, y + 0.06f, light, 0.01f);
        }
    q.rect(0.08f, 0.5f, 0.38f, 0.7f, rgb(20, 12, 12), 0.02f);   // the display, its three red digits
    for (int k = 0; k < 3; ++k) q.rect(0.11f + 0.09f * static_cast<float>(k), 0.54f, 0.17f + 0.09f * static_cast<float>(k), 0.66f, red, 0.01f);
    q.rect(0.1f, 0.22f, 0.32f, 0.32f, light, 0.02f);   // the logo
}

void prophet(const Pen& q)
{
    const ImU32 blue = rgb(64, 132, 236);
    q.rect(0.0f, 0.0f, 2.6f, 1.0f, rgb(40, 42, 48), 0.05f);
    q.line(0.08f, 0.13f, 2.52f, 0.13f, 0.025f, blue);
    q.rect(0.5f, 0.2f, 0.72f, 0.28f, rgb(156, 176, 120), 0.01f);   // the display
    for (int k = 0; k < 10; ++k) {
        const float x = 0.9f + 0.09f * static_cast<float>(k);
        q.rect(x, 0.33f, x + 0.06f, 0.39f, blue, 0.01f);   // PROGRAM SELECT
    }
    for (int k = 0; k < 6; ++k) q.rect(1.95f + 0.07f * static_cast<float>(k), 0.2f, 1.99f + 0.07f * static_cast<float>(k), 0.38f, rgb(90, 94, 104), 0.005f);
    q.dot(0.14f, 0.3f, 0.07f, rgb(90, 94, 104));   // the joystick
    q.dot(0.14f, 0.3f, 0.03f, white);
    q.keys(0.28f, 0.48f, 2.52f, 0.95f, 35);
    q.rect(0.06f, 0.56f, 0.2f, 0.92f, rgb(26, 28, 32), 0.03f);   // the wheels' well
}

void xiao(const Pen& q)
{
    q.rect(0.0f, 0.0f, 1.75f, 1.0f, rgb(236, 236, 240), 0.16f);
    q.rect(1.38f, 0.0f, 1.75f, 1.0f, rgb(64, 66, 86), 0.16f);
    q.rect(1.38f, 0.0f, 1.5f, 1.0f, rgb(64, 66, 86), 0.0f);
    const ImU32 tabs[4] = {rgb(140, 200, 60), rgb(84, 184, 236), rgb(250, 202, 44), rgb(150, 72, 192)};
    for (int k = 0; k < 4; ++k) q.rect(0.1f + 0.31f * static_cast<float>(k), 0.1f, 0.37f + 0.31f * static_cast<float>(k), 0.3f, tabs[k], 0.03f);
    for (int r = 0; r < 3; ++r) q.rect(0.1f, 0.4f + 0.13f * static_cast<float>(r), 1.3f, 0.47f + 0.13f * static_cast<float>(r), rgb(186, 188, 198), 0.02f);
    q.rect(0.1f, 0.82f, 0.8f, 0.88f, rgb(206, 208, 216), 0.02f);
    // the note on the dark side
    q.dot(1.52f, 0.66f, 0.07f, white);
    q.line(1.585f, 0.66f, 1.585f, 0.3f, 0.035f, white);
    q.line(1.585f, 0.31f, 1.67f, 0.4f, 0.035f, white);
}

void network(const Pen& q)
{
    const ImU32 line = slate, sea = rgb(104, 204, 246);
    const ImU32 shirts[6] = {rgb(244, 96, 110), rgb(240, 244, 250), rgb(170, 120, 250), rgb(122, 200, 70), rgb(250, 202, 60), rgb(70, 140, 220)};
    ImVec2 at[6];
    for (int k = 0; k < 6; ++k) {
        const float a = -1.5708f + 1.0472f * static_cast<float>(k);
        at[k] = ImVec2(0.5f + 0.36f * std::cos(a), 0.5f + 0.36f * std::sin(a));
    }
    for (int k = 0; k < 6; ++k) q.line(at[k].x, at[k].y, at[(k + 1) % 6].x, at[(k + 1) % 6].y, 0.035f, line);
    q.dot(0.5f, 0.5f, 0.22f, sea);   // the globe, its lines
    q.ring(0.5f, 0.5f, 0.22f, 0.035f, line);
    q.line(0.26f, 0.5f, 0.74f, 0.5f, 0.03f, line);
    q.line(0.5f, 0.26f, 0.5f, 0.74f, 0.03f, line);
    q.line(0.3f, 0.38f, 0.7f, 0.38f, 0.025f, line);
    q.line(0.3f, 0.62f, 0.7f, 0.62f, 0.025f, line);
    for (int k = 0; k < 6; ++k) {   // the players: a light ring, a shirt, a head
        q.dot(at[k].x, at[k].y, 0.15f, line);
        q.dot(at[k].x, at[k].y, 0.12f, sea);
        q.dot(at[k].x, at[k].y + 0.06f, 0.075f, shirts[k]);
        q.dot(at[k].x, at[k].y - 0.035f, 0.045f, rgb(252, 208, 170));
    }
}

void live(const Pen& q)
{
    const ImU32 red = rgb(236, 52, 60);
    q.dot(0.5f, 0.5f, 0.13f, red);
    for (int r = 0; r < 2; ++r) {
        const float rad = 0.25f + 0.14f * static_cast<float>(r);
        for (int side = 0; side < 2; ++side) {
            const float a0 = side == 0 ? 2.5f : -0.64f;
            q.dl->PathArcTo(q.p(0.5f, 0.5f), rad * q.s, a0, a0 + 1.28f, 12);
            q.dl->PathStroke(q.c(red), std::max(1.0f, 0.07f * q.s));
        }
    }
}

}  // namespace

float aspect(Device d)
{
    switch (d) {
    case Device::pi: return 1.35f;
    case Device::ram: return 2.2f;
    case Device::odyssey: return 1.33f;
    case Device::evolver: return 1.7f;
    case Device::prophet: return 2.6f;
    case Device::xiao: return 1.75f;
    case Device::throttle: return 0.6f;
    default: return 1.0f;
    }
}

void bolt(ImDrawList* dl, ImVec2 min, ImVec2 max, ImU32 colour)
{
    const float w = max.x - min.x, h = max.y - min.y;
    const auto p = [&](float x, float y) { return ImVec2(min.x + x * w, min.y + y * h); };
    dl->AddTriangleFilled(p(0.62f, 0.0f), p(0.08f, 0.58f), p(0.52f, 0.58f), colour);
    dl->AddTriangleFilled(p(0.48f, 0.42f), p(0.92f, 0.42f), p(0.38f, 1.0f), colour);
    dl->AddRectFilled(p(0.42f, 0.42f), p(0.58f, 0.58f), colour);
}

void draw(ImDrawList* dl, Device d, ImVec2 min, ImVec2 max, bool dim)
{
    const float a = aspect(d), w = max.x - min.x, h = max.y - min.y;
    const float s = std::min(h, w / a);
    const Pen q{dl, ImVec2(min.x + (w - a * s) * 0.5f, min.y + (h - s) * 0.5f), s, dim};
    switch (d) {
    case Device::pi: pi(q); break;
    case Device::chip: chip(q); break;
    case Device::ram: ram(q); break;
    case Device::odyssey: odyssey(q); break;
    case Device::evolver: evolver(q); break;
    case Device::prophet: prophet(q); break;
    case Device::xiao: xiao(q); break;
    case Device::network: network(q); break;
    case Device::live: live(q); break;
    case Device::throttle: bolt(dl, q.p(0.0f, 0.0f), q.p(a, 1.0f), q.c(gold)); break;
    }
}

}  // namespace icons
