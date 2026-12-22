// NEON SIEGE on the C2 (see game.h): the brain's game logic, drawn here in GLES2 in the strip's neon
// look - glowing lines and rings as layered triangles, the lettering in square pixels split red and
// cyan. The sky behind it is the shader's; the stars are drawn here (the Mali's 16-bit floats make
// a shader's hash noise into stripes).
//
// The screen, top to bottom: the HUD (score, wave, BEST, PAUSE and QUIT), then the sky to the
// ground. On the title (and after a game) the mods are toggles and START begins. Left alone on the
// title for a while, the game plays itself (a demo, silent, for the VJ picture); a touch ends it.

#include "game.h"

#include "ArcadeGame.hpp"
#include "gamefont.h"

#include <GLES2/gl2.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using arcade::Game;

namespace {

struct Colour { float r, g, b, a; };
constexpr Colour rgb(int r, int g, int b) { return {r / 255.0f, g / 255.0f, b / 255.0f, 1.0f}; }
Colour alpha(Colour c, float a) { c.a *= std::clamp(a, 0.0f, 1.0f); return c; }

// the strip's palette (brain/include/Widgets/Glitch.hpp)
constexpr Colour plate = rgb(10, 8, 16), panel = rgb(20, 16, 30);
constexpr Colour pink = rgb(255, 60, 200), cyan = rgb(40, 230, 255), lime = rgb(170, 255, 60);
constexpr Colour purple = rgb(170, 90, 255), amber = rgb(255, 176, 40), white = rgb(240, 240, 255), red = rgb(255, 50, 70);
const Colour sparkColours[5] = {red, pink, cyan, amber, lime};

// a stable 0..1 per pair of numbers
float noise(int a, int b)
{
    std::uint32_t h = static_cast<std::uint32_t>(a) * 374761393u + static_cast<std::uint32_t>(b) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xffffu) / 65535.0f;
}

// ---- drawing: triangles of x, y (pixels, y down) and a colour ------------------------------
GLuint prog;
GLint sizeLoc = -1;
std::vector<float> verts;
float W = 1.0f, H = 1.0f;

void vertex(float x, float y, Colour c)
{
    const float v[6] = {x, y, c.r, c.g, c.b, c.a};
    verts.insert(verts.end(), v, v + 6);
}
void tri(float ax, float ay, float bx, float by, float cx, float cy, Colour c)
{
    vertex(ax, ay, c), vertex(bx, by, c), vertex(cx, cy, c);
}
void quad(float ax, float ay, float bx, float by, float cx, float cy, float dx, float dy, Colour c)
{
    tri(ax, ay, bx, by, cx, cy, c);
    tri(ax, ay, cx, cy, dx, dy, c);
}
void rect(float x0, float y0, float x1, float y1, Colour c) { quad(x0, y0, x1, y0, x1, y1, x0, y1, c); }
void line(float ax, float ay, float bx, float by, Colour c, float w)
{
    float dx = bx - ax, dy = by - ay;
    const float l = std::sqrt(dx * dx + dy * dy);
    if (l < 1e-3f) return;
    dx *= 0.5f * w / l, dy *= 0.5f * w / l;
    quad(ax - dy, ay + dx, bx - dy, by + dx, bx + dy, by - dx, ax + dy, ay - dx, c);
}
void frame(float x0, float y0, float x1, float y1, Colour c, float w)
{
    line(x0, y0, x1, y0, c, w), line(x1, y0, x1, y1, c, w), line(x1, y1, x0, y1, c, w), line(x0, y1, x0, y0, c, w);
}
int segmentsFor(float r) { return std::clamp(static_cast<int>(r * 0.8f), 12, 48); }
void disc(float x, float y, float r, Colour c)
{
    const int n = segmentsFor(r);
    for (int i = 0; i < n; ++i) {
        const float a = 6.2831853f * static_cast<float>(i) / n, b = 6.2831853f * static_cast<float>(i + 1) / n;
        tri(x, y, x + std::cos(a) * r, y + std::sin(a) * r, x + std::cos(b) * r, y + std::sin(b) * r, c);
    }
}
void ellipse(float x, float y, float rx, float ry, Colour c)
{
    const int n = segmentsFor(rx);
    for (int i = 0; i < n; ++i) {
        const float a = 6.2831853f * static_cast<float>(i) / n, b = 6.2831853f * static_cast<float>(i + 1) / n;
        tri(x, y, x + std::cos(a) * rx, y + std::sin(a) * ry, x + std::cos(b) * rx, y + std::sin(b) * ry, c);
    }
}
void ring(float x, float y, float r, Colour c, float w)
{
    const int n = segmentsFor(r);
    const float ri = std::max(0.0f, r - w * 0.5f), ro = r + w * 0.5f;
    for (int i = 0; i < n; ++i) {
        const float a = 6.2831853f * static_cast<float>(i) / n, b = 6.2831853f * static_cast<float>(i + 1) / n;
        quad(x + std::cos(a) * ri, y + std::sin(a) * ri, x + std::cos(a) * ro, y + std::sin(a) * ro,
             x + std::cos(b) * ro, y + std::sin(b) * ro, x + std::cos(b) * ri, y + std::sin(b) * ri, c);
    }
}
// a neon line: a wide faint glow under a sharp one
void neonLine(float ax, float ay, float bx, float by, Colour c, float w)
{
    line(ax, ay, bx, by, alpha(c, 0.18f * c.a), w * 4.0f);
    line(ax, ay, bx, by, alpha(c, 0.4f * c.a), w * 2.0f);
    line(ax, ay, bx, by, c, w);
}
void neonRing(float x, float y, float r, Colour c, float w)
{
    ring(x, y, r, alpha(c, 0.2f), w * 4.0f);
    ring(x, y, r, c, w);
}

// pixel lettering: @p dot pixels a pixel, centred on x (align 0), from x (-1) or up to x (1)
float textWidth(const char* t, float dot) { return std::max(0.0f, (static_cast<float>(std::strlen(t)) * 6.0f - 1.0f) * dot); }
void letters(const char* t, float x, float y, float dot, Colour c)
{
    for (const char* p = t; *p; ++p, x += 6.0f * dot) {
        int ch = static_cast<unsigned char>(*p);
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        if (ch < 32 || ch > 95) continue;
        const unsigned char* g = GAME_FONT[ch - 32];
        for (int r = 0; r < 7; ++r)
            for (int b = 0; b < 5; ++b)
                if (g[r] >> (4 - b) & 1) rect(x + b * dot, y + r * dot, x + (b + 1) * dot, y + (r + 1) * dot, c);
    }
}
void text(const char* t, float x, float y, float dot, Colour c, int align = 0, bool split = true)
{
    dot = std::max(1.0f, std::floor(dot + 0.5f));
    const float w = textWidth(t, dot);
    const float x0 = std::floor(align < 0 ? x : align > 0 ? x - w : x - w * 0.5f), y0 = std::floor(y - 3.5f * dot);
    if (split) {
        const float o = std::max(1.0f, dot * 0.35f);
        letters(t, x0 - o, y0, dot, alpha(red, 0.55f * c.a));
        letters(t, x0 + o, y0, dot, alpha(cyan, 0.55f * c.a));
    }
    letters(t, x0, y0, dot, c);
}

void flush(const float* tri)
{
    if (verts.empty()) return;
    const GLboolean blend = glIsEnabled(GL_BLEND);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(prog);
    glUniform2f(sizeLoc, W, H);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 6 * sizeof(float), verts.data());
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 6 * sizeof(float), verts.data() + 2);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(verts.size() / 6));
    glDisableVertexAttribArray(1);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, tri);   // back to the other passes' triangle
    if (!blend) glDisable(GL_BLEND);
    verts.clear();
}

// ---- the game ---------------------------------------------------------------------------
Game world(0x5eed);
unsigned mods = 0;
bool paused = false;
bool demo = false;          // the game playing itself (the title left alone)
float idle = 0.0f;          // seconds on the title without a touch
float demoAim = 0.0f;       // the demo's next shot
constexpr float demoAfter = 20.0f;
std::vector<game_cue> cues;

// a touch this frame: where (pixels) and whether it is new
struct Tap { float x = 0, y = 0; bool landed = false; } tap;
bool hit(float x0, float y0, float x1, float y1) { return tap.landed && tap.x >= x0 && tap.x < x1 && tap.y >= y0 && tap.y < y1; }

// a button: a lit or dark slab with its name; @return whether it was just touched
bool button(const char* name, float x0, float y0, float x1, float y1, bool lit, Colour c)
{
    rect(x0, y0, x1, y1, lit ? alpha(c, 0.85f) : panel);
    frame(x0, y0, x1, y1, lit ? c : alpha(c, 0.6f), std::max(1.5f, H * 0.003f));
    const float dot = std::max(1.0f, std::min((y1 - y0) * 0.055f, (x1 - x0) * 0.8f / (std::strlen(name) * 6.0f)));
    text(name, (x0 + x1) * 0.5f, (y0 + y1) * 0.5f, dot, lit ? plate : white, 0, false);
    return hit(x0, y0, x1, y1);
}

void drawWorld(float ox, float oy, float k)
{
    const auto X = [&](float x) { return ox + x * k; };
    const auto Y = [&](float y) { return oy + y * k; };
    const float t = world.time(), px = std::max(1.0f, k * 0.35f);

    for (int i = 0; i < 70; ++i) {   // the stars
        const float x = noise(i, 11) * world.width(), y = noise(i, 12) * Game::ground * 0.8f;
        const float tw = 0.25f + 0.35f * (0.5f + 0.5f * std::sin(t * (1.0f + noise(i, 13) * 3.0f) + static_cast<float>(i)));
        rect(X(x), Y(y), X(x) + px, Y(y) + px, alpha(i % 3 ? cyan : purple, tw));
    }
    if (world.flash() > 0.0f) rect(ox, oy, ox + world.width() * k, oy + Game::height * k, alpha(purple, world.flash() * 0.25f));

    for (int i = 0; i < 6; ++i) {   // the ground: a glowing line, a grid running to it
        const float y = Game::ground + 1.2f * static_cast<float>(i * i) * 0.25f + 0.6f;
        if (y < Game::height) line(X(0), Y(y), X(world.width()), Y(y), alpha(purple, 0.35f - 0.05f * i), 1.0f);
    }
    neonLine(X(0), Y(Game::ground), X(world.width()), Y(Game::ground), lime, std::max(1.5f, k * 0.35f));

    for (std::size_t c = 0; c < world.cities().size(); ++c) {   // the cities, or their rubble
        const Game::City& city = world.cities()[c];
        if (!city.alive) {
            for (int b = 0; b < 8; ++b) {
                const float x = city.x - 7.0f + b * 1.8f, h = 0.8f + noise(static_cast<int>(c), b + 40) * 2.2f;
                rect(X(x), Y(Game::ground - h), X(x + 1.5f), Y(Game::ground), alpha(purple, 0.55f));
            }
            continue;
        }
        for (int b = 0; b < 5; ++b) {
            const float x = city.x - 7.5f + b * 3.0f, h = 4.5f + noise(static_cast<int>(c), b) * 7.5f;
            rect(X(x), Y(Game::ground - h), X(x + 2.6f), Y(Game::ground), rgb(16, 22, 44));
            frame(X(x), Y(Game::ground - h), X(x + 2.6f), Y(Game::ground), alpha(cyan, 0.9f), std::max(1.0f, k * 0.15f));
            for (float wy = Game::ground - h + 1.0f; wy < Game::ground - 0.8f; wy += 1.4f)
                for (int col = 0; col < 2; ++col)
                    if (noise(static_cast<int>(wy * 7.0f) + b * 3 + col, static_cast<int>(c) + static_cast<int>(t * 0.5f)) > 0.45f) {
                        const float wx = X(x + 0.5f + col * 1.0f), wyy = Y(wy);
                        rect(wx, wyy, wx + px * 1.6f, wyy + px * 1.2f, alpha(amber, 0.85f));
                    }
        }
    }

    for (const Game::Battery& b : world.batteries()) {   // the batteries: a hill, the launcher, the rounds
        const float lx = X(b.x - 10), t1x = X(b.x - 4), t2x = X(b.x + 4), rx = X(b.x + 10), gy = Y(Game::ground), ty = Y(Game::ground - 5);
        quad(lx, gy, t1x, ty, t2x, ty, rx, gy, rgb(40, 22, 10));
        const Colour c = b.alive ? amber : alpha(amber, 0.3f);
        const float w = std::max(1.0f, k * 0.25f);
        neonLine(lx, gy, t1x, ty, c, w), neonLine(t1x, ty, t2x, ty, c, w), neonLine(t2x, ty, rx, gy, c, w);
        if (b.alive) tri(X(b.x - 1.8f), ty, X(b.x + 1.8f), ty, X(b.x), Y(Game::ground - 8.5f), amber);
        for (int i = 0; i < b.ammo; ++i) {
            const float x = b.x - 7.0f + (i % 10) * 1.5f, y = Game::ground + 2.0f;
            rect(X(x), Y(y), X(x + 0.9f), Y(y + 3.0f), amber);
        }
    }

    for (const Game::Warhead& h : world.warheads()) {   // the warheads and their trails
        const Colour c = h.smart ? purple : pink;
        neonLine(X(h.sx), Y(h.sy), X(h.x), Y(h.y), alpha(c, 0.8f), std::max(1.0f, k * 0.22f));
        disc(X(h.x), Y(h.y), std::max(3.0f, k * 0.9f), alpha(c, 0.4f));
        disc(X(h.x), Y(h.y), std::max(2.0f, k * 0.55f), alpha(white, 0.6f + 0.4f * std::sin(t * 30.0f + h.sx)));
    }
    for (const Game::Bomber& b : world.bombers()) {   // the saucers
        const float cx = X(b.x), cy = Y(b.y);
        ellipse(cx, cy, k * 3.2f, k * 1.0f, rgb(30, 14, 50));
        ellipse(cx, cy, k * 3.2f, k * 1.0f, alpha(purple, 0.5f));
        disc(cx, cy - k * 0.9f, k * 1.1f, alpha(cyan, 0.5f));
        for (int i = 0; i < 4; ++i)
            if ((static_cast<int>(t * 8.0f) + i) % 4 == 0) disc(cx + (i - 1.5f) * k * 1.4f, cy, std::max(1.5f, k * 0.3f), lime);
    }
    for (const Game::Shot& s : world.shots()) {   // the interceptors, their aim a blinking X
        neonLine(X(s.sx), Y(s.sy), X(s.x), Y(s.y), cyan, std::max(1.0f, k * 0.25f));
        if (static_cast<int>(t * 10.0f) % 2 == 0) {
            const float r = 1.2f, w = std::max(1.0f, k * 0.2f);
            line(X(s.tx - r), Y(s.ty - r), X(s.tx + r), Y(s.ty + r), white, w);
            line(X(s.tx - r), Y(s.ty + r), X(s.tx + r), Y(s.ty - r), white, w);
        }
    }
    const int f = static_cast<int>(t * 24.0f);
    for (const Game::Blast& b : world.blasts()) {   // the fire, flashing through the colours
        const float r = b.radius() * k;
        if (r <= 0.5f) continue;
        const Colour c = b.hostile ? (f % 2 ? red : amber) : sparkColours[1 + (f + b.chain) % 4];
        disc(X(b.x), Y(b.y), r, alpha(c, 0.35f));
        disc(X(b.x), Y(b.y), r * 0.6f, alpha(white, 0.25f));
        neonRing(X(b.x), Y(b.y), r, c, std::max(1.5f, k * 0.3f));
    }
    for (const Game::Spark& s : world.sparks())
        rect(X(s.x), Y(s.y), X(s.x) + px * 1.5f, Y(s.y) + px * 1.5f, alpha(sparkColours[s.colour % 5], std::min(1.0f, s.life * 2.0f)));
    for (const Game::Popup& p : world.popups())
        text(p.text.c_str(), X(p.x), Y(p.y), H * 0.004f, alpha(lime, std::min(1.0f, p.life * 2.0f)));

    char t1[64], t2[64];
    if (world.phase() == Game::Phase::bonus) {
        std::snprintf(t1, sizeof t1, "WAVE %d CLEAR", world.wave());
        std::snprintf(t2, sizeof t2, "ROUNDS %d    CITIES %d    X%d", world.bonusAmmo(), world.bonusCities(), world.multiplier());
        text(t1, X(world.width() * 0.5f), Y(34.0f), H * 0.009f, cyan);
        text(t2, X(world.width() * 0.5f), Y(48.0f), H * 0.005f, amber);
    } else if (world.phase() == Game::Phase::playing && world.flash() > 0.0f) {
        std::snprintf(t1, sizeof t1, "WAVE %d", world.wave());
        text(t1, X(world.width() * 0.5f), Y(40.0f), H * 0.011f, alpha(pink, world.flash()));
    }
}

void drawHud(float hudH)
{
    rect(0, 0, W, hudH, alpha(panel, 0.92f));
    line(0, hudH, W, hudH, alpha(pink, 0.7f), 2.0f);
    const float cy = hudH * 0.5f, dot = std::max(1.0f, hudH * 0.09f);
    char t[64];
    std::snprintf(t, sizeof t, "%06ld", world.score());
    text(t, hudH * 0.3f, cy, dot, lime, -1);
    std::snprintf(t, sizeof t, "WAVE %d  X%d", std::max(1, world.wave()), world.multiplier());
    text(t, hudH * 0.3f + textWidth("000000", dot) + hudH * 0.6f, cy, dot * 0.7f, cyan, -1);
    text(demo ? "DEMO - TOUCH TO PLAY" : "NEON SIEGE", W * 0.5f, cy, dot, pink);
    const float bw = hudH * 2.6f;
    std::snprintf(t, sizeof t, "BEST %06ld", world.best());
    text(t, W - 2.0f * bw - hudH * 0.6f, cy, dot * 0.7f, amber, 1);
    if (!demo && (world.phase() == Game::Phase::playing || world.phase() == Game::Phase::bonus)) {
        const float y0 = hudH * 0.12f, y1 = hudH * 0.88f;
        if (button(paused ? "RESUME" : "PAUSE", W - 2.0f * bw - hudH * 0.3f, y0, W - bw - hudH * 0.4f, y1, paused, cyan)) {
            paused = !paused;
            tap.landed = false;
        }
        if (button("QUIT", W - bw - hudH * 0.2f, y0, W - hudH * 0.2f, y1, false, red)) {
            world.quit();
            paused = false;
            tap.landed = false;
        }
    }
}

void drawTitle(float top)
{
    const bool over = world.phase() == Game::Phase::over;
    const float skyH = H - top, mx = W * 0.5f, my = top + skyH * 0.5f;
    const float w = std::min(W * 0.92f, H * 1.6f), h = std::min(skyH * 0.86f, H * 0.62f);
    const float x0 = mx - w * 0.5f, y0 = my - h * 0.5f, x1 = mx + w * 0.5f, y1 = my + h * 0.5f;
    rect(x0, y0, x1, y1, alpha(plate, 0.88f));
    neonLine(x0, y0, x1, y0, over ? red : pink, 2.0f), neonLine(x1, y0, x1, y1, over ? red : pink, 2.0f);
    neonLine(x1, y1, x0, y1, over ? red : pink, 2.0f), neonLine(x0, y1, x0, y0, over ? red : pink, 2.0f);
    const float titleH = h * 0.3f;
    text(over ? "GAME OVER" : "NEON SIEGE", mx, y0 + titleH * 0.55f, std::min(titleH * 0.09f, w / (11.0f * 6.0f)), over ? red : pink);
    char line1[96];
    if (over) std::snprintf(line1, sizeof line1, "SCORE %06ld   WAVE %d   BEST %06ld", world.score(), world.wave(), world.best());
    else std::snprintf(line1, sizeof line1, "TOUCH THE SKY TO FIRE - SAVE THE CITIES");
    text(line1, mx, y0 + titleH + h * 0.04f, std::max(1.0f, std::min(h * 0.012f, w * 0.9f / (std::strlen(line1) * 6.0f))), cyan);
    const float gap = w * 0.012f, rowY = y0 + titleH + h * 0.12f, bh = h * 0.2f;
    const float mw = (w - w * 0.04f - gap * (arcade::modCount - 1)) / arcade::modCount;
    for (int m = 0; m < arcade::modCount; ++m) {
        const unsigned bit = 1u << m;
        const float bx = x0 + w * 0.02f + m * (mw + gap);
        if (button(arcade::modName(m), bx, rowY, bx + mw, rowY + bh, (mods & bit) != 0, pink)) mods ^= bit;
    }
    const float sw = w * 0.32f, sh = h * 0.2f;
    if (button(over ? "AGAIN" : "START", mx - sw * 0.5f, y1 - sh - h * 0.06f, mx + sw * 0.5f, y1 - h * 0.06f, true, lime)) {
        world.start(mods);
        paused = false;
        tap.landed = false;
    }
}

// the demo's aim: the warhead nearest the ground, a little ahead of it
void demoPlay(float dt)
{
    demoAim -= dt;
    if (demoAim > 0.0f || world.warheads().empty()) return;
    const Game::Warhead* low = &world.warheads().front();
    for (const Game::Warhead& h : world.warheads())
        if (h.y > low->y) low = &h;
    const float dx = low->tx - low->x, dy = low->ty - low->y, l = std::max(1e-3f, std::sqrt(dx * dx + dy * dy));
    world.fire(low->x + dx / l * 6.0f, low->y + dy / l * 6.0f);
    demoAim = 0.45f;
}

}  // namespace

extern "C" int game_init(char* error, int size)
{
    static const char* vs =
        "attribute vec2 pos;\nattribute vec4 col;\nuniform vec2 u_size;\nvarying vec4 v_col;\n"
        "void main() { v_col = col; gl_Position = vec4(pos.x / u_size.x * 2.0 - 1.0, 1.0 - pos.y / u_size.y * 2.0, 0.0, 1.0); }\n";
    static const char* fs = "precision mediump float;\nvarying vec4 v_col;\nvoid main() { gl_FragColor = v_col; }\n";
    GLuint s[2] = {glCreateShader(GL_VERTEX_SHADER), glCreateShader(GL_FRAGMENT_SHADER)};
    const char* src[2] = {vs, fs};
    for (int i = 0; i < 2; ++i) {
        glShaderSource(s[i], 1, &src[i], nullptr);
        glCompileShader(s[i]);
        GLint ok = 0;
        glGetShaderiv(s[i], GL_COMPILE_STATUS, &ok);
        if (!ok) {
            glGetShaderInfoLog(s[i], size, nullptr, error);
            return -1;
        }
    }
    prog = glCreateProgram();
    glAttachShader(prog, s[0]);
    glAttachShader(prog, s[1]);
    glBindAttribLocation(prog, 0, "pos");
    glBindAttribLocation(prog, 1, "col");
    glLinkProgram(prog);
    glDeleteShader(s[0]);
    glDeleteShader(s[1]);
    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        glGetProgramInfoLog(prog, size, nullptr, error);
        return -1;
    }
    sizeLoc = glGetUniformLocation(prog, "u_size");
    verts.reserve(60000);
    return 0;
}

extern "C" void game_frame(float dt, int w, int h, float x, float y, int down, int landed, const float* tri)
{
    (void)down;
    if (!prog) return;
    W = static_cast<float>(w), H = static_cast<float>(h);
    dt = std::clamp(dt, 0.0f, 0.1f);
    tap = Tap{x * W, (1.0f - y) * H, landed != 0};

    const float hudH = std::round(H * 0.075f), k = (H - hudH) / Game::height;
    world.setWidth(W / k);

    // the title left alone: the game plays itself; a touch takes it back
    if (demo && tap.landed) {
        world.quit();
        demo = false;
        idle = 0.0f;
        tap.landed = false;
    }
    if (world.phase() == Game::Phase::title || (world.phase() == Game::Phase::over && !demo)) {
        idle = tap.landed ? 0.0f : idle + dt;
        if (idle > demoAfter && !demo) {
            demo = true;
            world.start(0);
        }
    } else {
        idle = 0.0f;
    }
    if (demo && world.phase() == Game::Phase::over) world.start(0);

    if (!paused) world.update(dt);
    if (demo) demoPlay(dt);
    for (const Game::Cue& c : world.takeCues())
        if (!demo) cues.push_back(game_cue{static_cast<int>(c.sound), (c.x * 2.0f - 1.0f) * 0.8f, c.pitch, c.gain});
    if (cues.size() > 256) cues.erase(cues.begin(), cues.end() - 256);

    float ox = 0.0f, oy = hudH;   // the world, jumping when a city goes
    if (world.shake() > 0.0f) {
        const int fr = static_cast<int>(world.time() * 60.0f);
        ox += (noise(fr, 1) - 0.5f) * world.shake() * H * 0.03f;
        oy += (noise(fr, 2) - 0.5f) * world.shake() * H * 0.02f;
    }
    drawWorld(ox, oy, k);
    if (world.shake() > 0.05f)   // torn bands while it shakes
        for (int i = 0; i < 4; ++i) {
            const float by = hudH + noise(static_cast<int>(world.time() * 7.0f), i) * (H - hudH);
            rect(0, by, W, by + H * 0.006f, alpha(pink, world.shake() * 0.6f));
        }
    drawHud(hudH);   // its buttons before the sky takes the touch
    if (!demo && (world.phase() == Game::Phase::title || world.phase() == Game::Phase::over)) drawTitle(hudH);
    if (!demo && !paused && world.phase() == Game::Phase::playing && tap.landed && tap.y > hudH)   // the sky: fire
        world.fire((tap.x - ox) / k, (tap.y - oy) / k);
    flush(tri);
}

extern "C" int game_take_cues(game_cue* out, int max)
{
    const int n = std::min(max, static_cast<int>(cues.size()));
    std::copy(cues.begin(), cues.begin() + n, out);
    cues.erase(cues.begin(), cues.begin() + n);
    return n;
}

extern "C" void game_leave(void)
{
    world.quit();
    paused = demo = false;
    idle = 0.0f;
    cues.clear();
}
