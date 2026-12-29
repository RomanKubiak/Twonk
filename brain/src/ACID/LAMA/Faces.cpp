#include "Faces.hpp"

#include "Lama.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

/// @file Faces.cpp
/// @brief Six faces (Faces.hpp): a head, eyes and a mouth in common, each with hair, clothes and manners of its own.

namespace {
using N = widgets::Neon;
constexpr float pi = 3.14159265f, tau = 6.28318531f;

struct Look {
    ImU32 skin, shade, left, right, lips, iris;
    float wide, chin;    ///< half the head's width; how much narrower it is at the chin
    float mouth;         ///< how large it opens
};
const Look looks[6] = {
    {IM_COL32(92, 40, 104, 255), IM_COL32(62, 22, 80, 255), N::cyan, N::pink, N::pink, IM_COL32(20, 150, 150, 255), 112, 34, 1.00f},        // soprano
    {IM_COL32(74, 30, 46, 255), IM_COL32(48, 16, 36, 255), N::yellow, N::orange, N::orange, IM_COL32(150, 90, 20, 255), 116, 30, 1.00f},     // alto
    {IM_COL32(44, 40, 104, 255), IM_COL32(26, 24, 74, 255), N::cyan, N::violet, N::red, IM_COL32(30, 110, 200, 255), 114, 28, 1.05f},        // tenor
    {IM_COL32(40, 52, 78, 255), IM_COL32(24, 32, 54, 255), N::blue, N::cyan, N::red, IM_COL32(40, 120, 90, 255), 134, 14, 0.95f},            // bass
    {IM_COL32(176, 184, 200, 255), IM_COL32(92, 96, 120, 255), N::white, N::red, N::red, IM_COL32(190, 20, 30, 255), 116, 30, 1.20f},        // growler
    {IM_COL32(28, 78, 58, 255), IM_COL32(16, 48, 42, 255), N::green, N::yellow, N::red, IM_COL32(210, 200, 30, 255), 114, 36, 1.45f},        // screamer
};

class Drawing {
public:
    Drawing(const widgets::Neon& ui, const lama::Moment& m, float cx, float top, float s)
        : ui(ui), dl(ui.dl), m(m), look(looks[std::clamp(m.who - 1, 0, 5)]), cx(cx), top(top), s(s), t(static_cast<float>(ImGui::GetTime()))
    {
        up = std::clamp((m.pitch - 48.0f) / 24.0f, -1.0f, 1.0f);
        const bool harsh = m.who >= Lama::growler;
        sway = std::sin(t * 0.9f) * 5.0f + std::sin(t * (harsh ? 31.0f : 6.0f)) * (harsh ? 7.0f : 3.0f) * m.level;
        hx = cx + sway * s;
        hy = top + (232.0f - 10.0f * up * m.level + (m.who == Lama::growler ? 16.0f * m.level * std::fabs(std::sin(t * 6.0f)) : 0.0f) - 3.0f * std::sin(t * 1.7f)) * s;
        jaw = m.open * 20.0f * look.mouth;
    }
    void all()
    {
        rings();
        behind();
        clothes();
        ears();
        head();
        eyes();
        nose();
        mouth();
        before();
    }

private:
    const widgets::Neon& ui;
    ImDrawList* dl;
    const lama::Moment& m;
    const Look& look;
    float cx, top, s, t, up = 0, sway = 0, hx = 0, hy = 0, jaw = 0;
    std::vector<ImVec2> q;

    ImVec2 at(float x, float y) const { return ui.at(cx + x * s, top + y * s); }                        // on the picture
    ImVec2 on(float x, float y) const { return ui.at(hx + (x + y * 0.004f * sway) * s, hy + y * s); }   // on the head
    void shape(ImU32 body, ImU32 edge, float thick, float glow, bool concave = true)
    {
        concave ? dl->AddConcavePolyFilled(q.data(), static_cast<int>(q.size()), body) : dl->AddConvexPolyFilled(q.data(), static_cast<int>(q.size()), body);
        if (thick > 0.0f) ui.path(q.data(), static_cast<int>(q.size()), edge, thick * s, glow, true);
    }
    void curve(ImVec2 a, ImVec2 b, ImVec2 c, ImU32 colour, float thick, float glow) const
    {
        ImVec2 l[13];
        for (int k = 0; k <= 12; ++k) {
            const float u = static_cast<float>(k) / 12.0f, v = 1.0f - u;
            l[k] = ImVec2(v * v * a.x + 2 * u * v * b.x + u * u * c.x, v * v * a.y + 2 * u * v * b.y + u * u * c.y);
        }
        ui.path(l, 13, colour, thick * s, glow);
    }
    void dot(ImVec2 c, float r, ImU32 colour, int n = 16) const { dl->AddCircleFilled(c, ui.px(r * s), colour, n); }
    void hoop(ImVec2 c, float r, ImU32 colour, float thick, int n = 24) const { dl->AddCircle(c, ui.px(r * s), colour, n, std::max(1.0f, ui.px(thick * s))); }
    void oval(float x, float y, float w, float h, int n = 36)
    {
        q.clear();
        for (int k = 0; k < n; ++k) { const float a = tau * static_cast<float>(k) / static_cast<float>(n); q.push_back(on(x + std::sin(a) * w, y - std::cos(a) * h)); }
    }

    /// Behind the head: the note's wheel, as the monk's, of another make for each.
    void rings()
    {
        const float hr = m.who == Lama::soprano ? 226.0f : 206.0f;
        const int sung = (static_cast<int>(std::lround(m.pitch)) % 12 + 12) % 12;
        const bool harsh = m.who >= Lama::growler;
        for (int k = 0; k < 12; ++k) {
            const float a = tau * static_cast<float>(k) / 12.0f - pi * 0.5f, w = pi / 12.0f;
            const bool lit = k == sung && m.level > 0.05f;
            const ImU32 c = lit ? N::yellow : N::tint(k % 2 ? look.left : look.right, 0.25f + 0.35f * m.level);
            const float r0 = hr + 6.0f * m.level, r1 = r0 + (lit ? 44.0f : harsh ? 30.0f : 16.0f);
            const auto far = [&](float r, float b) { return on(std::cos(b) * r, -8.0f + std::sin(b) * r); };
            if (harsh) {   // a saw blade
                const ImVec2 tooth[3] = {far(r0, a - w), far(r1, a + w * 0.3f), far(r0, a + w)};
                ui.path(tooth, 3, c, 5.0f * s, lit ? 10.0f : 0.0f);
            } else {       // bars of light
                const ImVec2 bar[2] = {far(r0, a), far(r1, a)};
                ui.path(bar, 2, c, (lit ? 10.0f : 6.0f) * s, lit ? 10.0f : 0.0f);
            }
        }
    }

    void behind()
    {
        switch (m.who) {
        case Lama::soprano: {   // hair piled up high, three rolls of it
            const ImU32 body = IM_COL32(150, 22, 104, 255);
            for (int k = 0; k < 3; ++k) {
                const float f = static_cast<float>(k);
                oval(4.0f * std::sin(t * 1.3f + f), -118.0f - 40.0f * f, 122.0f - 24.0f * f, 58.0f - 6.0f * f);
                shape(body, N::pink, 5, 7, false);
                curve(on(-92 + 24 * f, -112 - 40 * f), on(0, -160 - 42 * f), on(92 - 24 * f, -112 - 40 * f), N::tint(N::orange, 0.8f), 4, 0);
            }
            for (const float d : {-1.0f, 1.0f}) {   // a lock to each side
                q = {on(d * 96, -96), on(d * 148, -40), on(d * 138, 30), on(d * 158, 100), on(d * 128, 150), on(d * 106, 90), on(d * 104, 10)};
                shape(body, N::pink, 4, 5);
            }
            break;
        }
        case Lama::alto: {      // a great round head of curls
            constexpr int curls = 22;
            for (int k = 0; k < curls; ++k) {
                const float a = pi * (0.80f + 1.40f * static_cast<float>(k) / (curls - 1)), r = 150.0f + 5.0f * std::sin(t * 2.0f + static_cast<float>(k) * 1.7f) * (0.3f + m.level);
                const ImVec2 c = on(std::cos(a) * r, -40.0f + std::sin(a) * r);
                dot(c, 38, IM_COL32(56, 16, 40, 255), 20);
                hoop(c, 38, N::tint(k % 2 ? N::orange : N::yellow, 0.85f), 3.5f);
            }
            oval(0, -44, 150, 146);
            shape(IM_COL32(56, 16, 40, 255), 0, 0, 0, false);
            for (int k = 0; k < 60; ++k) {
                const float a = pi * (1.0f + N::share(k + 300)), r = 122.0f + 44.0f * N::share(k + 400);
                hoop(on(std::cos(a) * r, -36.0f + std::sin(a) * r), 8.0f, N::tint(k % 3 ? N::orange : N::pink, 0.45f), 2.0f, 10);
            }
            break;
        }
        case Lama::growler:     // hair down to the elbows, and it flies
            for (const float d : {-1.0f, 1.0f}) {
                const float fly = 26.0f * m.level * std::sin(t * 6.0f + d);
                q = {on(0, -150), on(d * 70, -142), on(d * 130, -84), on(d * 150, 20)};
                q.insert(q.end(), {at(d * 176 + fly, 400), at(d * 196 + fly * 1.6f, 560), at(d * 150 + fly * 1.4f, 540), at(d * 140 + fly, 590), at(d * 96 + fly * 0.6f, 520), at(d * 60, 380)});
                shape(IM_COL32(12, 10, 22, 255), N::red, 4, 6);
                for (int k = 0; k < 4; ++k) {
                    const float f = static_cast<float>(k) * 16.0f;
                    curve(on(d * (100 + f * 0.7f), -60), at(d * (110 + f) + fly * 0.3f, 330), at(d * (112 + f) + fly, 520), N::tint(k % 2 ? N::white : N::red, 0.35f), 2.5f, 0);
                }
            }
            break;
        case Lama::screamer:    // spikes, that stand up the more the louder
            for (int k = 0; k < 7; ++k) {
                const float f = static_cast<float>(k) - 3.0f, a = f * 0.20f, high = (208.0f - 9.0f * f * f) * (1.0f + 0.10f * m.level) + 14.0f * m.level * N::share(k + static_cast<int>(t * 18.0f));
                q = {on(std::sin(a - 0.13f) * 122, -std::cos(a - 0.13f) * 126), on(std::sin(a) * high * 1.08f, -std::cos(a) * high * 1.08f - 8), on(std::sin(a + 0.13f) * 122, -std::cos(a + 0.13f) * 126)};
                shape(k % 2 ? IM_COL32(150, 20, 110, 255) : IM_COL32(190, 40, 60, 255), k % 2 ? N::pink : N::yellow, 4, 7, false);
            }
            break;
        default: break;
        }
    }

    void shoulders(ImU32 body, ImU32 edge, float wide)
    {
        q = {at(-66, 356), at(-130 * wide, 392), at(-250 * wide, 440), at(-300 * wide, 560), at(-326 * wide, 770), at(326 * wide, 770), at(300 * wide, 560), at(250 * wide, 440), at(130 * wide, 392), at(66, 356)};
        shape(body, edge, 5, 8);
    }
    void neck(float wide)
    {
        q = {at(-wide, 290), at(-wide - 8, 378), at(0, 416), at(wide + 8, 378), at(wide, 290)};
        shape(look.shade, N::tint(look.right, 0.7f), 3, 0);
    }

    void clothes()
    {
        switch (m.who) {
        case Lama::soprano: {   // a gown off the shoulders, a fan of a collar
            q = {at(-66, 356), at(-150, 396), at(-236, 450), at(-270, 560), at(-250, 640), at(250, 640), at(270, 560), at(236, 450), at(150, 396), at(66, 356)};
            shape(look.skin, N::cyan, 4, 5);
            neck(42);
            q = {at(-262, 566), at(-150, 540), at(-60, 570), at(0, 606), at(60, 570), at(150, 540), at(262, 566), at(310, 770), at(-310, 770)};
            shape(IM_COL32(24, 60, 120, 255), N::cyan, 5, 9);
            for (int k = 0; k < 46; ++k) {   // sequins
                const float x = -240.0f + 480.0f * N::share(k + 700), y = 622.0f + 140.0f * N::share(k + 800);
                dot(at(x, y), 3.0f + 2.0f * std::fabs(std::sin(t * 3.0f + static_cast<float>(k))), k % 3 ? N::cyan : N::white, 6);
            }
            for (int k = 0; k <= 10; ++k) {   // pearls
                const float u = static_cast<float>(k) / 10.0f;
                dot(at(-66 + 132 * u, 386 + 46 * std::sin(pi * u)), 8, N::white, 14);
            }
            break;
        }
        case Lama::alto: {      // a roll neck and a long chain
            shoulders(IM_COL32(120, 52, 14, 255), N::yellow, 0.86f);
            neck(46);
            for (int k = 0; k < 3; ++k) {
                const float y = 330.0f + 22.0f * static_cast<float>(k);
                q = {at(-62, y), at(0, y + 16), at(62, y), at(64, y + 24), at(0, y + 40), at(-64, y + 24)};
                shape(IM_COL32(150, 66, 16, 255), N::orange, 3, 3);
            }
            curve(at(-96, 402), at(0, 720), at(96, 402), N::yellow, 6, 7);
            hoop(at(0, 584), 30.0f + 5.0f * m.level, N::yellow, 7);
            hoop(at(0, 584), 14.0f + 5.0f * m.level, N::pink, 5);
            break;
        }
        case Lama::tenor: {     // tails, a white front, a bow tie
            shoulders(IM_COL32(16, 14, 44, 255), N::violet, 0.92f);
            neck(46);
            q = {at(-60, 372), at(0, 420), at(60, 372), at(92, 560), at(46, 770), at(-46, 770), at(-92, 560)};
            shape(IM_COL32(214, 222, 255, 255), N::white, 3, 4);
            for (const float d : {-1.0f, 1.0f}) {
                q = {at(d * 66, 366), at(d * 128, 420), at(d * 150, 520), at(d * 110, 530), at(d * 40, 770), at(d * 92, 560)};
                shape(IM_COL32(40, 30, 92, 255), N::cyan, 4, 5);
                q = {at(d * 6, 414), at(d * 62, 386), at(d * 70, 436), at(d * 6, 426)};
                shape(IM_COL32(190, 16, 50, 255), N::red, 4, 7);
            }
            dot(at(0, 420), 11, N::red);
            for (int k = 0; k < 4; ++k) dot(at(0, 480 + 62 * static_cast<float>(k)), 7, IM_COL32(20, 16, 50, 255));
            q = {at(168, 560), at(196, 520), at(226, 560), at(196, 578)};   // a flower
            shape(IM_COL32(190, 16, 80, 255), N::pink, 3, 6);
            break;
        }
        case Lama::bass: {      // a jersey like a wall
            shoulders(IM_COL32(18, 36, 74, 255), N::blue, 1.06f);
            neck(74);
            for (int k = 0; k < 5; ++k) {
                const float y = 480.0f + 62.0f * static_cast<float>(k), w = 280.0f + 9.0f * static_cast<float>(k);
                ImVec2 l[17];
                for (int i = 0; i <= 16; ++i) l[i] = at(-w + 2 * w * static_cast<float>(i) / 16.0f, y + (i % 2 ? 14.0f : -14.0f));
                ui.path(l, 17, N::tint(k % 2 ? N::cyan : N::white, 0.7f), 5 * s, 0);
            }
            break;
        }
        case Lama::growler: {   // leather and nails
            neck(56);
            shoulders(IM_COL32(16, 14, 24, 255), N::red, 1.0f);
            for (const float d : {-1.0f, 1.0f})
                for (int k = 0; k < 4; ++k) {
                    const float f = static_cast<float>(k), x = d * (128 + 48 * f), y = 396.0f + 17.0f * f;
                    q = {at(x - 13, y), at(x + d * (14 + 6 * f), y - 50 + 6 * f), at(x + 13, y + 6)};
                    shape(IM_COL32(150, 156, 180, 255), N::white, 3, 4, false);
                }
            q = {at(-120, 470), at(-20, 500), at(-40, 540), at(0, 520), at(40, 540), at(20, 500), at(120, 470), at(64, 560), at(96, 620), at(20, 590), at(0, 700), at(-20, 590), at(-96, 620), at(-64, 560)};
            shape(IM_COL32(60, 6, 14, 255), N::red, 4, 6 + 10 * m.level);   // the band's name, which nobody can read
            break;
        }
        default: {              // a shirt in rags, pins, a collar with a ring
            q = {at(-60, 356), at(-150, 400), at(-240, 446), at(-280, 560), at(-300, 770), at(300, 770), at(280, 560), at(240, 446), at(150, 400), at(60, 356)};
            shape(look.skin, N::green, 4, 5);
            neck(46);
            q = {at(-160, 408), at(-120, 520), at(-84, 494), at(-40, 590), at(0, 540), at(44, 600), at(80, 500), at(120, 530), at(164, 408), at(236, 450), at(250, 600), at(222, 640), at(262, 770), at(-262, 770), at(-226, 660), at(-254, 600), at(-234, 450)};
            shape(IM_COL32(96, 12, 66, 255), N::pink, 4, 7);
            for (const float d : {-1.0f, 1.0f}) {
                curve(at(d * 150, 560), at(d * 170, 610), at(d * 120, 660), N::yellow, 4, 4);
                dot(at(d * 150, 560), 7, N::yellow);
            }
            q = {at(-60, 342), at(0, 366), at(60, 342), at(62, 372), at(0, 398), at(-62, 372)};
            shape(IM_COL32(14, 12, 20, 255), N::white, 3, 3);
            hoop(at(0, 402), 17, N::white, 5);
            break;
        }
        }
    }

    void ears()
    {
        if (m.who == Lama::growler) return;   // under the hair
        const float w = look.wide;
        for (const float d : {-1.0f, 1.0f}) {
            q = {on(d * (w - 8), -30), on(d * (w + 18), -40), on(d * (w + 24), -8), on(d * (w + 12), 34), on(d * (w - 8), 30)};
            shape(look.skin, d < 0 ? look.left : look.right, 4, 4);
            const ImVec2 lobe = on(d * (w + 10) + 4.0f * std::sin(t * 3.0f), 62);
            if (m.who == Lama::soprano) {
                q = {on(d * (w + 10), 36), on(d * (w + 22), 58), on(d * (w + 10) + 4 * std::sin(t * 3), 96), on(d * (w - 2), 58)};
                shape(IM_COL32(160, 250, 255, 255), N::white, 3, 9);
            } else if (m.who == Lama::alto) hoop(lobe, 28, N::yellow, 6);
            else if (m.who == Lama::screamer)
                for (int k = 0; k < 3; ++k) hoop(on(d * (w + 20 - 4 * static_cast<float>(k)), -20 + 22 * static_cast<float>(k)), 7, N::white, 3);
        }
    }

    void head()
    {
        const auto face = [&](float grow) {
            q.clear();
            for (int k = 0; k < 48; ++k) {
                const float a = tau * static_cast<float>(k) / 48.0f, sn = std::sin(a), cs = std::cos(a), below = std::max(0.0f, -cs);
                q.push_back(on(sn * (look.wide + grow - look.chin * below * below), -cs * (cs > 0 ? 142.0f + grow : 128.0f + jaw + grow)));
            }
        };
        face(0);
        dl->AddConvexPolyFilled(q.data(), 48, look.skin);
        ui.path(q.data(), 25, look.right, 5.0f * s, 8.0f);
        q.push_back(q.front());
        ui.path(q.data() + 24, 25, look.left, 5.0f * s, 8.0f);
        switch (m.who) {
        case Lama::soprano:   // a tiara; a spot on the cheek
            q = {on(-100, -92), on(-72, -132), on(-52, -108), on(-28, -148), on(0, -118), on(28, -148), on(52, -108), on(72, -132), on(100, -92), on(0, -104)};
            shape(IM_COL32(120, 90, 10, 255), N::yellow, 4, 8);
            for (int k = -1; k <= 1; ++k) dot(on(static_cast<float>(k) * 50.0f, k ? -112.0f : -122.0f), 7.0f + 2.0f * m.third, k ? N::cyan : N::red, 12);
            dot(on(58, 60), 4.5f, IM_COL32(20, 4, 20, 255), 8);
            for (const float d : {-1.0f, 1.0f}) dl->AddEllipseFilled(on(d * 72, 40), ImVec2(ui.px(20 * s), ui.px(12 * s)), N::tint(N::pink, 0.35f), 0.0f, 16);
            break;
        case Lama::alto:      // the hair's edge over the brow
            for (int k = 0; k < 9; ++k) {
                const float a = pi * (1.14f + 0.72f * static_cast<float>(k) / 8.0f);
                dot(on(std::cos(a) * 112.0f, -14.0f + std::sin(a) * 126.0f), 25, IM_COL32(56, 16, 40, 255), 18);
                hoop(on(std::cos(a) * 112.0f, -14.0f + std::sin(a) * 126.0f), 25, N::tint(k % 2 ? N::orange : N::yellow, 0.6f), 3);
            }
            break;
        case Lama::tenor:     // combed back, with a shine
            q = {on(-114, -20), on(-122, -80), on(-92, -138), on(-30, -168), on(50, -166), on(104, -126), on(122, -70), on(114, -20), on(96, -66), on(40, -104), on(-30, -108), on(-88, -78)};
            shape(IM_COL32(14, 12, 34, 255), N::violet, 4, 6);
            for (int k = 0; k < 4; ++k) curve(on(-84 + 26 * static_cast<float>(k), -96 - 5 * static_cast<float>(k)), on(-46 + 30 * static_cast<float>(k), -158), on(52 + 14 * static_cast<float>(k), -140 + 9 * static_cast<float>(k)), N::tint(k == 1 ? N::white : N::cyan, 0.7f), 3, 0);
            break;
        case Lama::bass:      // a woollen cap
            q = {on(-140, -52), on(-134, -112), on(-84, -168), on(0, -186), on(84, -168), on(134, -112), on(140, -52), on(0, -76)};
            shape(IM_COL32(130, 30, 24, 255), N::orange, 4, 6);
            q = {on(-146, -46), on(-140, -84), on(0, -108), on(140, -84), on(146, -46), on(0, -70)};
            shape(IM_COL32(170, 60, 24, 255), N::yellow, 4, 5);
            for (int k = -4; k <= 4; ++k) curve(on(31.0f * static_cast<float>(k), -100 + 1.5f * static_cast<float>(k * k)), on(31.0f * static_cast<float>(k), -90), on(31.0f * static_cast<float>(k), -76 + 1.4f * static_cast<float>(k * k)), N::tint(N::yellow, 0.7f), 3, 0);
            dot(on(6 * std::sin(t * 4.0f) * m.level, -196), 24, IM_COL32(200, 210, 230, 255));
            break;
        case Lama::growler:   // paint: black about the eyes, down the cheeks
            for (const float d : {-1.0f, 1.0f}) {
                q = {on(d * 14, -34), on(d * 40, -62), on(d * 92, -46), on(d * 98, -8), on(d * 74, 12), on(d * 66, 84), on(d * 54, 16), on(d * 40, 14), on(d * 34, 52), on(d * 26, 10)};
                shape(IM_COL32(10, 8, 16, 255), N::tint(N::violet, 0.7f), 2, 0);
                q = {on(d * 2, -148), on(d * 60, -146), on(d * 104, -92), on(d * 112, -28), on(d * 78, -88)};   // the parting
                shape(IM_COL32(12, 10, 22, 255), N::red, 3, 4);
            }
            q = {on(-9, -118), on(9, -118), on(9, -98), on(22, -98), on(22, -82), on(9, -82), on(9, -58), on(-9, -58), on(-9, -82), on(-22, -82), on(-22, -98), on(-9, -98)};
            shape(IM_COL32(10, 8, 16, 255), N::tint(N::red, 0.4f + 0.6f * m.third), 3, 10 * m.third);
            break;
        default:              // shaved sides, a scar, veins as it gets loud
            for (int k = 0; k < 40; ++k) {
                const float d = k % 2 ? 1.0f : -1.0f;
                dot(on(d * (64 + 40 * N::share(k + 900)), -108 + 50 * N::share(k + 950)), 2.2f, N::tint(N::green, 0.6f), 5);
            }
            for (const float d : {-1.0f, 1.0f}) curve(on(d * 50, -112), on(d * 74, -92), on(d * 58, -66), N::tint(N::red, m.level), 4, 6);
            ui.path(std::array<ImVec2, 2>{on(60, 24), on(92, 58)}.data(), 2, N::pink, 4 * s, 3);
            for (int k = 0; k < 3; ++k) ui.path(std::array<ImVec2, 2>{on(60 + 11 * static_cast<float>(k), 42 + 11 * static_cast<float>(k)), on(76 + 11 * static_cast<float>(k), 27 + 11 * static_cast<float>(k))}.data(), 2, N::pink, 3 * s, 0);
            break;
        }
    }

    void eyes()
    {
        const bool harsh = m.who >= Lama::growler, wild = m.who == Lama::screamer;
        const float base = wild ? 0.95f : harsh ? 0.55f : m.who == Lama::bass ? 0.60f : 0.65f;
        const float lids = m.blink ? 0.0f : std::clamp(base + 0.15f * up + (harsh ? 0.3f : -0.30f) * m.level + (m.trick ? 0.4f : 0.0f), 0.12f, 1.2f);
        for (const float d : {-1.0f, 1.0f}) {
            const float ex = d * 50.0f, ey = -14.0f, h = 21.0f * lids, w = wild ? 30.0f : 34.0f;
            q.clear();
            for (int k = 0; k <= 10; ++k) { const float u = static_cast<float>(k) / 10.0f; q.push_back(on(ex - w + 2 * w * u, ey - h * std::sin(pi * u))); }
            for (int k = 1; k < 10; ++k) { const float u = static_cast<float>(k) / 10.0f; q.push_back(on(ex + w - 2 * w * u, ey + (wild ? 20.0f : 10.0f) * std::sin(pi * u) * std::min(1.0f, lids * 2.0f))); }
            if (!m.blink) {
                dl->AddConcavePolyFilled(q.data(), static_cast<int>(q.size()), harsh ? IM_COL32(255, 236, 190, 255) : IM_COL32(230, 236, 255, 255));
                const float look_ = wild ? 5.0f * std::sin(t * 23.0f) * m.level : 7.0f * std::sin(t * 0.6f), r = wild ? 7.0f : std::min(13.0f, 6.0f + h * 0.45f);
                dot(on(ex + look_, ey - 2), r, m.trick ? N::green : look.iris, 18);
                dot(on(ex + look_, ey - 2), r * 0.5f, IM_COL32(6, 4, 20, 255), 12);
                dot(on(ex + look_ + 3, ey - 6), 2.2f, N::white, 8);
            }
            curve(on(ex - w - 4, ey), on(ex, ey - h * 2.0f - 2), on(ex + w + 4, ey), N::white, 6, 4);
            if (m.who <= Lama::alto)   // lashes, and what is painted over them
                for (int k = 0; k < 4; ++k) {
                    const float u = 0.55f + 0.14f * static_cast<float>(k), x = ex + d * w * (2 * u - 1), y = ey - h * std::sin(pi * u);
                    ui.path(std::array<ImVec2, 2>{on(x, y), on(x + d * (9 + 3 * static_cast<float>(k)), y - 13)}.data(), 2, N::white, 4 * s, 0);
                }
            const float lift = -46.0f - 12.0f * up - 8.0f * m.level * std::fabs(std::sin(t * 2.0f + d));
            if (harsh) curve(on(ex - d * 38, ey - 14), on(ex, ey + lift + 14), on(ex + d * 44, ey + lift - 4), wild ? N::yellow : N::white, 8, 5);   // drawn down to the middle
            else {
                const bool bushy = m.who == Lama::bass;
                curve(on(ex - d * 32, ey + lift + 14), on(ex, ey + lift - 10), on(ex + d * 42, ey + lift + 10), bushy ? N::white : m.who == Lama::soprano ? N::pink : look.right, bushy ? 17 : 7, 5);
            }
        }
        if (m.who == Lama::alto) {   // round glasses, the filter's light in them
            for (const float d : {-1.0f, 1.0f}) {
                dot(on(d * 50, -14), 43, N::tint(N::orange, 0.12f + 0.45f * m.third), 32);
                hoop(on(d * 50, -14), 43, N::yellow, 6, 36);
                curve(on(d * 26, -40), on(d * 34, -46), on(d * 46, -48), N::white, 4, 0);
            }
            curve(on(-8, -18), on(0, -26), on(8, -18), N::yellow, 6, 4);
        }
    }

    void nose() const
    {
        const float big = m.who == Lama::bass ? 1.5f : 1.0f;
        curve(on(-10, 4), on(-24 * big, 38), on(-14 * big, 46), N::tint(look.left, 0.9f), 4, 2);
        curve(on(-14 * big, 46), on(0, 46 + 11 * big), on(14 * big, 46), N::tint(look.right, 0.9f), 4, 2);
        if (m.who == Lama::screamer) hoop(on(0, 56), 9, N::white, 4);
    }

    void mouth()
    {
        const bool harsh = m.who >= Lama::growler;
        static constexpr float wides[5] = {17, 24, 36, 44, 50}, highs[5] = {13, 24, 36, 19, 9};
        const float f = std::clamp(m.vowel, 0.0f, 1.0f) * 4.0f;
        const int k = std::min(3, static_cast<int>(f));
        const float x = f - static_cast<float>(k);
        const float w = (30.0f + (wides[k] + (wides[k + 1] - wides[k]) * x - 30.0f) * std::min(1.0f, m.open * 3.0f)) * (harsh ? 1.1f : 1.0f);
        const float h = ((highs[k] + (highs[k + 1] - highs[k]) * x) * look.mouth + (harsh ? 7.0f : 0.0f)) * m.open, my = 80.0f + jaw * 0.45f;
        if (m.who == Lama::bass) {   // the beard first: the mouth is somewhere in it
            q = {on(-136, -6), on(-112, 46), on(-52, 48), on(0, 62), on(52, 48), on(112, 46), on(136, -6)};
            for (int i = 0; i <= 12; ++i) {
                const float u = static_cast<float>(i) / 12.0f, a = pi * u;
                q.push_back(on(std::cos(a) * 140.0f, 60.0f + (i % 2 ? 176.0f : 150.0f) * std::sin(a) + jaw + 5.0f * std::sin(t * 3.0f + static_cast<float>(i)) * m.level));
            }
            shape(IM_COL32(120, 134, 160, 255), N::white, 4, 7);
            for (int i = -5; i <= 5; ++i) curve(on(22.0f * static_cast<float>(i), 112 + jaw), on(21.0f * static_cast<float>(i) + 8 * std::sin(t * 2 + static_cast<float>(i)), 156 + jaw), on(16.0f * static_cast<float>(i), 212 - 2.4f * static_cast<float>(i * i) + jaw), N::tint(i % 2 ? N::cyan : N::white, 0.6f), 3, 0);
        }
        if (m.who == Lama::growler) {
            q = {on(-60, 98 + jaw), on(-22, 112 + jaw), on(22, 112 + jaw), on(60, 98 + jaw), on(26, 142 + jaw), on(0, 190 + jaw), on(-26, 142 + jaw)};
            shape(IM_COL32(12, 10, 22, 255), N::red, 3, 4);
        }
        q.clear();
        for (int i = 0; i < 28; ++i) { const float a = tau * static_cast<float>(i) / 28.0f; q.push_back(on(std::cos(a) * w, my + std::sin(a) * std::max(1.5f, h))); }
        dl->AddConvexPolyFilled(q.data(), 28, IM_COL32(20, 0, 22, 255));
        if (h > 14.0f) dl->AddEllipseFilled(on(harsh ? 4.0f * std::sin(t * 27.0f) : 0.0f, my + h * 0.5f), ImVec2(ui.px(w * 0.5f * s), ui.px(h * 0.34f * s)), N::red, 0.0f, 18);
        if (h > 6.0f && (f > 1.6f || harsh)) {
            const float low = std::min(8.0f, h * 0.5f), ty = my - h * 0.62f;
            if (m.who == Lama::growler) {   // teeth that were filed
                for (int i = 0; i < 6; ++i) {
                    const float a = -0.72f + 1.44f * static_cast<float>(i) / 6.0f, b = a + 0.24f;
                    dl->AddTriangleFilled(on(w * a, ty), on(w * b, ty), on(w * (a + b) * 0.5f, ty + low * 1.9f), N::white);
                }
            } else {
                const ImVec2 teeth[4] = {on(-w * 0.72f, ty), on(w * 0.72f, ty), on(w * 0.58f, ty + low), on(-w * 0.58f, ty + low)};
                dl->AddConvexPolyFilled(teeth, 4, N::white);
                if (m.who == Lama::screamer) dl->AddRectFilled(on(w * 0.12f, ty), on(w * 0.34f, ty + low), IM_COL32(20, 0, 22, 255));   // one is gone
            }
        }
        ui.path(q.data(), 28, look.lips, (m.who == Lama::soprano ? 9.0f : 6.0f) * s, 4.0f + 6.0f * m.level, true);
        if (m.open < 0.12f) curve(on(-w - 8, my - (harsh ? -6 : 5)), on(0, my + (harsh ? -7 : 9)), on(w + 8, my - (harsh ? -6 : 5)), look.lips, 5, 3);
        if (m.who == Lama::tenor)   // a moustache with its ends turned up, further on the high notes
            for (const float d : {-1.0f, 1.0f}) {
                const float my0 = my - h - 12.0f;
                q = {on(0, my0 - 6), on(d * 26, my0 - 12), on(d * 60, my0 - 2), on(d * 88, my0 - 24 - 10 * up), on(d * 74, my0 + 8), on(d * 40, my0 + 12), on(0, my0 + 4)};
                shape(IM_COL32(14, 12, 34, 255), N::cyan, 3, 4);
            }
    }

    /// Before them all: a hand, a microphone, what comes out of the mouth.
    void before()
    {
        const float beat = 8.0f * std::sin(t * 2.2f) * m.level;
        switch (m.who) {
        case Lama::soprano:   // a long glove, the hand out to the gallery
            q = {at(230, 640), at(252, 540), at(272, 470 - beat), at(262, 420 - beat), at(280, 416 - beat), at(290, 446 - beat), at(292, 392 - beat), at(306, 390 - beat), at(308, 442 - beat), at(322, 398 - beat), at(336, 402 - beat), at(326, 462 - beat), at(318, 540), at(300, 700), at(236, 720)};
            shape(IM_COL32(30, 90, 150, 255), N::white, 4, 7);
            break;
        case Lama::alto:
        case Lama::tenor:     // a studio's microphone on its stand
            q.clear();
            for (int k = 0; k < 24; ++k) { const float a = tau * static_cast<float>(k) / 24.0f; q.push_back(at(-196 + 34 * std::sin(a), 470 - 58 * std::cos(a) * (std::fabs(std::cos(a)) * 0.2f + 0.8f))); }
            shape(IM_COL32(40, 40, 60, 255), N::white, 4, 5, false);
            for (int k = -2; k <= 2; ++k) ui.path(std::array<ImVec2, 2>{at(-224, 462 + 16 * static_cast<float>(k)), at(-168, 462 + 16 * static_cast<float>(k))}.data(), 2, N::tint(N::cyan, 0.4f + 0.6f * m.level), 3 * s, 4 * m.level);
            ui.path(std::array<ImVec2, 2>{at(-196, 530), at(-196, 770)}.data(), 2, N::white, 7 * s, 3);
            break;
        case Lama::growler:   // horns up
            q = {at(222, 770), at(226, 640), at(214, 590 - beat), at(212, 500 - beat), at(230, 498 - beat), at(238, 566 - beat), at(250, 552 - beat), at(268, 552 - beat), at(282, 566 - beat), at(290, 498 - beat), at(308, 500 - beat), at(306, 600 - beat), at(290, 650), at(294, 770)};
            shape(IM_COL32(120, 126, 146, 255), N::white, 4, 7);
            curve(at(222, 606 - beat), at(254, 590 - beat), at(278, 612 - beat), IM_COL32(20, 14, 30, 255), 5, 0);
            q = {at(218, 672), at(300, 672), at(300, 710), at(218, 710)};
            shape(IM_COL32(16, 14, 24, 255), N::red, 3, 5, false);
            for (int k = 0; k < 3; ++k) dot(at(238 + 21 * static_cast<float>(k), 691), 6, N::white, 10);
            break;
        case Lama::screamer:  // it comes out as lightning
            if (m.level > 0.05f)
                for (int k = 0; k < 7; ++k) {
                    const float a = pi * (0.06f + 0.88f * static_cast<float>(k) / 6.0f), side = std::cos(a);
                    ImVec2 l[6];
                    for (int i = 0; i < 6; ++i) {
                        const float r = 74.0f + 34.0f * static_cast<float>(i) * (0.5f + 0.8f * m.level), off = i ? (N::share(k * 17 + i * 5 + static_cast<int>(t * 20.0f)) - 0.5f) * 0.32f : 0.0f;
                        l[i] = on(std::cos(a + off) * r * (1.0f + 0.35f * std::fabs(side)), 92.0f + std::sin(a + off) * r * 0.8f);
                    }
                    ui.path(l, 6, N::tint(k % 2 ? N::yellow : N::green, std::min(1.0f, m.level * 1.3f)), 5 * s, 9);
                }
            break;
        default: break;
        }
    }
};
}  // namespace

void lama::someone(const widgets::Neon& ui, const Moment& now, float cx, float top, float s) { Drawing(ui, now, cx, top, s).all(); }
