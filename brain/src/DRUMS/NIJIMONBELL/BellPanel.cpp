/// @file BellPanel.cpp
/// @brief The BELL model's panel: Nijimon Bell's editor - the car in the city at night, the
///        unicorn and its rainbow, the preset, five knobs (and our TUNE), the L/R meter - redrawn
///        in the brain's glitch style: its own pictures as 8-bit blocks (tools/nijimon_sprites.py)
///        with a neon edge, a burnout that smokes and a picture that tears as the bell is struck.
#include "DRUMS/DrumSynthView.hpp"

#include "DRUMS/DrumSynth.hpp"
#include "CORE/Parameters.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"
#include "UI/Widgets/Knob.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>

namespace {

using S = DrumSynth;

/// @brief A picture as runs of one colour: y, x, length, colour, four numbers a run.
struct Sprite {
    int w, h;
    const ImU32* colours;
    int colourCount;
    const std::uint16_t* runs;
    int runCount;
};

#include "NijimonSprites.inc"

constexpr ImU32 neonPink = IM_COL32(255, 60, 200, 255);
constexpr ImU32 neonCyan = IM_COL32(40, 230, 255, 255);
constexpr ImU32 neonPurple = IM_COL32(170, 90, 255, 255);
constexpr ImU32 plate = IM_COL32(12, 10, 18, 255);

ImU32 alpha(ImU32 c, float a)
{
    return (c & ~IM_COL32_A_MASK) | (static_cast<ImU32>(std::clamp(a, 0.0f, 1.0f) * 255.0f) << IM_COL32_A_SHIFT);
}

float channel(ImU32 c, int shift) { return static_cast<float>((c >> shift) & 0xFFu); }

ImU32 mix(ImU32 a, ImU32 b, float t)
{
    const auto m = [&](int s) { return static_cast<ImU32>(channel(a, s) + (channel(b, s) - channel(a, s)) * t) << s; };
    return m(0) | m(8) | m(16) | (a & IM_COL32_A_MASK);
}

float luma(ImU32 c) { return (0.299f * channel(c, 0) + 0.587f * channel(c, 8) + 0.114f * channel(c, 16)) / 255.0f; }

/// @brief A cheap hash for the glitch's choices, steady for a given @p a and @p b.
float noise(int a, int b)
{
    std::uint32_t h = static_cast<std::uint32_t>(a) * 374761393u + static_cast<std::uint32_t>(b) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xFFFFu) / 65535.0f;
}

/// @brief How a sprite is drawn: where, how big its blocks, its colours turned neon, torn by @p tear.
struct Look {
    ImVec2 at;
    float block = 2.0f;
    ImU32 (*paint)(ImU32) = nullptr;   ///< its colours to the panel's; null: as they are
    float opacity = 1.0f;
    bool mirrored = false;             ///< upside down, every other row (a reflection on wet tarmac)
    float tear = 0.0f;                 ///< 0..1: rows that jump sideways, and colours that split
    int seed = 0;
};

void drawSprite(ImDrawList* d, const Sprite& s, const Look& look)
{
    const float b = look.block;
    const auto rowShift = [&](int y) {
        if (look.tear <= 0.0f) return 0.0f;
        const int band = y / 3;
        return noise(band, look.seed) < look.tear * 0.45f ? (noise(band, look.seed + 7) - 0.5f) * 14.0f * b * look.tear : 0.0f;
    };
    // the colours split: a red copy one way, a cyan one the other
    if (look.tear > 0.05f && !look.mirrored)
        for (int pass = 0; pass < 2; ++pass) {
            const float dx = (pass == 0 ? -1.0f : 1.0f) * b * (1.0f + 2.0f * look.tear);
            const ImU32 c = alpha(pass == 0 ? IM_COL32(255, 30, 80, 255) : IM_COL32(30, 255, 240, 255), 0.35f * look.tear * look.opacity);
            for (int r = 0; r < s.runCount; ++r) {
                const std::uint16_t* run = s.runs + 4 * r;
                const float x0 = look.at.x + static_cast<float>(run[1]) * b + dx + rowShift(run[0]);
                const float y0 = look.at.y + static_cast<float>(run[0]) * b;
                d->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + static_cast<float>(run[2]) * b, y0 + b), c);
            }
        }
    for (int r = 0; r < s.runCount; ++r) {
        const std::uint16_t* run = s.runs + 4 * r;
        const int y = run[0];
        if (look.mirrored && (y & 1)) continue;   // scanlines
        ImU32 c = s.colours[run[3]];
        if (look.paint) c = look.paint(c);
        c = alpha(c, look.opacity * (look.mirrored ? 0.22f * (1.0f - static_cast<float>(y) / static_cast<float>(s.h)) + 0.04f : 1.0f));
        const float x0 = look.at.x + static_cast<float>(run[1]) * b + rowShift(y);
        const float y0 = look.mirrored ? look.at.y + static_cast<float>(s.h - 1 - y) * b : look.at.y + static_cast<float>(y) * b;
        d->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + static_cast<float>(run[2]) * b, y0 + b), c);
    }
}

/// @brief A sprite's outline, a block outside it all round, in @p colour: its neon.
void drawEdge(ImDrawList* d, const Sprite& s, ImVec2 at, float b, ImU32 colour)
{
    for (int r = 0; r < s.runCount; ++r) {
        const std::uint16_t* run = s.runs + 4 * r;
        const float x0 = at.x + static_cast<float>(run[1]) * b, y0 = at.y + static_cast<float>(run[0]) * b;
        d->AddRectFilled(ImVec2(x0 - b, y0 - b), ImVec2(x0 + (static_cast<float>(run[2]) + 1.0f) * b, y0 + 2.0f * b), colour);
    }
}

// the pictures' colours, turned to the night
ImU32 carPaint(ImU32 c)
{
    const float l = luma(c);
    if (l < 0.12f) return IM_COL32(16, 8, 26, 255);                 // the body: black, with purple in it
    if (channel(c, 0) > channel(c, 16) + 40.0f) return neonPink;     // the tail light
    if (l > 0.6f) return mix(c, neonCyan, 0.55f);                    // rims and chrome
    return mix(c, IM_COL32(60, 40, 110, 255), 0.6f);                 // glass and trim
}

ImU32 cityPaint(ImU32 c)
{
    const float l = luma(c);
    if (l < 0.15f) return IM_COL32(18, 14, 34, 255);                 // the buildings
    if (channel(c, 0) > channel(c, 16) + 60.0f) return mix(c, IM_COL32(255, 170, 40, 255), 0.4f);   // orange and yellow windows
    return mix(c, IM_COL32(150, 230, 255, 255), 0.35f);             // the white ones, a little blue
}

ImU32 unicornPaint(ImU32 c) { return mix(c, IM_COL32(255, 240, 250, 255), 0.25f); }

/// @brief The rainbow out of the unicorn: six bands of blocks down to the ground at @p foot.
void drawRainbow(ImDrawList* d, ImVec2 from, ImVec2 foot, float b, float shimmer)
{
    static constexpr ImU32 bands[] = {IM_COL32(255, 60, 60, 255), IM_COL32(255, 150, 40, 255), IM_COL32(255, 230, 60, 255),
                                      IM_COL32(70, 230, 90, 255), IM_COL32(60, 140, 255, 255), IM_COL32(170, 80, 255, 255)};
    const float rx = from.x - foot.x, ry = foot.y - from.y;
    const int steps = std::max(8, static_cast<int>((rx + ry) / b));
    for (int k = 0; k < 6; ++k)
        for (int i = 0; i <= steps; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(steps) * 1.5707964f;
            const float x = foot.x + rx * (1.0f - std::cos(t)) + static_cast<float>(k) * b;
            const float y = foot.y - ry * std::sin(t) + static_cast<float>(k) * b;
            const float bx = std::floor(x / b) * b, by = std::floor(y / b) * b;
            d->AddRectFilled(ImVec2(bx, by), ImVec2(bx + b, by + b), alpha(bands[k], 0.75f + 0.25f * std::sin(shimmer + static_cast<float>(i) * 0.3f)));
        }
}

/// @brief The screws in a plate's corners: a + in a ring.
void screw(ImDrawList* d, ImVec2 c, float r)
{
    d->AddCircle(c, r, IM_COL32(120, 110, 140, 255), 16, Theme::px(1.5f));
    d->AddLine(ImVec2(c.x - r * 0.55f, c.y), ImVec2(c.x + r * 0.55f, c.y), IM_COL32(150, 140, 170, 255), Theme::px(1.5f));
    d->AddLine(ImVec2(c.x, c.y - r * 0.55f), ImVec2(c.x, c.y + r * 0.55f), IM_COL32(150, 140, 170, 255), Theme::px(1.5f));
}

}  // namespace

void DrumSynthView::drawBellPanel(int index, ImVec2 pos, ImVec2 size)
{
    ImDrawList* d = ImGui::GetWindowDrawList();
    const float gap = Theme::px(8.0f);
    const ImVec2 end(pos.x + size.x, pos.y + size.y);
    const float t = static_cast<float>(ImGui::GetTime());

    // the level, the strike (a jump in it) and the tear it makes
    std::array<float, 2> level{};
    bool clipped = false;
    if (levels) level = levels(index, clipped);
    const float peak = std::max(level[0], level[1]);
    BellState& st = bellStates[index];
    if (peak > st.last + 0.08f && peak > 0.1f) st.struck = t;
    st.last = peak;
    if (clipped) st.clipUntil = t + 1.0f;
    const float since = t - st.struck;
    const float tear = since >= 0.0f && since < 0.18f ? 1.0f - since / 0.18f : 0.0f;
    st.smoke = std::max(st.smoke * 0.985f, tear > 0.0f ? 1.0f : 0.0f);

    // the plate
    d->AddRectFilled(pos, end, plate, Theme::px(12.0f));
    d->AddRect(pos, end, alpha(neonPurple, 0.55f), Theme::px(12.0f), Theme::px(2.0f));
    d->AddRect(ImVec2(pos.x + Theme::px(4.0f), pos.y + Theme::px(4.0f)), ImVec2(end.x - Theme::px(4.0f), end.y - Theme::px(4.0f)),
               alpha(neonPink, 0.18f), Theme::px(9.0f), Theme::px(1.0f));
    const float sr = Theme::px(7.0f), so = Theme::px(16.0f);
    for (const ImVec2 c : {ImVec2(pos.x + so, pos.y + so), ImVec2(end.x - so, pos.y + so), ImVec2(pos.x + so, end.y - so), ImVec2(end.x - so, end.y - so)})
        screw(d, c, sr);

    // the room: the picture beside the controls on a wide panel, above them on a tall one
    const float pad = Theme::px(26.0f);
    const ImVec4 in(pos.x + pad, pos.y + Theme::px(12.0f), end.x - pad, end.y - Theme::px(12.0f));
    const bool beside = size.x > 2.1f * size.y;
    const float knobBlock = std::clamp((in.w - in.y) * 0.36f, Theme::px(96.0f), Theme::px(2.0f * 120.0f));
    const float meterH = Theme::px(44.0f);
    // the preset box, as upstream has it, where there is room: a short panel has its preset just
    // above it (the model bar), and its knobs need the height
    const float presetH = size.y > Theme::px(400.0f) ? Theme::px(40.0f) : 0.0f;
    ImVec4 scene, controls;
    if (beside) {
        const float sw = (in.z - in.x) * (presetH > 0.0f ? 0.48f : 0.42f);
        scene = ImVec4(in.x, in.y, in.x + sw, in.w);
        controls = ImVec4(in.x + sw + gap * 2.0f, in.y, in.z, in.w);
    } else {
        const float ch = presetH + knobBlock + meterH + 3.0f * gap;
        scene = ImVec4(in.x, in.y, in.z, in.w - ch);
        controls = ImVec4(in.x, in.w - ch + gap, in.z, in.w);
    }

    // --- the picture: the city, the car on the wet road, its smoke, the unicorn ---
    d->PushClipRect(ImVec2(scene.x, scene.y), ImVec2(scene.z, scene.w), true);
    {
        const float sw = scene.z - scene.x, sh = scene.w - scene.y;
        const float ground = scene.y + sh * 0.6f;
        // a sky that fades to purple at the horizon, a road under it
        d->AddRectFilledMultiColor(ImVec2(scene.x, scene.y), ImVec2(scene.z, ground), IM_COL32(8, 6, 16, 255), IM_COL32(8, 6, 16, 255),
                                   IM_COL32(48, 16, 64, 255), IM_COL32(48, 16, 64, 255));
        d->AddRectFilled(ImVec2(scene.x, ground), ImVec2(scene.z, scene.w), IM_COL32(10, 8, 16, 255));
        for (int i = 1; i < 6; ++i) {   // the road's lines, closer and closer
            const float y = ground + (scene.w - ground) * std::pow(static_cast<float>(i) / 6.0f, 1.8f);
            d->AddLine(ImVec2(scene.x, y), ImVec2(scene.z, y), alpha(neonPurple, 0.10f), 1.0f);
        }
        // the block size: whole pixels, so the blocks stay crisp
        const float cityB = std::max(1.0f, std::floor(std::min(sw * 0.7f / static_cast<float>(citySprite.w), sh * 0.5f / static_cast<float>(citySprite.h))));
        const float carB = std::max(1.0f, std::floor(std::min(sw * 0.56f / static_cast<float>(carSprite.w), sh * 0.46f / static_cast<float>(carSprite.h))));
        const ImVec2 cityAt(scene.z - static_cast<float>(citySprite.w) * cityB, ground - static_cast<float>(citySprite.h) * cityB);
        Look city{cityAt, cityB, cityPaint, 0.9f, false, tear * 0.5f, static_cast<int>(t * 30.0f)};
        drawSprite(d, citySprite, city);
        city.mirrored = true;
        city.at.y = ground;
        city.tear = 0.0f;
        drawSprite(d, citySprite, city);
        // some windows flicker
        for (int w = 0; w < 6; ++w) {
            const float on = noise(w, static_cast<int>(t * 2.0f));
            if (on < 0.5f) continue;
            const float wx = cityAt.x + noise(w, 3) * static_cast<float>(citySprite.w) * cityB;
            const float wy = cityAt.y + (0.35f + 0.5f * noise(w, 5)) * static_cast<float>(citySprite.h) * cityB;
            d->AddRectFilled(ImVec2(wx, wy), ImVec2(wx + cityB * 2.0f, wy + cityB * 2.0f), alpha(neonPink, 0.8f));
        }

        // the car, the smoke out of its back wheel first
        const ImVec2 carAt(scene.x + sw * 0.06f, ground - static_cast<float>(carSprite.h) * carB + carB * 2.0f);
        const ImVec2 wheel(carAt.x + static_cast<float>(carSprite.w) * carB * 0.24f, carAt.y + static_cast<float>(carSprite.h) * carB * 0.8f);
        const float puff = 0.35f + 0.65f * st.smoke;
        for (int p = 0; p < 26; ++p) {
            const float age = std::fmod(t * 0.6f + noise(p, 1), 1.0f);
            const float px = wheel.x - age * sw * 0.32f - noise(p, 2) * carB * 10.0f;
            const float py = wheel.y - age * sh * 0.22f - noise(p, 4) * carB * 8.0f;
            const float r = carB * (3.0f + 9.0f * age) * puff;
            const float q = std::floor(r / carB) * carB;
            d->AddRectFilled(ImVec2(std::floor(px / carB) * carB - q, std::floor(py / carB) * carB - q),
                             ImVec2(std::floor(px / carB) * carB + q, std::floor(py / carB) * carB + q),
                             alpha(IM_COL32(190, 110, 220, 255), (1.0f - age) * 0.16f * puff));
        }
        drawEdge(d, carSprite, carAt, carB, alpha(neonCyan, 0.18f + 0.5f * tear));
        drawSprite(d, carSprite, Look{carAt, carB, carPaint, 1.0f, false, tear, static_cast<int>(t * 40.0f)});
        drawSprite(d, carSprite, Look{ImVec2(carAt.x, carAt.y + static_cast<float>(carSprite.h) * carB - carB * 4.0f), carB, carPaint, 1.0f, true, 0.0f, 0});
        // a light line along its side, as upstream has
        d->AddLine(ImVec2(carAt.x + static_cast<float>(carSprite.w) * carB * 0.38f, carAt.y + static_cast<float>(carSprite.h) * carB * 0.62f),
                   ImVec2(carAt.x + static_cast<float>(carSprite.w) * carB * 0.7f, carAt.y + static_cast<float>(carSprite.h) * carB * 0.62f),
                   alpha(neonCyan, 0.5f + 0.5f * tear), std::max(1.0f, carB * 0.5f));

        // the unicorn on the road in front, its rainbow behind it
        const float uniB = std::max(1.0f, std::floor(std::min(sw * 0.22f / static_cast<float>(unicornSprite.w), (scene.w - ground) * 0.85f / static_cast<float>(unicornSprite.h))));
        const ImVec2 uniAt(scene.x + sw * 0.56f - static_cast<float>(unicornSprite.w) * uniB * 0.2f,
                           scene.w - static_cast<float>(unicornSprite.h) * uniB - Theme::px(6.0f));
        drawRainbow(d, ImVec2(uniAt.x + static_cast<float>(unicornSprite.w) * uniB * 0.1f, uniAt.y + static_cast<float>(unicornSprite.h) * uniB * 0.25f),
                    ImVec2(uniAt.x - static_cast<float>(unicornSprite.w) * uniB * 0.9f, scene.w), uniB, t * 4.0f);
        drawEdge(d, unicornSprite, uniAt, uniB, alpha(neonPink, 0.15f + 0.4f * tear));
        drawSprite(d, unicornSprite, Look{uniAt, uniB, unicornPaint, 1.0f, false, tear, static_cast<int>(t * 50.0f) + 3});

        // the screen's scanlines, and a torn band across it on a strike
        for (float y = scene.y; y < scene.w; y += Theme::px(3.0f)) d->AddLine(ImVec2(scene.x, y), ImVec2(scene.z, y), IM_COL32(0, 0, 0, 40), 1.0f);
        if (tear > 0.0f) {
            const float y = scene.y + noise(static_cast<int>(t * 60.0f), 9) * sh;
            d->AddRectFilled(ImVec2(scene.x, y), ImVec2(scene.z, y + Theme::px(4.0f) + 10.0f * tear), alpha(neonPink, 0.25f * tear));
        }
    }
    d->PopClipRect();
    d->AddRect(ImVec2(scene.x, scene.y), ImVec2(scene.z, scene.w), alpha(neonPurple, 0.4f), Theme::px(4.0f), Theme::px(1.5f));

    // --- the controls: the preset, the knobs (in one row, or two of three where one would make them
    // small), the meter, as one block in the middle of their room ---
    const float roomH = controls.w - controls.y;
    const float spare = roomH - presetH - meterH - 2.0f * gap;
    const float nameH = Theme::px(17.0f), valueH = Theme::px(17.0f);   // a knob's name above it, its value below
    const float width = controls.z - controls.x;
    // the dial's radius in one row of six, or in two of three; the ticks reach 1.5 times it
    const auto radiusIn = [&](int rows) {
        const float cellW = width / static_cast<float>(6 / rows);
        const float cellH = (spare - static_cast<float>(rows - 1) * gap) / static_cast<float>(rows) - nameH - valueH;
        return std::min(cellW * 0.30f, cellH / 3.0f);
    };
    const int knobRows = radiusIn(2) > radiusIn(1) * 1.15f ? 2 : 1;
    const float radius = std::clamp(radiusIn(knobRows), Theme::px(14.0f), Theme::px(62.0f));
    const float rowH = nameH + 3.0f * radius + valueH;
    const float knobsH = static_cast<float>(knobRows) * rowH + static_cast<float>(knobRows - 1) * gap;
    float y = controls.y + std::max(0.0f, (roomH - presetH - knobsH - meterH - 2.0f * gap) * 0.5f);
    if (presetH > 0.0f) {
        const float w = std::min(Theme::px(420.0f), controls.z - controls.x);
        const ImVec2 a(controls.x + (controls.z - controls.x - w) * 0.5f, y), b(a.x + w, y + presetH);
        ImGui::SetCursorScreenPos(a);
        if (ImGui::InvisibleButton("bellpreset", ImVec2(w, presetH)) && widgets::isTap()) pickerOpen = true;
        const bool held = ImGui::IsItemActive();
        d->AddRectFilled(a, b, held ? IM_COL32(40, 20, 54, 255) : IM_COL32(18, 14, 26, 255), Theme::px(7.0f));
        d->AddRect(a, b, alpha(neonCyan, 0.8f), Theme::px(7.0f), Theme::px(2.0f));
        const int current = pickerCurrent(index);
        widgets::textLeft(ImVec2(a.x + Theme::px(14.0f), a.y), ImVec2(b.x - Theme::px(36.0f), b.y),
                          current >= 0 ? pickerName(index, current).c_str() : "CUSTOM", Theme::px(18.0f), IM_COL32(235, 235, 245, 255));
        const ImVec2 tri(b.x - Theme::px(20.0f), (a.y + b.y) * 0.5f);
        d->AddTriangleFilled(ImVec2(tri.x - Theme::px(6.0f), tri.y - Theme::px(3.0f)), ImVec2(tri.x + Theme::px(6.0f), tri.y - Theme::px(3.0f)),
                             ImVec2(tri.x, tri.y + Theme::px(4.0f)), IM_COL32(235, 235, 245, 255));
        y += presetH + gap;
    }
    {
        // five knobs and TUNE; around each a ring of ticks, cyan to purple, lit up to it
        static constexpr int knobs[] = {S::nbBite, S::nbDecay, S::nbTone, S::nbDrive, S::nbGain, S::nbTune};
        const int perRow = 6 / knobRows;
        const float cell = width / static_cast<float>(perRow);
        for (int i = 0; i < 6; ++i) {
            Parameter& p = sound(index, knobs[i]);
            const float cx = controls.x + cell * (static_cast<float>(i % perRow) + 0.5f);
            const float top = y + static_cast<float>(i / perRow) * (rowH + gap);
            const ImVec2 c(cx, top + nameH + 1.5f * radius);
            float v = p.normalized();
            char text[16];
            if (knobs[i] == S::nbTune) std::snprintf(text, sizeof text, "%+d ST", p.intValue());
            else std::snprintf(text, sizeof text, "%d%%", static_cast<int>(std::lround(p.value() * 100.0f)));
            const ImU32 mark = i == 5 ? neonPink : neonCyan;
            widgets::textCentered(ImVec2(cx - cell * 0.5f, top), ImVec2(cx + cell * 0.5f, top + nameH), S::info(knobs[i]).label, Theme::px(13.0f),
                                  IM_COL32(225, 225, 240, 255));
            ImGui::PushID(i);
            if (widgets::bandKnob("bellknob", c, radius, &v, 0, mark, IM_COL32(214, 214, 224, 255))) p.setNormalized(v);
            ImGui::PopID();
            // the ticks round it, cyan to purple, lit up to it
            const float r0 = radius * 1.22f, r1 = radius * 1.45f;
            for (int tk = 0; tk <= 10; ++tk) {
                const float f = static_cast<float>(tk) / 10.0f;
                const float ang = (0.75f + 1.5f * f) * 3.1415927f;
                const ImU32 col = alpha(mix(neonCyan, neonPurple, f), f <= v + 1e-3f ? 0.95f : 0.22f);
                d->AddLine(ImVec2(c.x + std::cos(ang) * r0, c.y + std::sin(ang) * r0), ImVec2(c.x + std::cos(ang) * r1, c.y + std::sin(ang) * r1), col,
                           Theme::px(2.0f));
            }
            widgets::textCentered(ImVec2(cx - cell * 0.5f, top + nameH + 3.0f * radius), ImVec2(cx + cell * 0.5f, top + rowH), text, Theme::px(13.0f),
                                  alpha(mark, 0.95f));
        }
        y += knobsH + gap;
    }
    {
        // L and R as rows of LEDs, -48 to 0 dB, green, then yellow from -12, red from -3; CLIP
        const ImVec2 a(controls.x, y), b(controls.z, std::min(controls.w, y + meterH));
        d->AddRectFilled(a, b, IM_COL32(6, 6, 10, 255), Theme::px(6.0f));
        d->AddRect(a, b, IM_COL32(110, 110, 130, 200), Theme::px(6.0f), Theme::px(1.5f));
        const float labelW = Theme::px(22.0f), clipW = Theme::px(48.0f);
        const float x0 = a.x + labelW + Theme::px(4.0f), x1 = b.x - clipW - Theme::px(6.0f);
        const int leds = std::clamp(static_cast<int>((x1 - x0) / Theme::px(11.0f)), 12, 48);
        const float ledW = (x1 - x0) / static_cast<float>(leds);
        const float rowH = (b.y - a.y - Theme::px(16.0f)) * 0.5f;
        for (int ch = 0; ch < 2; ++ch) {
            const float ry = a.y + Theme::px(4.0f) + static_cast<float>(ch) * rowH;
            widgets::textLeft(ImVec2(a.x + Theme::px(7.0f), ry), ImVec2(a.x + labelW, ry + rowH), ch == 0 ? "L" : "R", Theme::px(12.0f), IM_COL32(220, 220, 230, 255));
            const float db = level[static_cast<std::size_t>(ch)] > 1e-6f ? 20.0f * std::log10(level[static_cast<std::size_t>(ch)]) : -100.0f;
            for (int l = 0; l < leds; ++l) {
                const float at = -48.0f + 48.0f * (static_cast<float>(l) + 0.5f) / static_cast<float>(leds);
                const ImU32 col = at >= -3.0f ? IM_COL32(255, 50, 60, 255) : at >= -12.0f ? IM_COL32(255, 210, 40, 255) : IM_COL32(40, 230, 70, 255);
                const float lx = x0 + static_cast<float>(l) * ledW;
                d->AddRectFilled(ImVec2(lx + 1.0f, ry + 1.0f), ImVec2(lx + ledW - 1.0f, ry + rowH - 1.0f), alpha(col, at <= db ? 0.95f : 0.12f), 1.0f);
            }
        }
        for (const int mark : {-48, -36, -24, -12, -6, -3, 0}) {
            char text[8];
            std::snprintf(text, sizeof text, "%d", mark);
            const float mx = x0 + (x1 - x0) * (static_cast<float>(mark) + 48.0f) / 48.0f;
            widgets::textCentered(ImVec2(mx - Theme::px(16.0f), b.y - Theme::px(13.0f)), ImVec2(mx + Theme::px(16.0f), b.y - Theme::px(1.0f)), text,
                                  Theme::px(10.5f), IM_COL32(150, 150, 165, 255));
        }
        const bool clip = t < st.clipUntil;
        const ImVec2 ca(b.x - clipW - Theme::px(2.0f), a.y + Theme::px(6.0f)), cb(b.x - Theme::px(6.0f), b.y - Theme::px(6.0f));
        d->AddRectFilled(ca, cb, clip ? IM_COL32(255, 40, 60, 255) : IM_COL32(50, 12, 18, 255), Theme::px(3.0f));
        widgets::textCentered(ca, cb, "CLIP", Theme::px(11.0f), clip ? IM_COL32(255, 255, 255, 255) : IM_COL32(150, 50, 60, 255));
    }
}
