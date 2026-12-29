#include "ArcadeView.hpp"

#include "CORE/Parameters.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"
#include "UI/Widgets/Glitch.hpp"
#include "UI/Widgets/Touch.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

/// @file ArcadeView.cpp
/// @brief NEON SIEGE drawn and played (ArcadeView.hpp).

namespace g = widgets::glitch;
using arcade::Game;

namespace {

constexpr ImU32 white = IM_COL32(240, 240, 255, 255);
constexpr ImU32 red = IM_COL32(255, 50, 70, 255);
const ImU32 sparkColours[5] = {red, g::pink, g::cyan, g::amber, g::lime};

/// @brief A neon line: a wide faint glow under a sharp one.
void neonLine(ImDrawList* d, ImVec2 a, ImVec2 b, ImU32 c, float w)
{
    d->AddLine(a, b, g::alpha(c, 0.18f), w * 4.0f);
    d->AddLine(a, b, g::alpha(c, 0.4f), w * 2.0f);
    d->AddLine(a, b, c, w);
}

void neonCircle(ImDrawList* d, ImVec2 c, float r, ImU32 col, float w)
{
    d->AddCircle(c, r, g::alpha(col, 0.2f), 0, w * 4.0f);
    d->AddCircle(c, r, col, 0, w);
}

void label(ImDrawList* d, ImVec2 at, const char* t, float size, ImU32 c, float align = 0.0f)
{
    ImFont* f = ImGui::GetFont();
    const ImVec2 s = f->CalcTextSizeA(size, 1e9f, 0.0f, t);
    const ImVec2 p(at.x - s.x * align, at.y - s.y * 0.5f);
    d->AddText(f, size, ImVec2(p.x - 1.5f, p.y), g::alpha(red, 0.55f), t);
    d->AddText(f, size, ImVec2(p.x + 1.5f, p.y), g::alpha(g::cyan, 0.55f), t);
    d->AddText(f, size, p, c, t);
}

}  // namespace

void ArcadeView::play(arcade::Synth& synth, Parameters& params, arcade::Sound s, float pan, float pitch, float gain)
{
    arcade::Hit h;
    h.sound = s;
    h.values = arcade::defaults(s);
    const std::string prefix = std::string("sfx.") + arcade::soundKey(s) + ".";
    for (int c = 0; c < arcade::controlCount; ++c)
        if (const Parameter* p = params.find(prefix + arcade::controlKey(c))) h.values[static_cast<std::size_t>(c)] = p->value();
    h.pan = pan;
    h.pitch = pitch;
    h.gain = gain;
    synth.play(h);
}

void ArcadeView::draw(ImVec2 pos, ImVec2 size)
{
    // the game's strip shows on the mixer once the game has been opened
    if (Parameter* on = params.find("game.1.on"); on && !on->boolValue()) on->set(1.0f);
    ImDrawList* d = ImGui::GetWindowDrawList();
    const ImVec2 end(pos.x + size.x, pos.y + size.y);
    d->AddRectFilled(pos, end, g::plate);
    const Theme::PaletteScope look(g::inkColour(), g::plateColour());

    // the clock: a page not shown for a while (or a slow frame) does not jump the world on
    const auto now = std::chrono::steady_clock::now();
    float dt = std::chrono::duration<float>(now - last).count();
    last = now;
    if (dt > 0.25f || dt < 0.0f) dt = 0.0f;

    const float hudH = Theme::px(40.0f);
    const ImVec2 sky(pos.x, pos.y + hudH);
    const ImVec2 skySize(size.x, size.y - hudH);
    const float k = skySize.y / Game::height;   // pixels a unit
    world.setWidth(skySize.x / k);
    if (static bool demo = std::getenv("TWONK_GAME_DEMO") != nullptr; demo) {   // a screenshot: a game in its third wave, mid-fight
        demo = false;
        world.start(arcade::bigBlast);
        for (int w = 0; w < 2; ++w) {   // two waves, played by aiming at whatever falls
            for (int i = 0; i < 4000 && world.phase() != Game::Phase::title; ++i) {
                world.update(1.0f / 30.0f);
                if (i % 15 == 0 && !world.warheads().empty()) world.fire(world.warheads().front().x, world.warheads().front().y + 6.0f);
                if (world.phase() == Game::Phase::bonus) break;
            }
            for (int i = 0; i < 400 && world.phase() == Game::Phase::bonus; ++i) world.update(1.0f / 30.0f);
        }
        for (int i = 0; i < 240; ++i) {
            world.update(1.0f / 30.0f);
            if (i % 20 == 0 && !world.warheads().empty()) world.fire(world.warheads().back().x, world.warheads().back().y + 8.0f);
        }
        world.takeCues();
    }
    if (!paused) world.update(dt);

    // the touches: every finger landing on the sky fires
    if (world.phase() == Game::Phase::playing && !paused) {
        ImGui::SetCursorScreenPos(sky);
        ImGui::InvisibleButton("sky", skySize);
        const auto toWorld = [&](ImVec2 p) { return ImVec2((p.x - sky.x) / k, (p.y - sky.y) / k); };
        if (ImGui::IsItemActivated()) {
            const ImVec2 at = toWorld(ImGui::GetIO().MousePos);
            world.fire(at.x, at.y);
        }
        for (const widgets::touch::Finger* f : widgets::touch::dragAll())
            if (f->fresh) {
                const ImVec2 at = toWorld(f->pos);
                world.fire(at.x, at.y);
            }
    }
    for (const Game::Cue& c : world.takeCues()) play(synth, params, c.sound, (c.x * 2.0f - 1.0f) * 0.8f, c.pitch, c.gain);

    // the world, jumping when a city goes
    ImVec2 o = sky;
    if (world.shake() > 0.0f) {
        const int f = static_cast<int>(world.time() * 60.0f);
        o.x += (g::noise(f, 1) - 0.5f) * world.shake() * Theme::px(16.0f);
        o.y += (g::noise(f, 2) - 0.5f) * world.shake() * Theme::px(10.0f);
    }
    d->PushClipRect(pos, end, true);
    drawWorld(d, o, k, skySize);
    g::scanlines(d, pos, end, 0.6f);
    if (world.shake() > 0.05f) g::tears(d, sky, end, world.shake(), g::pink, static_cast<int>(world.time() * 7.0f));
    d->PopClipRect();
    drawHud(d, pos, ImVec2(size.x, hudH));
    if (world.phase() == Game::Phase::title || world.phase() == Game::Phase::over) drawTitle(d, sky, skySize);
}

void ArcadeView::drawWorld(ImDrawList* d, ImVec2 o, float k, ImVec2 size)
{
    const auto at = [&](float x, float y) { return ImVec2(o.x + x * k, o.y + y * k); };
    const float t = world.time(), px = std::max(1.0f, k * 0.35f);

    // the stars, and a wave's flash
    for (int i = 0; i < 70; ++i) {
        const float x = g::noise(i, 11) * world.width(), y = g::noise(i, 12) * Game::ground * 0.8f;
        const float tw = 0.25f + 0.35f * (0.5f + 0.5f * std::sin(t * (1.0f + g::noise(i, 13) * 3.0f) + static_cast<float>(i)));
        d->AddRectFilled(at(x, y), ImVec2(at(x, y).x + px, at(x, y).y + px), g::alpha(i % 3 ? g::cyan : g::purple, tw));
    }
    if (world.flash() > 0.0f) d->AddRectFilled(o, ImVec2(o.x + size.x, o.y + size.y), g::alpha(g::purple, world.flash() * 0.25f));

    // the ground: a glowing line, a grid running to it
    for (int i = 0; i < 6; ++i) {
        const float y = Game::ground + 1.2f * static_cast<float>(i * i) * 0.25f + 0.6f;
        if (y < Game::height) d->AddLine(at(0, y), at(world.width(), y), g::alpha(g::purple, 0.35f - 0.05f * static_cast<float>(i)), 1.0f);
    }
    neonLine(d, at(0, Game::ground), at(world.width(), Game::ground), g::lime, std::max(1.5f, k * 0.35f));

    // the cities: blocks of towers, their windows lit; rubble where one went
    for (std::size_t c = 0; c < world.cities().size(); ++c) {
        const Game::City& city = world.cities()[c];
        if (!city.alive) {
            for (int b = 0; b < 8; ++b) {
                const float x = city.x - 7.0f + static_cast<float>(b) * 1.8f, h = 0.8f + g::noise(static_cast<int>(c), b + 40) * 2.2f;
                d->AddRectFilled(at(x, Game::ground - h), at(x + 1.5f, Game::ground), g::alpha(g::purple, 0.55f));
            }
            continue;
        }
        for (int b = 0; b < 5; ++b) {
            const float x = city.x - 7.5f + static_cast<float>(b) * 3.0f;
            const float h = 4.5f + g::noise(static_cast<int>(c), b) * 7.5f;
            const ImVec2 a = at(x, Game::ground - h), z = at(x + 2.6f, Game::ground);
            d->AddRectFilled(a, z, IM_COL32(16, 22, 44, 255));
            d->AddRect(a, z, g::alpha(g::cyan, 0.9f), 0.0f, std::max(1.0f, k * 0.15f));
            for (float wy = Game::ground - h + 1.0f; wy < Game::ground - 0.8f; wy += 1.4f)
                for (int col = 0; col < 2; ++col)
                    if (g::noise(static_cast<int>(wy * 7.0f) + b * 3 + col, static_cast<int>(c) + static_cast<int>(t * 0.5f)) > 0.45f) {
                        const ImVec2 wpos = at(x + 0.5f + static_cast<float>(col) * 1.0f, wy);
                        d->AddRectFilled(wpos, ImVec2(wpos.x + px * 1.6f, wpos.y + px * 1.2f), g::alpha(g::amber, 0.85f));
                    }
        }
    }

    // the batteries: a hill, the launcher, the rounds left as pips under it
    for (const Game::Battery& b : world.batteries()) {
        const ImVec2 l = at(b.x - 10.0f, Game::ground), top1 = at(b.x - 4.0f, Game::ground - 5.0f), top2 = at(b.x + 4.0f, Game::ground - 5.0f), r = at(b.x + 10.0f, Game::ground);
        d->AddQuadFilled(l, top1, top2, r, IM_COL32(40, 22, 10, 255));
        const ImU32 c = b.alive ? g::amber : g::alpha(g::amber, 0.3f);
        neonLine(d, l, top1, c, std::max(1.0f, k * 0.25f));
        neonLine(d, top1, top2, c, std::max(1.0f, k * 0.25f));
        neonLine(d, top2, r, c, std::max(1.0f, k * 0.25f));
        if (b.alive) d->AddTriangleFilled(at(b.x - 1.8f, Game::ground - 5.0f), at(b.x + 1.8f, Game::ground - 5.0f), at(b.x, Game::ground - 8.5f), g::amber);
        for (int i = 0; i < b.ammo; ++i) {   // the rounds left
            const float x = b.x - 7.0f + static_cast<float>(i % 10) * 1.5f, y = Game::ground + 2.0f;
            d->AddRectFilled(at(x, y), at(x + 0.9f, y + 3.0f), g::amber);
        }
    }

    // the warheads: trails down from where they began; a swerving one purple
    for (const Game::Warhead& h : world.warheads()) {
        const ImU32 c = h.smart ? g::purple : g::pink;
        neonLine(d, at(h.sx, h.sy), at(h.x, h.y), g::alpha(c, 0.8f), std::max(1.0f, k * 0.22f));
        const float blink = 0.6f + 0.4f * std::sin(t * 30.0f + h.sx);
        d->AddCircleFilled(at(h.x, h.y), std::max(3.0f, k * 0.9f), g::alpha(c, 0.4f));
        d->AddCircleFilled(at(h.x, h.y), std::max(2.0f, k * 0.55f), g::alpha(white, blink));
    }
    // the bombers: a saucer, its lights running
    for (const Game::Bomber& b : world.bombers()) {
        const ImVec2 c = at(b.x, b.y);
        d->AddEllipseFilled(c, ImVec2(k * 3.2f, k * 1.0f), IM_COL32(30, 14, 50, 255));
        d->AddEllipse(c, ImVec2(k * 3.2f, k * 1.0f), g::purple, 0.0f, 0, std::max(1.5f, k * 0.25f));
        d->AddCircleFilled(ImVec2(c.x, c.y - k * 0.9f), k * 1.1f, g::alpha(g::cyan, 0.5f));
        for (int i = 0; i < 4; ++i)
            if ((static_cast<int>(t * 8.0f) + i) % 4 == 0) d->AddCircleFilled(ImVec2(c.x + (static_cast<float>(i) - 1.5f) * k * 1.4f, c.y), std::max(1.5f, k * 0.3f), g::lime);
    }
    // the interceptors: a cyan trail, their aim a blinking X
    for (const Game::Shot& s : world.shots()) {
        neonLine(d, at(s.sx, s.sy), at(s.x, s.y), g::cyan, std::max(1.0f, k * 0.25f));
        if (static_cast<int>(t * 10.0f) % 2 == 0) {
            const float r = 1.2f;
            d->AddLine(at(s.tx - r, s.ty - r), at(s.tx + r, s.ty + r), white, std::max(1.0f, k * 0.2f));
            d->AddLine(at(s.tx - r, s.ty + r), at(s.tx + r, s.ty - r), white, std::max(1.0f, k * 0.2f));
        }
    }
    // the fire: flashing through the colours, a chain's a different one
    const int f = static_cast<int>(t * 24.0f);
    for (const Game::Blast& b : world.blasts()) {
        const float r = b.radius() * k;
        if (r <= 0.5f) continue;
        const ImU32 c = b.hostile ? (f % 2 ? red : g::amber) : sparkColours[1 + (f + b.chain) % 4];
        d->AddCircleFilled(at(b.x, b.y), r, g::alpha(c, 0.35f), 32);
        d->AddCircleFilled(at(b.x, b.y), r * 0.6f, g::alpha(white, 0.25f), 24);
        neonCircle(d, at(b.x, b.y), r, c, std::max(1.5f, k * 0.3f));
    }
    for (const Game::Spark& s : world.sparks()) {
        const ImVec2 p = at(s.x, s.y);
        d->AddRectFilled(p, ImVec2(p.x + px * 1.5f, p.y + px * 1.5f), g::alpha(sparkColours[s.colour % 5], std::min(1.0f, s.life * 2.0f)));
    }
    for (const Game::Popup& p : world.popups())
        label(d, at(p.x, p.y), p.text.c_str(), Theme::px(16.0f), g::alpha(g::lime, std::min(1.0f, p.life * 2.0f)), 0.5f);

    // between waves: the bonus being counted
    if (world.phase() == Game::Phase::bonus) {
        char t1[48], t2[48];
        std::snprintf(t1, sizeof t1, "WAVE %d CLEAR", world.wave());
        std::snprintf(t2, sizeof t2, "ROUNDS %d    CITIES %d    x%d", world.bonusAmmo(), world.bonusCities(), world.multiplier());
        label(d, at(world.width() * 0.5f, 34.0f), t1, Theme::px(34.0f), g::cyan, 0.5f);
        label(d, at(world.width() * 0.5f, 48.0f), t2, Theme::px(20.0f), g::amber, 0.5f);
    } else if (world.phase() == Game::Phase::playing && world.flash() > 0.0f) {
        char t1[32];
        std::snprintf(t1, sizeof t1, "WAVE %d", world.wave());
        label(d, at(world.width() * 0.5f, 40.0f), t1, Theme::px(40.0f), g::alpha(g::pink, world.flash()), 0.5f);
    }
}

void ArcadeView::drawHud(ImDrawList* d, ImVec2 pos, ImVec2 size)
{
    d->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y), g::panel);
    d->AddLine(ImVec2(pos.x, pos.y + size.y), ImVec2(pos.x + size.x, pos.y + size.y), g::alpha(g::pink, 0.7f), 2.0f);
    const float cy = pos.y + size.y * 0.5f, fs = Theme::px(22.0f);
    char t[64];
    std::snprintf(t, sizeof t, "%06ld", world.score());
    label(d, ImVec2(pos.x + Theme::px(12.0f), cy), t, fs, g::lime);
    std::snprintf(t, sizeof t, "WAVE %d  x%d", std::max(1, world.wave()), world.multiplier());
    label(d, ImVec2(pos.x + Theme::px(150.0f), cy), t, Theme::px(16.0f), g::cyan);
    label(d, ImVec2(pos.x + size.x * 0.5f, cy), "NEON SIEGE", fs, g::pink, 0.5f);
    std::snprintf(t, sizeof t, "BEST %06ld", world.best());
    const float bw = Theme::px(96.0f), bh = size.y - Theme::px(8.0f);
    label(d, ImVec2(pos.x + size.x - 2.0f * bw - Theme::px(24.0f), cy), t, Theme::px(16.0f), g::amber, 1.0f);
    // its buttons: PAUSE (RESUME) and QUIT, in a game
    if (world.phase() == Game::Phase::playing || world.phase() == Game::Phase::bonus) {
        ImGui::SetCursorScreenPos(ImVec2(pos.x + size.x - 2.0f * bw - Theme::px(8.0f), pos.y + Theme::px(4.0f)));
        if (widgets::button("pause", paused ? "RESUME" : "PAUSE", ImVec2(bw, bh), paused)) paused = !paused;
        ImGui::SetCursorScreenPos(ImVec2(pos.x + size.x - bw - Theme::px(4.0f), pos.y + Theme::px(4.0f)));
        if (widgets::button("quit", "QUIT", ImVec2(bw, bh))) {
            world.quit();
            paused = false;
            synth.silence();
        }
    }
}

void ArcadeView::drawTitle(ImDrawList* d, ImVec2 pos, ImVec2 size)
{
    const bool over = world.phase() == Game::Phase::over;
    const ImVec2 mid(pos.x + size.x * 0.5f, pos.y + size.y * 0.5f);
    const float w = std::min(size.x - Theme::px(20.0f), Theme::px(900.0f)), h = std::min(size.y - Theme::px(16.0f), Theme::px(300.0f));
    const ImVec2 a(mid.x - w * 0.5f, mid.y - h * 0.5f), b(mid.x + w * 0.5f, mid.y + h * 0.5f);
    d->AddRectFilled(a, b, g::alpha(g::plate, 0.88f), Theme::px(6.0f));
    g::frame(d, a, b, over ? red : g::pink, Theme::px(6.0f));
    const float titleH = h * 0.32f;
    g::text(a, ImVec2(b.x, a.y + titleH), over ? "GAME OVER" : "NEON SIEGE", std::min(titleH * 0.75f, Theme::px(56.0f)), over ? red : g::pink, 2.0f);
    char line[96];
    if (over) std::snprintf(line, sizeof line, "SCORE %06ld   WAVE %d   BEST %06ld", world.score(), world.wave(), world.best());
    else std::snprintf(line, sizeof line, "TOUCH THE SKY TO FIRE  -  SAVE THE CITIES");
    label(d, ImVec2(mid.x, a.y + titleH + Theme::px(10.0f)), line, Theme::px(16.0f), g::cyan, 0.5f);
    // the mods, each a toggle
    const float gap = Theme::px(6.0f), rowY = a.y + titleH + Theme::px(30.0f), bh = std::min(Theme::px(52.0f), h * 0.2f);
    const float mw = (w - Theme::px(20.0f) - gap * (arcade::modCount - 1)) / arcade::modCount;
    for (int m = 0; m < arcade::modCount; ++m) {
        const unsigned bit = 1u << m;
        ImGui::SetCursorScreenPos(ImVec2(a.x + Theme::px(10.0f) + static_cast<float>(m) * (mw + gap), rowY));
        ImGui::PushID(m);
        if (widgets::button("mod", arcade::modName(m), ImVec2(mw, bh), (mods & bit) != 0)) mods ^= bit;
        ImGui::PopID();
    }
    const float startW = std::min(Theme::px(260.0f), w * 0.4f), startH = std::min(Theme::px(60.0f), b.y - rowY - bh - Theme::px(16.0f));
    ImGui::SetCursorScreenPos(ImVec2(mid.x - startW * 0.5f, b.y - startH - Theme::px(8.0f)));
    if (startH > Theme::px(20.0f) && widgets::button("start", over ? "AGAIN" : "START", ImVec2(startW, startH), true)) {
        world.start(mods);
        paused = false;
    }
}
