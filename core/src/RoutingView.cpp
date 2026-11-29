#include "RoutingView.hpp"

#include "ChannelMixer.hpp"
#include "MidiHub.hpp"
#include "MidiThru.hpp"
#include "Parameters.hpp"
#include "SynthPlayer.hpp"
#include "Tascam.hpp"
#include "Theme.hpp"
#include "Widgets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {
// what a jack is
enum Kind : int {
    kStrip,        ///< a strip's or bus's output (index: mixer track, or trackCount + bus)
    kMasterIn,     ///< the MASTER, as a strip's destination
    kMain,         ///< the MASTER's output (MAIN)
    kHw,           ///< the hardware mix's L (0) or R (1)
    kOutPair,      ///< an output pair's stereo jack (index: 0 - 3)
    kOutSingle,    ///< one output (index: 0 - 7)
    kMidiExt,      ///< a MIDI input port (name)
    kMidiSource,   ///< a sequencing source (name: its parameter's prefix, "track.3.midi")
    kMidiDest,     ///< a MIDI destination (index: the hub's)
};

ImU32 hue(int i, float alpha = 1.0f)
{
    // a colour per destination, so a cable says where it goes
    static const ImU32 palette[] = {IM_COL32(232, 90, 70, 255), IM_COL32(240, 170, 50, 255), IM_COL32(120, 200, 90, 255),
                                    IM_COL32(70, 170, 230, 255), IM_COL32(170, 110, 230, 255), IM_COL32(230, 110, 180, 255),
                                    IM_COL32(90, 210, 200, 255), IM_COL32(210, 210, 100, 255)};
    const ImU32 c = palette[static_cast<std::size_t>(std::abs(i)) % (sizeof palette / sizeof palette[0])];
    return (c & 0x00FFFFFFu) | (static_cast<ImU32>(alpha * 255.0f) << 24);
}

std::string busOwner(int b) { return std::string("bus.") + static_cast<char>('a' + b); }
}  // namespace

RoutingView::RoutingView(Parameters& ps, MidiThru& t, std::function<bool(int)> shown)
    : params(ps), thru(t), stripShown(std::move(shown))
{
    if (std::getenv("GROOVECAN_ROUTING_MIDI")) page = 1;   // open on MIDI (screenshots)
    if (std::getenv("GROOVECAN_ROUTING_MONITOR")) monitorOpen = true;   // open on the monitor mixer (screenshots)
}

Parameter* RoutingView::p(const std::string& id) const { return params.find(id); }

void RoutingView::draw(ImVec2 pos, ImVec2 size)
{
    jacks.clear();
    const float pad = Theme::px(6), rowH = Theme::px(30), w = Theme::px(120);
    static constexpr const char* names[2] = {"AUDIO", "MIDI"};
    for (int k = 0; k < 2; ++k) {
        ImGui::SetCursorScreenPos(ImVec2(pos.x + pad + static_cast<float>(k) * (w + pad), pos.y + pad));
        ImGui::PushID(9300 + k);
        if (widgets::button("page", names[k], ImVec2(w, rowH), page == k)) page = k;
        ImGui::PopID();
    }
    widgets::textLeft(ImVec2(pos.x + 2.0f * (w + pad) + Theme::px(16), pos.y + pad), ImVec2(pos.x + size.x, pos.y + pad + rowH),
                      "drag from a jack to a jack to patch  -  tap a jack on the left to unpatch", Theme::px(14),
                      Theme::ink(Theme::labelAlpha));
    const float top = rowH + pad * 2.0f;
    const ImVec2 at(pos.x + pad, pos.y + top), room(size.x - 2.0f * pad, size.y - top - pad);
    if (page == 0 && monitorOpen) drawMonitor(at, room);
    else if (page == 0) drawAudio(at, room);
    else drawMidi(at, room);

    // a cable being pulled out, then where it lands
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    if (dragging) cable(dragFrom.at, mouse, Theme::accent(0.9f));
    if (dragging && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        dragging = false;
        const float moved = std::hypot(mouse.x - pressAt.x, mouse.y - pressAt.y);
        if (moved < Theme::px(10)) tap(dragFrom);
        else if (const Jack* to = jackAt(mouse, false)) drop(dragFrom, *to);
    }
    (void)dl;
}

void RoutingView::jack(ImVec2 c, float r, int kind, int index, bool source, ImU32 ring, const std::string& name)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddCircleFilled(c, r, IM_COL32(30, 30, 34, 255), 24);
    dl->AddCircle(c, r, ring, 24, Theme::px(3));
    dl->AddCircleFilled(c, r * 0.42f, IM_COL32(8, 8, 10, 255), 16);
    jacks.push_back({c, r, kind, index, name});
    if (!source) return;
    ImGui::SetCursorScreenPos(ImVec2(c.x - r * 1.4f, c.y - r * 1.4f));
    ImGui::PushID(kind * 1000 + index);
    ImGui::PushID(name.c_str());
    ImGui::InvisibleButton("jack", ImVec2(r * 2.8f, r * 2.8f));
    if (ImGui::IsItemActivated()) {
        dragging = true;
        dragFrom = jacks.back();
        pressAt = ImGui::GetIO().MousePos;
    }
    ImGui::PopID();
    ImGui::PopID();
}

void RoutingView::cable(ImVec2 a, ImVec2 b, ImU32 colour, bool thin)
{
    // a cable hangs: a curve that sags below the straight line between its ends
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float sag = std::min(Theme::px(120), std::fabs(b.x - a.x) * 0.25f + Theme::px(30));
    const ImVec2 c1(a.x + (b.x - a.x) * 0.3f, a.y + sag), c2(a.x + (b.x - a.x) * 0.7f, b.y + sag);
    dl->AddBezierCubic(a, c1, c2, b, IM_COL32(0, 0, 0, 90), Theme::px(thin ? 4 : 7));
    dl->AddBezierCubic(a, c1, c2, b, colour, Theme::px(thin ? 2.5f : 4.5f));
}

const RoutingView::Jack* RoutingView::jackAt(ImVec2 m, bool sourceWanted) const
{
    (void)sourceWanted;
    for (const Jack& j : jacks)
        if (std::hypot(m.x - j.at.x, m.y - j.at.y) <= j.r * 1.8f && !(j.kind == dragFrom.kind && j.index == dragFrom.index && j.name == dragFrom.name))
            return &j;
    return nullptr;
}

void RoutingView::tap(const Jack& j)
{
    switch (j.kind) {
    case kStrip: {
        const std::string owner = j.index < ChannelMixer::trackCount ? mixerTrackOwner(j.index) : busOwner(j.index - ChannelMixer::trackCount);
        if (Parameter* out = p(owner + ".out")) out->set(0.0f);   // back to the MASTER
        break;
    }
    case kMidiExt: thru.patch(j.name, 0); break;
    case kMidiSource: if (Parameter* d = p(j.name + ".dest")) d->set(0.0f); break;
    default: break;
    }
}

void RoutingView::drop(const Jack& from, const Jack& to)
{
    switch (from.kind) {
    case kStrip: {
        const std::string owner = from.index < ChannelMixer::trackCount ? mixerTrackOwner(from.index) : busOwner(from.index - ChannelMixer::trackCount);
        Parameter* out = p(owner + ".out");
        if (!out) return;
        if (to.kind == kMasterIn) out->set(0.0f);
        else if (to.kind == kOutSingle) out->set(static_cast<float>(1 + to.index));
        else if (to.kind == kOutPair) out->set(static_cast<float>(1 + ChannelMixer::maxOutputs + to.index));
        break;
    }
    case kMain:
        if (to.kind == kOutPair)
            if (Parameter* q = p("out.main")) q->set(static_cast<float>(to.index));
        break;
    case kHw:
        if (to.kind == kOutSingle)
            if (Parameter* q = p("tascam.route." + std::to_string(to.index + 1))) q->set(static_cast<float>(from.index));
        break;
    case kMidiExt:
        if (to.kind == kMidiDest) thru.patch(from.name, to.index);
        break;
    case kMidiSource:
        if (to.kind == kMidiDest)
            if (Parameter* d = p(from.name + ".dest")) d->set(static_cast<float>(to.index));
        break;
    default: break;
    }
}

void RoutingView::drawAudio(ImVec2 pos, ImVec2 size)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float gap = Theme::px(8), jr = Theme::px(11);
    const float leftW = size.x * 0.30f, midX = pos.x + size.x * 0.40f, midW = size.x * 0.24f;
    const float outX = pos.x + size.x * 0.72f, outW = size.x * 0.28f;
    const ImU32 box = Theme::ink(0.10f), edge = Theme::ink(0.35f);
    const ImU32 text = Theme::ink(Theme::textAlpha), label = Theme::ink(Theme::labelAlpha);

    // --- the outputs, first: everything else points at them ---------------------------------
    ImVec2 pairAt[4], singleAt[8];
    const Parameter* mainP = p("out.main");
    Parameter* phonesP = p("out.phonesmaster");
    const int mainPair = mainP ? mainP->intValue() : 0;
    const bool phonesMaster = phonesP && phonesP->boolValue();
    const float pairH = (size.y - 3.0f * gap) / 4.0f;
    for (int k = 0; k < 4; ++k) {
        const float y0 = pos.y + static_cast<float>(k) * (pairH + gap);
        dl->AddRectFilled(ImVec2(outX, y0), ImVec2(outX + outW, y0 + pairH), box, Theme::px(8));
        dl->AddRect(ImVec2(outX, y0), ImVec2(outX + outW, y0 + pairH), edge, Theme::px(8), Theme::px(1.5f));
        char title[32];
        std::snprintf(title, sizeof title, "OUT %d / %d", 2 * k + 1, 2 * k + 2);
        widgets::textLeft(ImVec2(outX + Theme::px(56), y0 + Theme::px(4)), ImVec2(outX + outW, y0 + Theme::px(28)), title, Theme::px(16), text);
        // MAIN and PHONES, where they are
        float bx = outX + outW - Theme::px(8);
        const auto badge = [&](const char* s, ImU32 c) {
            const float bw = Theme::px(72);
            bx -= bw;
            dl->AddRectFilled(ImVec2(bx, y0 + Theme::px(6)), ImVec2(bx + bw - Theme::px(4), y0 + Theme::px(28)), c, Theme::px(4));
            widgets::textCentered(ImVec2(bx, y0 + Theme::px(6)), ImVec2(bx + bw - Theme::px(4), y0 + Theme::px(28)), s, Theme::px(13), IM_COL32(20, 20, 22, 255));
        };
        if (k == 0) badge("PHONES", hue(5));   // the headphones are 1/2, in the hardware
        if (mainPair == k) badge("MAIN", hue(2));
        pairAt[k] = ImVec2(outX + Theme::px(26), y0 + pairH * 0.5f);
        jack(pairAt[k], jr * 1.25f, kOutPair, k, false, IM_COL32(230, 230, 236, 255));
        widgets::textCentered(ImVec2(outX, y0 + pairH * 0.5f + jr * 1.3f), ImVec2(outX + Theme::px(52), y0 + pairH * 0.5f + jr * 1.3f + Theme::px(18)),
                             "STEREO", Theme::px(11), label);
        for (int s = 0; s < 2; ++s) {
            const int o = 2 * k + s;
            const float y = y0 + pairH * (s == 0 ? 0.46f : 0.78f);
            singleAt[o] = ImVec2(outX + Theme::px(84), y);
            jack(singleAt[o], jr, kOutSingle, o, false, IM_COL32(190, 190, 200, 255));
            char n[16];
            std::snprintf(n, sizeof n, "%d %s", o + 1, s == 0 ? "L" : "R");
            widgets::textLeft(ImVec2(singleAt[o].x + jr + Theme::px(6), y - Theme::px(10)), ImVec2(singleAt[o].x + Theme::px(60), y + Theme::px(10)), n,
                              Theme::px(14), text);
            // what the output plays - the interface's own switch: the core's channel of this
            // number, or the hardware mix's left or right
            if (Parameter* r = p("tascam.route." + std::to_string(o + 1))) {
                const int v = r->intValue();
                const int choice = v == 0 ? 1 : v == 1 ? 2 : 0;
                static constexpr const char* opts[3] = {"CORE", "MIX L", "MIX R"};
                const float x0 = singleAt[o].x + Theme::px(60), bwid = (outX + outW - Theme::px(10) - x0) / 3.0f;
                for (int c = 0; c < 3; ++c) {
                    ImGui::SetCursorScreenPos(ImVec2(x0 + static_cast<float>(c) * bwid, y - Theme::px(14)));
                    ImGui::PushID(o * 3 + c);
                    if (widgets::button("route", opts[c], ImVec2(bwid - Theme::px(3), Theme::px(28)), choice == c))
                        r->set(static_cast<float>(c == 0 ? o + 2 : c - 1));
                    ImGui::PopID();
                }
            }
        }
    }

    // --- the middle: MASTER, the hardware mix, the Tascam's master section -------------------
    const float masterH = Theme::px(150);
    const ImVec2 m0(midX, pos.y), m1(midX + midW, pos.y + masterH);
    dl->AddRectFilled(m0, m1, box, Theme::px(8));
    dl->AddRect(m0, m1, edge, Theme::px(8), Theme::px(1.5f));
    widgets::textLeft(ImVec2(m0.x + Theme::px(40), m0.y + Theme::px(6)), ImVec2(m1.x, m0.y + Theme::px(32)), "MASTER", Theme::px(18), text);
    widgets::textLeft(ImVec2(m0.x + Theme::px(40), m0.y + Theme::px(32)), ImVec2(m1.x, m0.y + Theme::px(52)), "the strips not patched elsewhere",
                      Theme::px(12), label);
    const ImVec2 masterIn(m0.x + Theme::px(20), m0.y + masterH * 0.5f);
    jack(masterIn, jr * 1.25f, kMasterIn, 0, false, IM_COL32(230, 230, 236, 255));
    widgets::textCentered(ImVec2(m0.x, masterIn.y + jr * 1.4f), ImVec2(m0.x + Theme::px(40), masterIn.y + jr * 1.4f + Theme::px(16)), "IN",
                          Theme::px(11), label);
    const ImVec2 mainAt(m1.x - Theme::px(22), m0.y + masterH * 0.45f);
    jack(mainAt, jr * 1.25f, kMain, 0, true, hue(2));
    widgets::textLeft(ImVec2(mainAt.x - Theme::px(70), mainAt.y - Theme::px(10)), ImVec2(mainAt.x - jr * 1.4f, mainAt.y + Theme::px(10)), "MAIN",
                      Theme::px(14), text);
    // the headphones are 1/2: with MAIN elsewhere the master can go there as well
    if (phonesP) {
        ImGui::SetCursorScreenPos(ImVec2(m0.x + Theme::px(46), m0.y + masterH - Theme::px(44)));
        const bool moot = mainPair == 0;
        if (widgets::button("phones", moot ? "PHONES: MAIN IS 1/2" : "MASTER ON PHONES 1/2", ImVec2(midW - Theme::px(56), Theme::px(36)),
                            phonesMaster && !moot))
            phonesP->set(phonesMaster ? 0.0f : 1.0f);
    }

    const float hwTop = pos.y + masterH + gap * 2.0f, hwH = Theme::px(110);
    const ImVec2 h0(midX, hwTop), h1(midX + midW, hwTop + hwH);
    dl->AddRectFilled(h0, h1, box, Theme::px(8));
    dl->AddRect(h0, h1, edge, Theme::px(8), Theme::px(1.5f));
    widgets::textLeft(ImVec2(h0.x + Theme::px(10), h0.y + Theme::px(6)), ImVec2(h1.x, h0.y + Theme::px(30)), "TASCAM HW MIX", Theme::px(16), text);
    widgets::textLeft(ImVec2(h0.x + Theme::px(10), h0.y + Theme::px(30)), ImVec2(h1.x - Theme::px(40), h0.y + Theme::px(50)),
                      "the inputs mixed in the interface, no delay", Theme::px(12), label);
    ImGui::SetCursorScreenPos(ImVec2(h0.x + Theme::px(10), h0.y + Theme::px(56)));
    if (widgets::button("monitor", "MONITOR MIXER", ImVec2(midW * 0.6f, Theme::px(40)))) monitorOpen = true;
    const ImVec2 hwAt[2] = {ImVec2(h1.x - Theme::px(22), h0.y + hwH * 0.40f), ImVec2(h1.x - Theme::px(22), h0.y + hwH * 0.78f)};
    for (int s = 0; s < 2; ++s) {
        jack(hwAt[s], jr, kHw, s, true, hue(6));
        widgets::textLeft(ImVec2(hwAt[s].x - Theme::px(30), hwAt[s].y - Theme::px(10)), ImVec2(hwAt[s].x - jr, hwAt[s].y + Theme::px(10)),
                          s == 0 ? "L" : "R", Theme::px(14), text);
    }

    // the Tascam's master section
    const float tTop = hwTop + hwH + gap * 2.0f;
    const ImVec2 t0(midX, tTop), t1(midX + midW, std::min(pos.y + size.y, tTop + Theme::px(250)));
    dl->AddRectFilled(t0, t1, box, Theme::px(8));
    dl->AddRect(t0, t1, edge, Theme::px(8), Theme::px(1.5f));
    const bool present = tascam && tascam->present();
    widgets::textLeft(ImVec2(t0.x + Theme::px(10), t0.y + Theme::px(6)), ImVec2(t1.x, t0.y + Theme::px(30)),
                      present ? "US-16x08  (connected)" : "US-16x08  (not found)", Theme::px(15), present ? text : label);
    float ty = t0.y + Theme::px(38);
    const float bw = (midW - Theme::px(30)) / 3.0f, bh = Theme::px(40);
    const auto toggle = [&](const char* id, const char* name, float x) {
        Parameter* q = p(id);
        ImGui::SetCursorScreenPos(ImVec2(x, ty));
        if (q && widgets::button(id, name, ImVec2(bw, bh), q->boolValue())) q->set(q->boolValue() ? 0.0f : 1.0f);
    };
    toggle("tascam.mastermute", "HW MUTE", t0.x + Theme::px(10));
    toggle("tascam.bypass", "DSP BYPASS", t0.x + Theme::px(15) + bw);
    toggle("tascam.bussout", "BUSS OUT", t0.x + Theme::px(20) + 2.0f * bw);
    ty += bh + gap;
    if (Parameter* mv = p("tascam.master")) {   // the hardware mix's level
        int v = mv->intValue();
        ImGui::SetCursorScreenPos(ImVec2(t0.x + Theme::px(10), ty));
        if (widgets::choiceRange("hwmaster", "HW MIX LEVEL", v, 0, 133, "%d", ImVec2(midW - Theme::px(20), Theme::px(40)))) mv->set(static_cast<float>(v));
        char db[32];
        std::snprintf(db, sizeof db, "%+.0f dB", static_cast<double>(Tascam::faderDb(v)));
        widgets::textLeft(ImVec2(t0.x + Theme::px(10), ty + Theme::px(44)), ImVec2(t1.x, ty + Theme::px(64)), db, Theme::px(13), label);
        ty += Theme::px(70);
    }
    if (present) {   // its meters: the master, L and R
        for (int s = 0; s < 2; ++s) {
            const float v = std::sqrt(std::clamp(tascam->meter(16 + s), 0.0f, 1.0f));
            const float y = ty + static_cast<float>(s) * Theme::px(14);
            dl->AddRectFilled(ImVec2(t0.x + Theme::px(10), y), ImVec2(t1.x - Theme::px(10), y + Theme::px(10)), Theme::ink(Theme::idleAlpha), Theme::px(2));
            dl->AddRectFilled(ImVec2(t0.x + Theme::px(10), y), ImVec2(t0.x + Theme::px(10) + v * (midW - Theme::px(20)), y + Theme::px(10)), hue(2), Theme::px(2));
        }
    }

    // --- the strips and buses, scrolled, each its jack and where it goes ----------------------
    struct Cable { ImVec2 a, b; ImU32 c; bool thin; };
    std::vector<Cable> cables;
    std::vector<int> sources;
    for (int t = 0; t < ChannelMixer::trackCount; ++t)
        if (stripShown(t)) sources.push_back(t);
    for (int b = 0; b < ChannelMixer::busCount; ++b) sources.push_back(ChannelMixer::trackCount + b);
    const float rowH = Theme::px(34);
    const float listH = size.y;
    const float contentH = rowH * static_cast<float>(sources.size());
    // scrolled by dragging the list or the wheel
    ImGui::SetCursorScreenPos(pos);
    ImGui::InvisibleButton("audiolist", ImVec2(leftW - jr * 3.0f, listH));   // clear of the jacks
    if (ImGui::IsItemActive() && !dragging) scroll[0] -= ImGui::GetIO().MouseDelta.y;
    if (ImGui::IsItemHovered()) scroll[0] -= ImGui::GetIO().MouseWheel * rowH * 2.0f;
    scroll[0] = std::clamp(scroll[0], 0.0f, std::max(0.0f, contentH - listH));
    dl->PushClipRect(pos, ImVec2(pos.x + leftW + jr * 2.0f, pos.y + listH), true);
    for (std::size_t i = 0; i < sources.size(); ++i) {
        const int s = sources[i];
        const float y = pos.y + static_cast<float>(i) * rowH - scroll[0];
        if (y + rowH < pos.y || y > pos.y + listH) continue;
        const bool isBus = s >= ChannelMixer::trackCount;
        const std::string owner = isBus ? busOwner(s - ChannelMixer::trackCount) : mixerTrackOwner(s);
        const std::string name = isBus ? std::string("BUS ") + static_cast<char>('A' + s - ChannelMixer::trackCount) : ChannelMixer::trackName(s);
        dl->AddRectFilled(ImVec2(pos.x, y + Theme::px(2)), ImVec2(pos.x + leftW - jr * 2.0f, y + rowH - Theme::px(2)), box, Theme::px(5));
        widgets::textLeft(ImVec2(pos.x + Theme::px(10), y), ImVec2(pos.x + leftW * 0.5f, y + rowH), name.c_str(), Theme::px(15), text);
        const Parameter* out = p(owner + ".out");
        const int code = out ? out->intValue() : 0;
        widgets::textLeft(ImVec2(pos.x + leftW * 0.5f, y), ImVec2(pos.x + leftW - jr * 3.0f, y + rowH), ChannelMixer::outName(code), Theme::px(12),
                          code == 0 ? label : hue(code));
        const ImVec2 at(pos.x + leftW - jr, y + rowH * 0.5f);
        jack(at, jr, kStrip, s, true, code == 0 ? Theme::ink(0.5f) : hue(code));
        if (code >= 1 && code <= ChannelMixer::maxOutputs) cables.push_back({at, singleAt[code - 1], hue(code), false});
        else if (code > ChannelMixer::maxOutputs) cables.push_back({at, pairAt[code - ChannelMixer::maxOutputs - 1], hue(code), false});
    }
    dl->PopClipRect();
    if (contentH > listH) {   // the scroll's place
        const float barH = listH * listH / contentH, barY = pos.y + scroll[0] / contentH * listH;
        dl->AddRectFilled(ImVec2(pos.x - Theme::px(5), barY), ImVec2(pos.x - Theme::px(2), barY + barH), Theme::ink(0.3f), Theme::px(2));
    }

    // the MASTER's and the hardware mix's cables, then the strips'
    cables.push_back({mainAt, pairAt[std::clamp(mainPair, 0, 3)], hue(2), false});
    if (phonesMaster && mainPair != 0) cables.push_back({mainAt, pairAt[0], hue(5), true});   // and on the phones
    for (int o = 0; o < Tascam::outputs; ++o)
        if (const Parameter* r = p("tascam.route." + std::to_string(o + 1)); r && r->intValue() <= 1)
            cables.push_back({hwAt[r->intValue()], singleAt[o], hue(6), false});
    for (const Cable& c : cables) cable(c.a, c.b, c.c, c.thin);
}

void RoutingView::drawMonitor(ImVec2 pos, ImVec2 size)
{
    // the hardware mix: sixteen channels, each its meter, MON LEVEL, PAN and MUTE, as the
    // interface mixes them - no delay, straight to the outputs set to MIX L / MIX R
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImU32 box = Theme::ink(0.10f), text = Theme::ink(Theme::textAlpha), label = Theme::ink(Theme::labelAlpha);
    const float headH = Theme::px(44), gap = Theme::px(6);
    widgets::textLeft(ImVec2(pos.x, pos.y), ImVec2(pos.x + size.x * 0.6f, pos.y + headH),
                      "TASCAM MONITOR MIXER  -  the hardware mix, heard on the outputs set to MIX L / MIX R", Theme::px(16), text);
    ImGui::SetCursorScreenPos(ImVec2(pos.x + size.x - Theme::px(120), pos.y));
    if (widgets::button("monclose", "CLOSE", ImVec2(Theme::px(120), Theme::px(40)))) monitorOpen = false;
    const float top = pos.y + headH + gap, stripW = (size.x - gap * 17.0f) / 17.0f, stripH = size.y - headH - gap;
    // a vertical fader over a parameter's range, dragged
    const auto fader = [&](const char* id, Parameter* q, float x, float y, float w, float h) {
        if (!q) return;
        const float lo = q->min(), hi = q->max();
        float t = (q->value() - lo) / std::max(1e-6f, hi - lo);
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        ImGui::InvisibleButton(id, ImVec2(w, h));
        if (ImGui::IsItemActive()) {
            t = std::clamp(t - ImGui::GetIO().MouseDelta.y / h, 0.0f, 1.0f);
            q->set(std::round(lo + t * (hi - lo)));
        }
        const float cx = x + w * 0.5f;
        dl->AddRectFilled(ImVec2(cx - Theme::px(3), y), ImVec2(cx + Theme::px(3), y + h), Theme::ink(0.25f), Theme::px(2));
        const float ky = y + (1.0f - t) * h;
        dl->AddRectFilled(ImVec2(x + w * 0.15f, ky - Theme::px(9)), ImVec2(x + w * 0.85f, ky + Theme::px(9)), Theme::ink(0.75f), Theme::px(3));
        dl->AddLine(ImVec2(x + w * 0.15f, ky), ImVec2(x + w * 0.85f, ky), Theme::background(), Theme::px(2));
    };
    const auto strip = [&](int c, float x) {   // c: 0 - 15, or 16 the hardware mix's master
        const bool master = c == 16;
        const std::string q = master ? "tascam." : "in." + std::to_string(c + 1) + ".hw.";
        dl->AddRectFilled(ImVec2(x, top), ImVec2(x + stripW, top + stripH), box, Theme::px(6));
        char name[16];
        std::snprintf(name, sizeof name, master ? "MIX" : "IN %d", c + 1);
        widgets::textCentered(ImVec2(x, top + Theme::px(4)), ImVec2(x + stripW, top + Theme::px(26)), name, Theme::px(15), text);
        ImGui::PushID(c + 4000);
        float y = top + Theme::px(30);
        // MUTE
        if (Parameter* m = p(q + (master ? "mastermute" : "mute"))) {
            ImGui::SetCursorScreenPos(ImVec2(x + Theme::px(4), y));
            if (widgets::button("mute", "MUTE", ImVec2(stripW - Theme::px(8), Theme::px(34)), m->boolValue())) m->set(m->boolValue() ? 0.0f : 1.0f);
            y += Theme::px(40);
        }
        // PAN, a horizontal drag
        if (!master)
            if (Parameter* pan = p(q + "pan")) {
                const float w = stripW - Theme::px(8);
                ImGui::SetCursorScreenPos(ImVec2(x + Theme::px(4), y));
                ImGui::InvisibleButton("pan", ImVec2(w, Theme::px(30)));
                if (ImGui::IsItemActive()) pan->set(std::round(std::clamp(pan->value() + ImGui::GetIO().MouseDelta.x * 255.0f / w, 0.0f, 255.0f)));
                if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) pan->set(127.0f);
                const float t = pan->value() / 255.0f;
                dl->AddRectFilled(ImVec2(x + Theme::px(4), y + Theme::px(12)), ImVec2(x + Theme::px(4) + w, y + Theme::px(18)), Theme::ink(0.25f), Theme::px(2));
                dl->AddCircleFilled(ImVec2(x + Theme::px(4) + t * w, y + Theme::px(15)), Theme::px(9), Theme::ink(0.75f), 16);
                const int v = pan->intValue();
                char pt[12];
                std::snprintf(pt, sizeof pt, v == 127 ? "C" : (v < 127 ? "L%d" : "R%d"), std::abs(v - 127));
                widgets::textCentered(ImVec2(x, y + Theme::px(30)), ImVec2(x + stripW, y + Theme::px(48)), pt, Theme::px(12), label);
                y += Theme::px(54);
            }
        // the meter and the fader side by side
        const float fy = y, fh = top + stripH - Theme::px(40) - fy;
        const float level = tascam && tascam->present() ? std::sqrt(std::clamp(tascam->meter(master ? 16 : c), 0.0f, 1.0f)) : 0.0f;
        const float mx = x + Theme::px(6), mw = Theme::px(8);
        dl->AddRectFilled(ImVec2(mx, fy), ImVec2(mx + mw, fy + fh), Theme::ink(Theme::idleAlpha), Theme::px(2));
        dl->AddRectFilled(ImVec2(mx, fy + (1.0f - level) * fh), ImVec2(mx + mw, fy + fh), level > 0.9f ? hue(0) : hue(2), Theme::px(2));
        Parameter* lv = p(q + (master ? "master" : "fader"));
        fader("fader", lv, mx + mw + Theme::px(2), fy, stripW - mw - Theme::px(14), fh);
        if (lv) {
            char db[16];
            std::snprintf(db, sizeof db, "%+.0f dB", static_cast<double>(Tascam::faderDb(lv->intValue())));
            widgets::textCentered(ImVec2(x, top + stripH - Theme::px(36)), ImVec2(x + stripW, top + stripH - Theme::px(6)), db, Theme::px(13), text);
        }
        ImGui::PopID();
    };
    for (int c = 0; c < 16; ++c) strip(c, pos.x + static_cast<float>(c) * (stripW + gap));
    strip(16, pos.x + 16.0f * (stripW + gap));
}

void RoutingView::drawMidi(ImVec2 pos, ImVec2 size)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float gap = Theme::px(6), jr = Theme::px(11);
    const float leftW = size.x * 0.36f, destX = pos.x + size.x * 0.66f, destW = size.x * 0.34f;
    const ImU32 box = Theme::ink(0.10f), text = Theme::ink(Theme::textAlpha), label = Theme::ink(Theme::labelAlpha);
    if (++portsAge > 120) {   // the ports, read again every couple of seconds
        portsAge = 0;
        midiPorts = thru.ports();
        thru.refresh();
    }

    // --- the destinations ------------------------------------------------------------------------
    std::vector<int> dests = MidiHub::outputChoices(0);
    dests.erase(std::remove(dests.begin(), dests.end(), static_cast<int>(MidiHub::off)), dests.end());
    std::vector<ImVec2> destAt(static_cast<std::size_t>(MidiHub::allDestinations), ImVec2(0, 0));
    const float dRow = std::min(Theme::px(46), (size.y - gap) / static_cast<float>(std::max<std::size_t>(1, dests.size())));
    for (std::size_t i = 0; i < dests.size(); ++i) {
        const float y = pos.y + static_cast<float>(i) * dRow;
        dl->AddRectFilled(ImVec2(destX, y + Theme::px(2)), ImVec2(destX + destW, y + dRow - Theme::px(2)), box, Theme::px(5));
        const ImVec2 at(destX + Theme::px(20), y + dRow * 0.5f);
        if (dests[i] >= 0 && dests[i] < MidiHub::allDestinations) destAt[static_cast<std::size_t>(dests[i])] = at;
        jack(at, jr, kMidiDest, dests[i], false, hue(dests[i]));
        widgets::textLeft(ImVec2(destX + Theme::px(40), y), ImVec2(destX + destW, y + dRow), MidiHub::destinationName(dests[i]), Theme::px(15), text);
    }

    // --- the sources: the MIDI inputs, then the tracks, the 303s, the ROLL's voices -------------
    struct Source { std::string title, id; bool ext; };
    std::vector<Source> sources;
    for (const std::string& port : midiPorts) sources.push_back({"IN  " + port, port, true});
    for (int t = 0; t < Sequencer::poolSize; ++t)
        if (stripShown(t) && p("track." + std::to_string(t) + ".midi.dest")) sources.push_back({ChannelMixer::trackName(t), "track." + std::to_string(t) + ".midi", false});
    for (int v = 0; v < 4; ++v) sources.push_back({"303-" + std::to_string(v + 1), "tb303." + std::to_string(v + 1) + ".midi", false});
    for (int v = 0; v < SynthPlayer::voiceCount; ++v) sources.push_back({"ROLL V" + std::to_string(v + 1), "synth.v" + std::to_string(v + 1) + ".midi", false});

    const float rowH = Theme::px(38), listH = size.y, contentH = rowH * static_cast<float>(sources.size());
    ImGui::SetCursorScreenPos(pos);
    ImGui::InvisibleButton("midilist", ImVec2(leftW - Theme::px(120), listH));
    if (ImGui::IsItemActive() && !dragging) scroll[1] -= ImGui::GetIO().MouseDelta.y;
    if (ImGui::IsItemHovered()) scroll[1] -= ImGui::GetIO().MouseWheel * rowH * 2.0f;
    scroll[1] = std::clamp(scroll[1], 0.0f, std::max(0.0f, contentH - listH));
    struct Cable { ImVec2 a, b; ImU32 c; };
    std::vector<Cable> cables;
    dl->PushClipRect(pos, ImVec2(pos.x + leftW + jr * 2.0f, pos.y + listH), true);
    for (std::size_t i = 0; i < sources.size(); ++i) {
        const Source& s = sources[i];
        const float y = pos.y + static_cast<float>(i) * rowH - scroll[1];
        if (y + rowH < pos.y || y > pos.y + listH) continue;
        dl->AddRectFilled(ImVec2(pos.x, y + Theme::px(2)), ImVec2(pos.x + leftW - jr * 2.0f, y + rowH - Theme::px(2)), box, Theme::px(5));
        widgets::textLeft(ImVec2(pos.x + Theme::px(10), y), ImVec2(pos.x + leftW - Theme::px(150), y + rowH), s.title.c_str(), Theme::px(14),
                          s.ext ? hue(3) : text);
        int dest = 0;
        if (s.ext) {
            dest = thru.destination(s.id);
            widgets::textLeft(ImVec2(pos.x + leftW - Theme::px(140), y), ImVec2(pos.x + leftW - jr * 2.5f, y + rowH), "THRU", Theme::px(12), label);
        } else {
            if (const Parameter* d = p(s.id + ".dest")) dest = d->intValue();
            if (Parameter* ch = p(s.id + ".channel")) {   // its channel, beside its jack
                int c = ch->intValue();
                ImGui::SetCursorScreenPos(ImVec2(pos.x + leftW - Theme::px(140), y + Theme::px(4)));
                ImGui::PushID(s.id.c_str());
                if (widgets::choiceRange("ch", "CHANNEL", c, 1, 16, "CH %d", ImVec2(Theme::px(100), rowH - Theme::px(8)))) ch->set(static_cast<float>(c));
                ImGui::PopID();
            }
        }
        const ImVec2 at(pos.x + leftW - jr, y + rowH * 0.5f);
        jack(at, jr, s.ext ? kMidiExt : kMidiSource, static_cast<int>(i), true, dest > 0 ? hue(dest) : Theme::ink(0.5f), s.id);
        if (dest > 0 && dest < MidiHub::allDestinations && destAt[static_cast<std::size_t>(dest)].x > 0.0f)
            cables.push_back({at, destAt[static_cast<std::size_t>(dest)], hue(dest)});
    }
    dl->PopClipRect();
    for (const Cable& c : cables) cable(c.a, c.b, c.c);
    widgets::textLeft(ImVec2(pos.x + leftW + Theme::px(20), pos.y + size.y - Theme::px(60)), ImVec2(destX - Theme::px(10), pos.y + size.y),
                      "the 1601s and the SCHALTWERK choose their targets on their own pages", Theme::px(12), label);
}
