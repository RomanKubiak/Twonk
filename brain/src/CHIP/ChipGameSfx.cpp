// The CHIP page's GAME SFX: the strip's game's sound effects, each a voice of arcade::Synth,
// its twelve controls as knobs, a pad to try each, and the sound's pitch and level drawn.

#include "GAME/ArcadeView.hpp"
#include "ChipView.hpp"
#include "AUDIO/Engine.hpp"
#include "CORE/Parameters.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"
#include "UI/Widgets/Glitch.hpp"
#include "UI/Widgets/Knob.hpp"
#include "UI/Widgets/Touch.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

/// @file ChipGameSfx.cpp
/// @brief The CHIP page's GAME SFX (ChipView.hpp).

namespace g = widgets::glitch;

namespace {
const ImU32 soundColours[arcade::soundCount] = {g::cyan, g::amber, g::pink, g::lime, IM_COL32(255, 50, 70, 255), g::purple, g::lime, g::cyan, g::pink};

std::string idOf(int sound, int control)
{
    return std::string("sfx.") + arcade::soundKey(static_cast<arcade::Sound>(sound)) + "." + arcade::controlKey(control);
}
}  // namespace

void ChipView::drawGameSfx(ImVec2 pos, ImVec2 size)
{
    ImDrawList* d = ImGui::GetWindowDrawList();
    const ImVec2 end(pos.x + size.x, pos.y + size.y);
    d->AddRectFilled(pos, end, g::plate, Theme::px(6.0f));
    g::frame(d, pos, end, g::pink, Theme::px(6.0f));
    const Theme::PaletteScope look(g::inkColour(), g::plateColour());
    const float pad = Theme::px(12.0f), gap = Theme::px(8.0f);
    const float x0 = pos.x + pad, x1 = end.x - pad;
    float y = pos.y + pad;
    const auto sound = static_cast<arcade::Sound>(sfxSound);
    arcade::Values v = arcade::defaults(sound);
    for (int c = 0; c < arcade::controlCount; ++c)
        if (const Parameter* p = params.find(idOf(sfxSound, c))) v[static_cast<std::size_t>(c)] = p->value();

    // the title, TEST and RESET
    const float headH = Theme::px(48.0f), bw = Theme::px(120.0f);
    g::text(ImVec2(x0, y), ImVec2(x0 + Theme::px(260.0f), y + headH), "GAME SFX", Theme::px(30.0f), g::pink, 1.5f);
    widgets::textLeft(ImVec2(x0 + Theme::px(270.0f), y), ImVec2(x1 - 2.0f * (bw + gap), y + headH * 0.5f),
                      "NEON SIEGE, the game on the eyes' screen (VJ, shader NEON SIEGE)", Theme::px(14.0f), g::cyan);
    widgets::textLeft(ImVec2(x0 + Theme::px(270.0f), y + headH * 0.5f), ImVec2(x1 - 2.0f * (bw + gap), y + headH),
                      "its sounds on the mixer's GAME strip - the LOOP page records them", Theme::px(12.0f), g::alpha(g::cyan, 0.6f));
    ImGui::SetCursorScreenPos(ImVec2(x1 - 2.0f * bw - gap, y));
    if (widgets::button("sfxreset", "RESET", ImVec2(bw, headH))) {
        for (int c = 0; c < arcade::controlCount; ++c)
            if (Parameter* p = params.find(idOf(sfxSound, c))) p->set(arcade::defaults(sound)[static_cast<std::size_t>(c)]);
        ArcadeView::play(engine.sfx(), params, sound);
    }
    ImGui::SetCursorScreenPos(ImVec2(x1 - bw, y));
    if (widgets::button("sfxtest", "TEST", ImVec2(bw, headH), true)) ArcadeView::play(engine.sfx(), params, sound);
    y += headH + gap;

    // a pad for each sound: a touch picks it and plays it
    const float padH = std::min(Theme::px(70.0f), size.y * 0.14f);
    const float padW = (x1 - x0 - gap * (arcade::soundCount - 1)) / arcade::soundCount;
    for (int s = 0; s < arcade::soundCount; ++s) {
        const ImVec2 a(x0 + static_cast<float>(s) * (padW + gap), y), b(a.x + padW, y + padH);
        ImGui::SetCursorScreenPos(a);
        ImGui::PushID(s);
        ImGui::InvisibleButton("sfxpad", ImVec2(padW, padH));
        if (widgets::touch::hold().began) {
            sfxSound = s;
            ArcadeView::play(engine.sfx(), params, static_cast<arcade::Sound>(s));
        }
        ImGui::PopID();
        const bool on = s == sfxSound;
        const ImU32 c = soundColours[s];
        d->AddRectFilled(a, b, on ? g::alpha(c, 0.85f) : g::panel, Theme::px(4.0f));
        g::frame(d, a, b, g::alpha(c, on ? 1.0f : 0.55f), Theme::px(4.0f));
        widgets::textCentered(a, b, arcade::soundName(static_cast<arcade::Sound>(s)), Theme::px(14.0f), on ? g::plate : c);
    }
    y += padH + gap * 1.5f;

    // the knobs: two rows of six
    const float graphH = std::max(Theme::px(90.0f), (end.y - pad - y) * 0.3f);
    const float knobArea = end.y - pad - graphH - gap - y;
    const float textH = Theme::px(22.0f);
    const float kh = (knobArea - gap) * 0.5f, kw = (x1 - x0 - gap * 5.0f) / 6.0f;
    const float ks = std::min({kh - 2.0f * textH, kw, Theme::px(150.0f)});
    const ImU32 tint = soundColours[sfxSound];
    for (int c = 0; c < arcade::controlCount; ++c) {
        const int row = c / 6, col = c % 6;
        const ImVec2 a(x0 + static_cast<float>(col) * (kw + gap) + (kw - ks) * 0.5f, y + static_cast<float>(row) * (kh + gap) + (kh - ks - 2.0f * textH) * 0.5f + textH);
        Parameter* p = params.find(idOf(sfxSound, c));
        if (!p) continue;
        float value = p->value();
        const std::string text = arcade::text(c, value);
        ImGui::SetCursorScreenPos(a);
        ImGui::PushID(c + 100);
        if (widgets::knob("k", ImVec2(ks, ks), &value, "", "", widgets::KnobStyle::dark, true)) p->set(value);
        if (ImGui::IsItemDeactivatedAfterEdit()) ArcadeView::play(engine.sfx(), params, sound);   // let go: hear it
        ImGui::PopID();
        // its travel lit up to where it is, in the sound's colour, and its value under it
        const ImVec2 centre(a.x + ks * 0.5f, a.y + ks * 0.55f);
        const float r = ks * 0.47f;
        for (int i = 0; i <= 26; ++i) {
            const float an = (-135.0f + 270.0f * static_cast<float>(i) / 26.0f) * 3.14159265f / 180.0f;
            const bool lit = static_cast<float>(i) / 26.0f <= value + 1e-4f;
            const ImVec2 p1(centre.x + std::sin(an) * r, centre.y - std::cos(an) * r), p2(centre.x + std::sin(an) * (r + Theme::px(6.0f)), centre.y - std::cos(an) * (r + Theme::px(6.0f)));
            d->AddLine(p1, p2, lit ? tint : g::alpha(g::purple, 0.3f), Theme::px(3.0f));
        }
        widgets::textCentered(ImVec2(a.x - gap, a.y - textH - Theme::px(2.0f)), ImVec2(a.x + ks + gap, a.y - Theme::px(2.0f)), arcade::controlName(c), Theme::px(14.0f), tint);
        widgets::textCentered(ImVec2(a.x - gap, a.y + ks + Theme::px(2.0f)), ImVec2(a.x + ks + gap, a.y + ks + textH), text.c_str(), Theme::px(15.0f), g::amber);
    }
    y += knobArea + gap;

    // the sound drawn: its pitch (cyan) and its level (pink) over its length
    const ImVec2 ga(x0, y), gb(x1, end.y - pad);
    d->AddRectFilled(ga, gb, g::panel, Theme::px(4.0f));
    g::frame(d, ga, gb, g::alpha(g::purple, 0.7f), Theme::px(4.0f));
    const float attack = arcade::attackSeconds(v[arcade::cAttack]), decay = arcade::decaySeconds(v[arcade::cDecay]);
    const float length = std::max(0.02f, attack + decay), sweepT = arcade::sweepSeconds(v[arcade::cTime]);
    const float repeat = arcade::repeatSeconds(v[arcade::cRepeat]), semis = arcade::sweepSemitones(v[arcade::cSweep]);
    const float f0 = arcade::pitchHz(v[arcade::cPitch]), warble = v[arcade::cWarble];
    const int n = 160;
    ImVec2 prevP, prevE;
    const float lo = std::log2(20.0f), hi = std::log2(20000.0f);
    for (int i = 0; i <= n; ++i) {
        const float t = length * static_cast<float>(i) / n;
        const float local = repeat > 0.0f ? std::fmod(t, repeat) : t;
        const float f = f0 * std::exp2(semis * std::min(1.0f, local / sweepT) / 12.0f) * (1.0f + warble * 0.08f * std::sin(6.2831853f * 9.0f * t));
        const float env = t < attack ? t / attack : std::exp(-6.9f * (t - attack) / decay);
        const float x = ga.x + (gb.x - ga.x) * static_cast<float>(i) / n;
        const ImVec2 pp(x, gb.y - (gb.y - ga.y) * std::clamp((std::log2(std::max(f, 20.0f)) - lo) / (hi - lo), 0.0f, 1.0f));
        const ImVec2 pe(x, gb.y - (gb.y - ga.y) * 0.95f * env);
        if (i > 0) {
            d->AddLine(prevE, pe, g::alpha(g::pink, 0.9f), Theme::px(2.0f));
            d->AddLine(prevP, pp, g::alpha(g::cyan, 0.25f), Theme::px(6.0f));
            d->AddLine(prevP, pp, g::cyan, Theme::px(2.0f));
        }
        prevP = pp, prevE = pe;
    }
    char t[64];
    std::snprintf(t, sizeof t, "%s  %s  %.2f s", arcade::soundName(sound), arcade::waveName(arcade::waveOf(v[arcade::cWave])), static_cast<double>(length));
    widgets::textLeft(ImVec2(ga.x + Theme::px(8.0f), ga.y + Theme::px(4.0f)), ImVec2(gb.x, ga.y + Theme::px(22.0f)), t, Theme::px(13.0f), g::amber);
    widgets::textLeft(ImVec2(gb.x - Theme::px(160.0f), ga.y + Theme::px(4.0f)), ImVec2(gb.x, ga.y + Theme::px(22.0f)), "PITCH", Theme::px(12.0f), g::cyan);
    widgets::textLeft(ImVec2(gb.x - Theme::px(90.0f), ga.y + Theme::px(4.0f)), ImVec2(gb.x, ga.y + Theme::px(22.0f)), "LEVEL", Theme::px(12.0f), g::pink);
    g::scanlines(d, pos, end, 0.4f);
}
