#include "RoutingView.hpp"

#include "ChannelMixer.hpp"
#include "AUDIO/Effects.hpp"
#include "AUDIO/Engine.hpp"
#include "ExternalInserts.hpp"
#include "MixerView.hpp"
#include "MIDI/MidiHub.hpp"
#include "MIDI/MidiThru.hpp"
#include "NOTES/NoteSources.hpp"
#include "CORE/Parameters.hpp"
#include "ROLL/SynthPlayer.hpp"
#include "Tascam.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

/// @file RoutingView.cpp
/// @brief The patch bay: jacks, cables and what each patch sets. See RoutingView.hpp.

namespace {
// what a jack is
enum Kind : int {
    kStrip,        ///< a strip's or bus's output (index: mixer track, or trackCount + bus)
    kMasterIn,     ///< the MASTER, as a strip's destination
    kMain,         ///< the MASTER's output (MAIN)
    kHw,           ///< the hardware mix's L (0) or R (1)
    kOutPair,      ///< an output pair's stereo jack (index: 0 - 3)
    kOutSingle,    ///< one output (index: 0 - 7)
    kMxrPair,      ///< a pair of the twonk mixer's channels (index: 0 - 7)
    kMxrSingle,    ///< one of them (index: 0 - 15)
    kMidiExt,      ///< a MIDI input port (name)
    kMidiSource,   ///< a sequencing source (name: its parameter's prefix, "track.3.midi")
    kMidiDest,     ///< a MIDI destination (index: the hub's, or a noteroutes::Place past them)
    kLane,         ///< a NOTES sequencer's lane (index: its lane, name: the sequencer's)
    kFxSide,       ///< an effect's sidechain (name: its values' prefix, "track.2.fx1.tb")
    kFxSend,       ///< an EXTERNAL's way out (name: "track.2.fx1")
    kFxReturn,     ///< and back in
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

const char* placeName(int place)
{
    switch (place) {
    case noteroutes::acid303: return "303";
    case noteroutes::samplers: return "SAMPLERS";
    case noteroutes::drums: return "DRUMS";
    default: return MidiHub::destinationName(place);
    }
}

std::string busOwner(int b) { return std::string("bus.") + static_cast<char>('a' + b); }
}  // namespace

RoutingView::RoutingView(Parameters& ps, MidiThru& t, std::function<bool(int)> shown, std::function<std::string(int)> name)
    : params(ps), thru(t), stripShown(std::move(shown)), stripName(std::move(name))
{
    if (std::getenv("TWONK_ROUTING_MIDI")) page = 1;   // open on MIDI (screenshots)
    if (std::getenv("TWONK_ROUTING_MONITOR")) monitorOpen = true;   // open on the monitor mixer (screenshots)
}

Parameter* RoutingView::p(const std::string& id) const { return params.find(id); }

void RoutingView::draw(ImVec2 pos, ImVec2 size)
{
    jacks.clear();
    cables.clear();
    const float pad = Theme::px(6), rowH = Theme::px(30), w = Theme::px(120);
    static constexpr const char* names[2] = {"AUDIO", "MIDI"};
    for (int k = 0; k < 2; ++k) {
        ImGui::SetCursorScreenPos(ImVec2(pos.x + pad + static_cast<float>(k) * (w + pad), pos.y + pad));
        ImGui::PushID(9300 + k);
        if (widgets::button("page", names[k], ImVec2(w, rowH), page == k)) page = k;
        ImGui::PopID();
    }
    widgets::textLeft(ImVec2(pos.x + 2.0f * (w + pad) + Theme::px(16), pos.y + pad), ImVec2(pos.x + size.x, pos.y + pad + rowH),
                      "drag from a jack to a jack to patch  -  tap a jack to unpatch it", Theme::px(14),
                      Theme::ink(Theme::labelAlpha));
    const float top = rowH + pad * 2.0f;
    const ImVec2 at(pos.x + pad, pos.y + top), room(size.x - 2.0f * pad, size.y - top - pad);
    if (page == 0 && monitorOpen) drawMonitor(at, room);
    else if (page == 0) drawAudio(at, room);
    else drawMidi(at, room);

    for (const Cable& c : cables) cable(c.a, c.b, c.c, c.thin);

    // a cable being pulled out: a ring round every jack it goes to; then where it lands
    if (dragging)
        for (const Jack& j : jacks)
            if (accepts(dragFrom, j) || accepts(j, dragFrom)) ImGui::GetWindowDrawList()->AddCircle(j.at, j.r * 1.5f, Theme::accent(0.9f), 24, Theme::px(2.5f));
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    if (dragging) cable(dragFrom.at, mouse, Theme::accent(0.9f));
    if (dragging && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        dragging = false;
        const float moved = std::hypot(mouse.x - pressAt.x, mouse.y - pressAt.y);
        if (moved < Theme::px(10)) tap(dragFrom);
        else if (const Jack* to = jackAt(mouse, false)) drop(dragFrom, *to);
    }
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

namespace {
/// @brief "track.2.fx1.tb": the slot, and its cell's key.
std::pair<std::string, std::string> slotAndKey(const std::string& name)
{
    const std::size_t dot = name.rfind('.');
    return {name.substr(0, dot), name.substr(dot + 1)};
}
}  // namespace

NoteSource* RoutingView::lane(const Jack& j, int& lane) const
{
    lane = j.index;
    if (notes)
        for (const auto& s : notes->all())
            if (s->owner() == j.name) return s.get();
    return nullptr;
}

int RoutingView::trackOf(const std::string& prefix) const
{
    const std::string owner = prefix.substr(0, prefix.rfind(".fx"));
    for (int t = 0; t < ChannelMixer::trackCount; ++t)
        if (mixerTrackOwner(t) == owner) return t;
    return -1;
}

std::string RoutingView::slotName(const std::string& prefix) const
{
    const std::size_t at = prefix.rfind(".fx");
    const std::string owner = prefix.substr(0, at), insert = "  -  INSERT " + prefix.substr(at + 3);
    if (owner.rfind("bus.", 0) == 0) return std::string("BUS ") + static_cast<char>(std::toupper(static_cast<unsigned char>(owner.back()))) + insert;
    if (const int t = trackOf(prefix); t >= 0) return (stripName ? stripName(t) : ChannelMixer::trackName(t)) + insert;
    return (owner == "input" ? "INPUT" : "MASTER") + insert;
}

void RoutingView::tell(const std::string& prefix, const std::string& key, bool side, bool on)
{
    const auto set = [&](const char* id, float v) {
        Parameter* q = p(prefix + "." + key + "." + id);
        if (q) q->set(v);
        return q != nullptr;
    };
    if (side) {   // the detector's INTERNAL / EXTERNAL, the PS-101's ENV FROM
        if (!set("sidechain", on ? 1.0f : 0.0f)) set("envfrom", on ? 1.0f : 0.0f);
    } else if (on) {   // the VACMOD's APC played; the resonator, unless one of its two is on already
        const Parameter* pitch = p(prefix + "." + key + ".midi.pitch");
        const Parameter* strum = p(prefix + "." + key + ".midi.strum");
        if (!set("midi", 1.0f) && pitch && strum && !pitch->boolValue() && !strum->boolValue()) set("midi.pitch", 1.0f), set("midi.strum", 1.0f);
    }
}

void RoutingView::tap(const Jack& j)
{
    const auto clear = [this](const std::string& id) {
        if (Parameter* q = p(id)) q->set(0.0f);
    };
    switch (j.kind) {
    case kStrip: clear((j.index < ChannelMixer::trackCount ? mixerTrackOwner(j.index) : busOwner(j.index - ChannelMixer::trackCount)) + ".out"); break;   // back to the MASTER
    case kMain: clear("out.mixermaster"); break;   // off the twonk mixer
    case kMidiExt: thru.patch(j.name, 0); break;
    case kMidiSource: clear(j.name + ".dest"); break;
    case kLane: {
        int l = 0;
        if (NoteSource* s = lane(j, l)) s->setRoute(l, {});
        break;
    }
    case kFxSide: {
        clear(j.name + ".sc.track");
        const auto [slot, key] = slotAndKey(j.name);
        tell(slot, key, true, false);
        break;
    }
    case kFxSend: clear(j.name + ".ext.send"); break;
    case kFxReturn: clear(j.name + ".ext.return"); break;
    default: break;
    }
}

bool RoutingView::accepts(const Jack& from, const Jack& to) const
{
    const bool output = to.kind == kOutSingle || to.kind == kOutPair || to.kind == kMxrSingle || to.kind == kMxrPair;
    switch (from.kind) {
    case kStrip:
        if (to.kind == kFxSide) return from.index < ChannelMixer::trackCount;   // a bus is not one of the tracks tapped
        if (to.kind == kFxReturn) return ChannelMixer::isInputTrack(from.index) || ChannelMixer::isMxrTrack(from.index);
        return output || to.kind == kMasterIn;
    case kFxSend: return output;
    case kMain: return to.kind == kOutPair || to.kind == kMxrPair;
    case kHw: return to.kind == kOutSingle;
    case kMidiExt:
    case kMidiSource: return to.kind == kMidiDest && to.index < MidiHub::allDestinations;
    case kLane: {
        if (to.kind != kMidiDest || noteroutes::units(to.index) == 0) return false;
        const bool hive = from.name.rfind(NoteSource::kindWord(NoteSource::hive), 0) == 0;
        return hive || (to.index != noteroutes::samplers && to.index != noteroutes::drums);
    }
    default: return false;
    }
}

void RoutingView::drop(const Jack& from, const Jack& to)
{
    if (accepts(from, to)) patch(from, to);
    else if (accepts(to, from)) patch(to, from);   // pulled from the other end
}

void RoutingView::patch(const Jack& from, const Jack& to)
{
    // an output's code, as a strip's ".out" and an EXTERNAL's SEND have it
    const int code = to.kind == kOutSingle    ? 1 + to.index
                     : to.kind == kOutPair    ? 1 + ChannelMixer::maxOutputs + to.index
                     : to.kind == kMxrSingle  ? ChannelMixer::mxrCode + to.index
                     : to.kind == kMxrPair    ? ChannelMixer::mxrPairCode + to.index
                                              : 0;
    const auto set = [this](const std::string& id, int v) {
        if (Parameter* q = p(id)) q->set(static_cast<float>(v));
    };
    switch (from.kind) {
    case kStrip:
        if (to.kind == kFxSide) {
            set(to.name + ".sc.track", from.index + 1);
            const auto [slot, key] = slotAndKey(to.name);
            tell(slot, key, true, true);
        } else if (to.kind == kFxReturn) {   // a channel, or a linked pair
            const int input = ChannelMixer::inputOf(from.index);
            bool stereo = false;
            if (engine) engine->inputStrip(input, stereo);
            const int side = input % external::deviceInputs, base = input < external::deviceInputs ? 1 : 1 + external::deviceInputs * 3 / 2;
            set(to.name + ".ext.return", stereo ? base + external::deviceInputs + side / 2 : base + side);
        } else {
            set((from.index < ChannelMixer::trackCount ? mixerTrackOwner(from.index) : busOwner(from.index - ChannelMixer::trackCount)) + ".out", code);
        }
        break;
    case kFxSend: set(from.name + ".ext.send", code); break;
    case kMain:
        if (to.kind == kOutPair) set("out.main", to.index);
        else set("out.mixermaster", 1 + to.index);   // on the twonk mixer as well
        break;
    case kHw: set("tascam.route." + std::to_string(to.index + 1), from.index); break;
    case kMidiExt: thru.patch(from.name, to.index); break;
    case kMidiSource: set(from.name + ".dest", to.index); break;
    case kLane: {
        int l = 0;
        if (NoteSource* s = lane(from, l))
            if (s->route(l).place != to.index) s->setRoute(l, {to.index, 0});   // the voice beside the lane, from the first
        break;
    }
    default: break;
    }
    if (to.kind == kMidiDest && MidiHub::isFx(to.index) && rack)   // an effect played from now on
        for (const CellRack::Port& e : rack->ports())
            if (e.line && e.line->intValue() - 1 == to.index - MidiHub::fxOut) tell(e.prefix, e.key, false, true);
}

void RoutingView::scrolled(const char* id, int which, ImVec2 pos, float grab, float height, float content, float row)
{
    float& at = scroll[which];
    ImGui::SetCursorScreenPos(pos);
    ImGui::SetNextItemAllowOverlap();
    ImGui::InvisibleButton(id, ImVec2(grab, height));
    if (ImGui::IsItemActive() && !dragging) at -= ImGui::GetIO().MouseDelta.y;
    if (ImGui::IsItemHovered()) at -= ImGui::GetIO().MouseWheel * row * 2.0f;
    at = std::clamp(at, 0.0f, std::max(0.0f, content - height));
    if (content > height) {   // the scroll's place
        const float barH = height * height / content, barY = pos.y + at / content * height;
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(pos.x - Theme::px(5), barY), ImVec2(pos.x - Theme::px(2), barY + barH), Theme::ink(0.3f), Theme::px(2));
    }
}

void RoutingView::drawAudioEffects(ImVec2 pos, ImVec2 size)
{
    // one row for each sidechain, one for each EXTERNAL's way out and back
    struct Row { CellRack::Port port; const ExternalInserts::Item* outside; };
    std::vector<Row> rows;
    if (rack)
        for (const CellRack::Port& e : rack->ports())
            if (e.sidechain) rows.push_back({e, nullptr});
    if (e99::now().here && e99::now().in)   // the 99€ rack's inputs: a strip into each, as into a sidechain
        for (int i = 0; i < e99::ins; ++i) {
            const std::string letter(1, e99::inLetter(i));
            if (Parameter* track = p("e99.in." + letter + ".sc.track")) rows.push_back({{CellRack::polySlot(CellRack::rack99), "e99.in", fx::none, letter, track, nullptr}, nullptr});
        }
    if (externals)
        for (const ExternalInserts::Item* item : externals->all()) rows.push_back({{0, item->prefix, fx::external, "", nullptr, nullptr}, item});
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImU32 box = Theme::ink(0.10f), edge = Theme::ink(0.35f), text = Theme::ink(Theme::textAlpha), label = Theme::ink(Theme::labelAlpha);
    const float jr = Theme::px(11), headH = Theme::px(26), sideH = Theme::px(74), outsideH = Theme::px(142), rowGap = Theme::px(8);
    widgets::textLeft(pos, ImVec2(pos.x + size.x, pos.y + headH), "EFFECTS", Theme::px(16), text);
    if (rows.empty()) {
        widgets::textLeft(ImVec2(pos.x, pos.y + headH), ImVec2(pos.x + size.x, pos.y + headH * 2.0f), "none loaded with a sidechain or a send", Theme::px(12), label);
        return;
    }
    const ImVec2 top(pos.x, pos.y + headH);
    const float height = size.y - headH;
    float content = 0.0f;
    for (const Row& r : rows) content += (r.outside ? outsideH : sideH) + rowGap;
    scrolled("audiofx", audioEffects, top, size.x, height, content, sideH);
    dl->PushClipRect(ImVec2(top.x - jr, top.y), ImVec2(top.x + size.x + jr, top.y + height), true);
    float y = top.y - scroll[audioEffects];
    // a chooser of what is there, for the jack beside it
    const auto choice = [](const char* id, const char* title, Parameter& q, const std::vector<int>& there, ImVec2 at, ImVec2 room) {
        std::vector<int> list = there;
        const int now = q.intValue();
        if (std::find(list.begin(), list.end(), now) == list.end()) list.push_back(now);
        int k = static_cast<int>(std::find(list.begin(), list.end(), now) - list.begin());
        ImGui::SetCursorScreenPos(at);
        const std::vector<std::string>& names = q.options();
        if (!widgets::choice(id, title, k, static_cast<int>(list.size()), [&](int i) { return names[static_cast<std::size_t>(list[static_cast<std::size_t>(i)])]; }, room)) return false;
        q.set(static_cast<float>(list[static_cast<std::size_t>(k)]));
        return true;
    };
    for (const Row& r : rows) {
        const float h = r.outside ? outsideH : sideH, y0 = y;
        y += h + rowGap;
        if (y0 + h < top.y || y0 > top.y + height) continue;
        dl->AddRectFilled(ImVec2(top.x, y0), ImVec2(top.x + size.x, y0 + h), box, Theme::px(8));
        dl->AddRect(ImVec2(top.x, y0), ImVec2(top.x + size.x, y0 + h), edge, Theme::px(8), Theme::px(1.5f));
        const float x0 = top.x + Theme::px(34), x1 = top.x + size.x - Theme::px(34), mid = top.x + size.x * 0.52f, rowH = Theme::px(34);
        const ExternalDevices::Device* device = r.outside ? externals->deviceIn(r.port.prefix) : nullptr;
        const bool modular = r.port.prefix == "e99.in";
        const std::string slot = modular ? "AUDIO I/O  -  IN " + std::string(1, static_cast<char>(std::toupper(static_cast<unsigned char>(r.port.key[0])))) : slotName(r.port.prefix);
        ImGui::PushID(r.port.prefix.c_str());
        ImGui::PushID(r.port.key.c_str());
        widgets::textLeft(ImVec2(x0, y0 + Theme::px(4)), ImVec2(x1, y0 + Theme::px(24)), device ? device->name.c_str() : modular ? e99::name : fx::typeInfo(r.port.type).name, Theme::px(15), text);
        widgets::textLeft(ImVec2(mid, y0 + Theme::px(4)), ImVec2(top.x + size.x, y0 + Theme::px(24)), slot.c_str(), Theme::px(12), label);
        // a jack's row: its name, the choice, its jack at the side its cable comes from
        const auto ring = [](int code) { return code > 0 ? hue(code) : Theme::ink(0.5f); };
        const auto line = [&](float at, const char* name) { widgets::textLeft(ImVec2(x0, at), ImVec2(mid, at + rowH), name, Theme::px(12), label); };
        const float width = x1 - mid + Theme::px(28);
        if (!r.outside) {
            const float at = y0 + Theme::px(32);
            line(at, modular ? "HEARS" : "SIDECHAIN FROM");
            std::vector<int> there{0};
            for (int t = 0; t < ChannelMixer::trackCount; ++t)
                if (stripShown(t)) there.push_back(t + 1);
            if (choice("side", (slot + (modular ? "  ->  HEARS" : "  ->  SIDECHAIN FROM")).c_str(), *r.port.sidechain, there, ImVec2(mid, at), ImVec2(width, rowH)))
                tell(r.port.prefix, r.port.key, true, r.port.sidechain->intValue() > 0);
            const int track = r.port.sidechain->intValue() - 1;
            const ImVec2 j(top.x + Theme::px(16), at + rowH * 0.5f);
            jack(j, jr, kFxSide, r.port.slot, true, ring(track + 1), r.port.prefix + "." + r.port.key);
            if (track >= 0 && stripAt[static_cast<std::size_t>(track)].x > 0.0f) cables.push_back({stripAt[static_cast<std::size_t>(track)], j, hue(track + 1), true});
        } else {
            Parameter& send = *r.outside->values[external::sendTo];
            Parameter& back = *r.outside->values[external::backFrom];
            const int outputs = engine ? static_cast<int>(engine->outputChannels()) : 0, inputs = engine ? engine->inputChannels() : 0;
            const bool linked = engine && engine->mixerLinked();
            std::vector<int> outs{0}, ins{0};
            for (int c = 1; c < ChannelMixer::outCodes; ++c)
                if (c >= ChannelMixer::mxrCode ? linked : c <= ChannelMixer::maxOutputs ? c <= outputs : 2 * (c - ChannelMixer::maxOutputs) <= outputs) outs.push_back(c);
            for (int c = 1; c < external::backCodes; ++c) {
                const external::Channels in = external::backChannels(c);
                if (in.left >= external::deviceInputs ? linked : in.right < inputs) ins.push_back(c);
            }
            const float a = y0 + Theme::px(30), b = a + rowH + Theme::px(4);
            line(a, "SEND TO");
            choice("send", (slotName(r.port.prefix) + "  ->  SEND TO").c_str(), send, outs, ImVec2(mid - Theme::px(28), a), ImVec2(width - Theme::px(4), rowH));
            jack(ImVec2(top.x + size.x - Theme::px(16), a + rowH * 0.5f), jr, kFxSend, 0, true, ring(send.intValue()), r.port.prefix);
            line(b, "RETURN FROM");
            choice("back", (slotName(r.port.prefix) + "  ->  RETURN FROM").c_str(), back, ins, ImVec2(mid - Theme::px(28), b), ImVec2(width + Theme::px(28), rowH));
            const ImVec2 j(top.x + Theme::px(16), b + rowH * 0.5f);
            jack(j, jr, kFxReturn, 0, true, ring(back.intValue()), r.port.prefix);
            if (const external::Channels in = external::backChannels(back.intValue()); in.left >= 0) {
                const std::size_t strip = static_cast<std::size_t>(in.left < external::deviceInputs ? ChannelMixer::inputTrack(in.left) : ChannelMixer::mxrTrack(in.left - external::deviceInputs));
                if (stripAt[strip].x > 0.0f) cables.push_back({stripAt[strip], j, hue(back.intValue()), true});
            }
            // what keeps it from sounding, as its own panel says
            if (const std::string other = externals->clash(*r.outside); !other.empty())
                widgets::textLeft(ImVec2(x0, b + rowH), ImVec2(x1, y0 + h), ("SHARED WITH " + slotName(other)).c_str(), Theme::px(12), IM_COL32(232, 150, 40, 255));
        }
        ImGui::PopID();
        ImGui::PopID();
    }
    dl->PopClipRect();
}

void RoutingView::drawAudio(ImVec2 pos, ImVec2 size)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float gap = Theme::px(8), jr = Theme::px(11);
    const float leftW = size.x * 0.21f, fxX = pos.x + size.x * 0.255f, fxW = size.x * 0.235f;
    const float midX = pos.x + size.x * 0.53f, midW = size.x * 0.205f;
    const float outX = pos.x + size.x * 0.765f, outW = size.x * 0.235f;
    const ImU32 box = Theme::ink(0.10f), edge = Theme::ink(0.35f);
    const ImU32 text = Theme::ink(Theme::textAlpha), label = Theme::ink(Theme::labelAlpha);

    // --- the outputs, first: everything else points at them ---------------------------------
    ImVec2 pairAt[4], singleAt[8];
    const Parameter* mainP = p("out.main");
    Parameter* phonesP = p("out.phonesmaster");
    const int mainPair = mainP ? mainP->intValue() : 0;
    const bool phonesMaster = phonesP && phonesP->boolValue();
    // the twonk mixer's channels from the core, below the interface's outputs while it is linked
    const bool mxrHere = engine && engine->mixerLinked();
    const float mxrH = mxrHere ? Theme::px(190) : 0.0f;
    const float pairH = (size.y - mxrH - (mxrHere ? 4.0f : 3.0f) * gap) / 4.0f;
    ImVec2 mxrPairAt[ChannelMixer::mxrOutputs / 2], mxrSingleAt[ChannelMixer::mxrOutputs];
    if (mxrHere) {
        const float y0 = pos.y + size.y - mxrH, head = Theme::px(28);
        dl->AddRectFilled(ImVec2(outX, y0), ImVec2(outX + outW, y0 + mxrH), box, Theme::px(8));
        dl->AddRect(ImVec2(outX, y0), ImVec2(outX + outW, y0 + mxrH), edge, Theme::px(8), Theme::px(1.5f));
        widgets::textLeft(ImVec2(outX + Theme::px(10), y0 + Theme::px(4)), ImVec2(outX + outW, y0 + head), "TWONK MIXER  (its strips 17 - 32)", Theme::px(15), text);
        const float cw = outW / 4.0f, ch = (mxrH - head - Theme::px(4)) / 2.0f, mr = jr * 0.82f;
        for (int k = 0; k < ChannelMixer::mxrOutputs / 2; ++k) {
            const float cx = outX + static_cast<float>(k % 4) * cw, cy = y0 + head + static_cast<float>(k / 4) * ch;
            char n[16];
            std::snprintf(n, sizeof n, "%d / %d", 2 * k + 1, 2 * k + 2);
            widgets::textCentered(ImVec2(cx, cy), ImVec2(cx + cw, cy + Theme::px(18)), n, Theme::px(13), text);
            mxrPairAt[k] = ImVec2(cx + cw * 0.5f, cy + Theme::px(31));
            jack(mxrPairAt[k], mr * 1.15f, kMxrPair, k, false, IM_COL32(230, 230, 236, 255));
            for (int s = 0; s < 2; ++s) {
                mxrSingleAt[2 * k + s] = ImVec2(cx + cw * (s == 0 ? 0.27f : 0.73f), cy + Theme::px(58));
                jack(mxrSingleAt[2 * k + s], mr, kMxrSingle, 2 * k + s, false, IM_COL32(190, 190, 200, 255));
            }
        }
    }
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
                // what it plays now: the core's channel as sent, or the hardware mix's meter
                {
                    float now = 0.0f;
                    if (choice == 0 && engine) now = engine->outputPeak(o);
                    else if (choice != 0 && tascam && tascam->present()) now = tascam->meter(16 + choice - 1);
                    float& shown = outShown[o];
                    shown = now > shown ? now : shown * 0.92f;
                    const float db = 20.0f * std::log10(shown + 1e-9f);
                    const float f = std::clamp((db + 60.0f) / 60.0f, 0.0f, 1.0f);
                    const float mx0 = singleAt[o].x + Theme::px(60), mx1 = outX + outW - Theme::px(10);
                    const float my = y + Theme::px(17);
                    dl->AddRectFilled(ImVec2(mx0, my), ImVec2(mx1, my + Theme::px(6)), Theme::ink(Theme::idleAlpha), Theme::px(2));
                    const ImU32 lit = choice != 0 ? IM_COL32(60, 196, 204, 255) : db > -1.0f ? IM_COL32(255, 70, 50, 255) : IM_COL32(236, 112, 70, 255);
                    if (f > 0.0f) dl->AddRectFilled(ImVec2(mx0, my), ImVec2(mx0 + f * (mx1 - mx0), my + Theme::px(6)), lit, Theme::px(2));
                }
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
    if (const Parameter* mv = p("tascam.mon")) {   // the hardware mix's level: its fader is the MONITOR MIXER's HW MIX
        char db[64];
        if (mv->value() <= mv->min() + 0.05f) std::snprintf(db, sizeof db, "HW MIX LEVEL  OFF");
        else std::snprintf(db, sizeof db, "HW MIX LEVEL  %+.1f dB", static_cast<double>(mv->value()));
        widgets::textLeft(ImVec2(t0.x + Theme::px(10), ty), ImVec2(t1.x, ty + Theme::px(24)), db, Theme::px(15), text);
        widgets::textLeft(ImVec2(t0.x + Theme::px(10), ty + Theme::px(24)), ImVec2(t1.x, ty + Theme::px(44)), "(its fader: MONITOR MIXER)", Theme::px(12), label);
        ty += Theme::px(52);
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
    stripAt.assign(static_cast<std::size_t>(ChannelMixer::trackCount + ChannelMixer::busCount), ImVec2(0.0f, 0.0f));
    std::vector<int> sources;
    for (int t = 0; t < ChannelMixer::trackCount; ++t)
        if (stripShown(t)) sources.push_back(t);
    for (int b = 0; b < ChannelMixer::busCount; ++b) sources.push_back(ChannelMixer::trackCount + b);
    const float rowH = Theme::px(34);
    const float listH = size.y;
    const float contentH = rowH * static_cast<float>(sources.size());
    scrolled("audiolist", strips, pos, leftW - jr * 3.0f, listH, contentH, rowH);   // clear of the jacks
    dl->PushClipRect(pos, ImVec2(pos.x + leftW + jr * 2.0f, pos.y + listH), true);
    for (std::size_t i = 0; i < sources.size(); ++i) {
        const int s = sources[i];
        const float y = pos.y + static_cast<float>(i) * rowH - scroll[strips];
        if (y + rowH < pos.y || y > pos.y + listH) continue;
        const bool isBus = s >= ChannelMixer::trackCount;
        const std::string owner = isBus ? busOwner(s - ChannelMixer::trackCount) : mixerTrackOwner(s);
        const std::string name = isBus       ? std::string("BUS ") + static_cast<char>('A' + s - ChannelMixer::trackCount)
                                 : stripName ? stripName(s)
                                             : ChannelMixer::trackName(s);
        dl->AddRectFilled(ImVec2(pos.x, y + Theme::px(2)), ImVec2(pos.x + leftW - jr * 2.0f, y + rowH - Theme::px(2)), box, Theme::px(5));
        widgets::textLeft(ImVec2(pos.x + Theme::px(10), y), ImVec2(pos.x + leftW * 0.5f, y + rowH), name.c_str(), Theme::px(15), text);
        const Parameter* out = p(owner + ".out");
        const int code = out ? out->intValue() : 0;
        widgets::textLeft(ImVec2(pos.x + leftW * 0.5f, y), ImVec2(pos.x + leftW - jr * 3.0f, y + rowH), ChannelMixer::outName(code), Theme::px(12),
                          code == 0 ? label : hue(code));
        const ImVec2 at(pos.x + leftW - jr, y + rowH * 0.5f);
        jack(at, jr, kStrip, s, true, code == 0 ? Theme::ink(0.5f) : hue(code));
        stripAt[static_cast<std::size_t>(s)] = at;
        if (code >= ChannelMixer::mxrCode) {   // to the twonk mixer: no cable while it is away
            if (mxrHere) cables.push_back({at, code < ChannelMixer::mxrPairCode ? mxrSingleAt[code - ChannelMixer::mxrCode] : mxrPairAt[code - ChannelMixer::mxrPairCode], hue(code), false});
        } else if (code >= 1 && code <= ChannelMixer::maxOutputs) cables.push_back({at, singleAt[code - 1], hue(code), false});
        else if (code > ChannelMixer::maxOutputs) cables.push_back({at, pairAt[code - ChannelMixer::maxOutputs - 1], hue(code), false});
    }
    dl->PopClipRect();
    drawAudioEffects(ImVec2(fxX, pos.y), ImVec2(fxW, size.y));
    // where the EXTERNALs send
    if (externals)
        for (const ExternalInserts::Item* item : externals->all())
            for (const Jack& j : jacks) {
                const int code = item->values[external::sendTo]->intValue();
                if (j.kind != kFxSend || j.name != item->prefix || code <= 0) continue;
                if (code < ChannelMixer::mxrCode || mxrHere)
                    cables.push_back({j.at, code >= ChannelMixer::mxrPairCode ? mxrPairAt[code - ChannelMixer::mxrPairCode] : code >= ChannelMixer::mxrCode ? mxrSingleAt[code - ChannelMixer::mxrCode]
                                            : code > ChannelMixer::maxOutputs ? pairAt[code - ChannelMixer::maxOutputs - 1] : singleAt[code - 1], hue(code), true});
            }

    // the MASTER's and the hardware mix's cables, then the strips'
    cables.push_back({mainAt, pairAt[std::clamp(mainPair, 0, 3)], hue(2), false});
    if (phonesMaster && mainPair != 0) cables.push_back({mainAt, pairAt[0], hue(5), true});   // and on the phones
    if (const Parameter* q = p("out.mixermaster"); q && q->intValue() > 0 && mxrHere) cables.push_back({mainAt, mxrPairAt[q->intValue() - 1], hue(2), true});
    for (int o = 0; o < Tascam::outputs; ++o)
        if (const Parameter* r = p("tascam.route." + std::to_string(o + 1)); r && r->intValue() <= 1)
            cables.push_back({hwAt[r->intValue()], singleAt[o], hue(6), false});
}

void RoutingView::drawMonitor(ImVec2 pos, ImVec2 size)
{
    // the hardware mix: the mixer's own console strips, in the monitor's teal
    const ImU32 text = Theme::ink(Theme::textAlpha);
    const float headH = Theme::px(44), gap = Theme::px(6);
    widgets::textLeft(ImVec2(pos.x, pos.y), ImVec2(pos.x + size.x * 0.7f, pos.y + headH),
                      "TASCAM MONITOR MIXER  -  the inputs mixed in the interface, no delay, on the outputs set to MIX L / MIX R",
                      Theme::px(16), text);
    ImGui::SetCursorScreenPos(ImVec2(pos.x + size.x - Theme::px(120), pos.y));
    if (widgets::button("monclose", "CLOSE", ImVec2(Theme::px(120), Theme::px(40)))) monitorOpen = false;
    if (mixer) mixer->drawMonitorMixer(ImVec2(pos.x, pos.y + headH + gap), ImVec2(size.x, size.y - headH - gap));
}

void RoutingView::drawMidiEffects(ImVec2 pos, ImVec2 size, std::vector<ImVec2>& destAt)
{
    std::vector<CellRack::Port> rows;
    if (rack)
        for (const CellRack::Port& e : rack->ports())
            if (e.line && e.line->intValue() > 0) rows.push_back(e);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImU32 text = Theme::ink(Theme::textAlpha), label = Theme::ink(Theme::labelAlpha);
    const float jr = Theme::px(11), headH = Theme::px(26), rowH = Theme::px(56), height = size.y - headH;
    widgets::textLeft(pos, ImVec2(pos.x + size.x, pos.y + headH), "EFFECTS", Theme::px(16), text);
    if (rows.empty()) {
        widgets::textLeft(ImVec2(pos.x, pos.y + headH), ImVec2(pos.x + size.x, pos.y + headH * 2.0f), "none loaded that takes MIDI", Theme::px(12), label);
        return;
    }
    const ImVec2 top(pos.x, pos.y + headH);
    scrolled("midifx", midiEffects, top, size.x, height, rowH * static_cast<float>(rows.size()), rowH);
    dl->PushClipRect(ImVec2(top.x - jr, top.y), ImVec2(top.x + size.x + jr, top.y + height), true);
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const float y = top.y + static_cast<float>(i) * rowH - scroll[midiEffects];
        if (y + rowH < top.y || y > top.y + height) continue;
        const int dest = MidiHub::fxOut + rows[i].line->intValue() - 1;
        dl->AddRectFilled(ImVec2(top.x, y + Theme::px(2)), ImVec2(top.x + size.x, y + rowH - Theme::px(2)), Theme::ink(0.10f), Theme::px(5));
        const ImVec2 at(top.x + Theme::px(20), y + rowH * 0.5f);
        destAt[static_cast<std::size_t>(dest)] = at;
        jack(at, jr, kMidiDest, dest, false, hue(dest));
        widgets::textLeft(ImVec2(top.x + Theme::px(40), y + Theme::px(6)), ImVec2(top.x + size.x, y + rowH * 0.55f), fx::typeInfo(rows[i].type).name, Theme::px(15), text);
        widgets::textLeft(ImVec2(top.x + Theme::px(40), y + rowH * 0.5f), ImVec2(top.x + size.x, y + rowH - Theme::px(6)), slotName(rows[i].prefix).c_str(), Theme::px(12), label);
        char line[8];
        std::snprintf(line, sizeof line, "FX %d", rows[i].line->intValue());   // as the MIDI OUT and target lists name it
        widgets::textLeft(ImVec2(top.x + size.x - Theme::px(56), y), ImVec2(top.x + size.x, y + rowH), line, Theme::px(13), label);
    }
    dl->PopClipRect();
}

void RoutingView::drawMidi(ImVec2 pos, ImVec2 size)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float jr = Theme::px(11);
    const float leftW = size.x * 0.31f, fxX = pos.x + size.x * 0.42f, fxW = size.x * 0.20f, destX = pos.x + size.x * 0.73f, destW = size.x * 0.27f;
    const ImU32 box = Theme::ink(0.10f), text = Theme::ink(Theme::textAlpha), label = Theme::ink(Theme::labelAlpha);
    if (++portsAge > 120) {   // the ports, read again every couple of seconds
        portsAge = 0;
        midiPorts = thru.ports();
        thru.refresh();
    }

    // --- the sources: the MIDI inputs, the NOTES sequencers' lanes, the tracks, the 303s, the ROLL's voices -------
    struct Source { std::string title, id; int kind, index; NoteSource* lane; int place; };
    std::vector<Source> sources;
    const auto param = [&](const std::string& title, const std::string& id) {
        const Parameter* d = p(id + ".dest");
        if (d) sources.push_back({title, id, kMidiSource, 0, nullptr, d->intValue()});
    };
    for (const std::string& port : midiPorts) sources.push_back({"IN  " + port, port, kMidiExt, 0, nullptr, thru.destination(port)});
    bool sequencers = false, hives = false, roll = false;
    if (notes)
        for (const auto& s : notes->all()) {
            roll = roll || s->kind == NoteSource::roll;
            hives = hives || s->kind == NoteSource::hive;
            for (int l = 0; l < s->lanes(); ++l) {
                if (!s->routed(l)) continue;
                sequencers = true;
                sources.push_back({s->name() + " - " + s->laneName(l), s->owner(), kLane, l, s.get(), s->route(l).place});
            }
        }
    if (roll)
        for (int v = 0; v < SynthPlayer::voiceCount; ++v) param("ROLL V" + std::to_string(v + 1), "synth.v" + std::to_string(v + 1) + ".midi");
    for (int t = 0; t < Sequencer::poolSize; ++t)
        if (stripShown(t)) param(ChannelMixer::trackName(t), "track." + std::to_string(t) + ".midi");
    for (int v = 0; v < ChannelMixer::tb303Tracks; ++v) param("303-" + std::to_string(v + 1), "tb303." + std::to_string(v + 1) + ".midi");
    if (e99::now().midiOut) param(std::string(e99::name) + " CV TO MIDI", "e99.midi");

    // --- the destinations: what is there, and what something is patched to all the same ------------------------
    std::vector<int> dests;
    for (const int d : MidiHub::outputChoices(0))
        if (d != MidiHub::off && !MidiHub::isFx(d) && (!destinationShown || destinationShown(d))) dests.push_back(d);
    if (sequencers) dests.push_back(noteroutes::acid303);
    if (hives) dests.push_back(noteroutes::samplers), dests.push_back(noteroutes::drums);
    for (const Source& s : sources)
        if (s.place != MidiHub::off && !MidiHub::isFx(s.place) && std::find(dests.begin(), dests.end(), s.place) == dests.end()) dests.push_back(s.place);
    std::vector<ImVec2> destAt(static_cast<std::size_t>(noteroutes::placeCount), ImVec2(0, 0));
    const float dRow = Theme::px(44), dContent = dRow * static_cast<float>(dests.size());
    scrolled("destlist", destinations, ImVec2(destX, pos.y), destW, size.y, dContent, dRow);
    dl->PushClipRect(ImVec2(destX - jr, pos.y), ImVec2(destX + destW, pos.y + size.y), true);
    for (std::size_t i = 0; i < dests.size(); ++i) {
        const float y = pos.y + static_cast<float>(i) * dRow - scroll[destinations];
        if (y + dRow < pos.y || y > pos.y + size.y) continue;
        dl->AddRectFilled(ImVec2(destX, y + Theme::px(2)), ImVec2(destX + destW, y + dRow - Theme::px(2)), box, Theme::px(5));
        const ImVec2 at(destX + Theme::px(20), y + dRow * 0.5f);
        if (dests[i] >= 0 && dests[i] < noteroutes::placeCount) destAt[static_cast<std::size_t>(dests[i])] = at;
        jack(at, jr, kMidiDest, dests[i], false, hue(dests[i]));
        widgets::textLeft(ImVec2(destX + Theme::px(40), y), ImVec2(destX + destW, y + dRow), placeName(dests[i]), Theme::px(15), text);
    }
    dl->PopClipRect();
    drawMidiEffects(ImVec2(fxX, pos.y), ImVec2(fxW, size.y), destAt);

    const float rowH = Theme::px(38), listH = size.y, contentH = rowH * static_cast<float>(sources.size());
    scrolled("midilist", midiSources, pos, leftW - Theme::px(170), listH, contentH, rowH);
    dl->PushClipRect(pos, ImVec2(pos.x + leftW + jr * 2.0f, pos.y + listH), true);
    for (std::size_t i = 0; i < sources.size(); ++i) {
        const Source& s = sources[i];
        const float y = pos.y + static_cast<float>(i) * rowH - scroll[midiSources];
        if (y + rowH < pos.y || y > pos.y + listH) continue;
        dl->AddRectFilled(ImVec2(pos.x, y + Theme::px(2)), ImVec2(pos.x + leftW - jr * 2.0f, y + rowH - Theme::px(2)), box, Theme::px(5));
        const float cw = Theme::px(150), cx = pos.x + leftW - Theme::px(38) - cw;
        widgets::textLeft(ImVec2(pos.x + Theme::px(10), y), ImVec2(cx, y + rowH), s.title.c_str(), Theme::px(14), s.kind == kMidiExt ? hue(3) : s.kind == kLane ? hue(4) : text);
        ImGui::PushID(static_cast<int>(i));
        ImGui::SetCursorScreenPos(ImVec2(cx, y + Theme::px(4)));
        if (s.kind == kMidiExt) {
            widgets::textLeft(ImVec2(cx, y), ImVec2(cx + cw, y + rowH), "THRU", Theme::px(12), label);
        } else if (s.kind == kLane) {   // which of the voices there it plays
            const noteroutes::Route now = s.lane->route(s.index);
            int unit = now.unit;
            const int units = noteroutes::units(now.place);
            if (units > 1 && widgets::choice("unit", (s.title + "  ->  PLAYS").c_str(), unit, units, [&](int u) { return noteroutes::unitName({now.place, u}); }, ImVec2(cw, rowH - Theme::px(8))))
                s.lane->setRoute(s.index, {now.place, unit});
        } else if (Parameter* ch = p(s.id + ".channel")) {   // its channel, beside its jack
            int c = ch->intValue();
            if (widgets::choiceRange("ch", "CHANNEL", c, 1, 16, "CH %d", ImVec2(cw, rowH - Theme::px(8)))) ch->set(static_cast<float>(c));
        }
        ImGui::PopID();
        const ImVec2 at(pos.x + leftW - jr, y + rowH * 0.5f);
        jack(at, jr, s.kind, s.index, true, s.place > 0 ? hue(s.place) : Theme::ink(0.5f), s.id);
        if (s.place > 0 && s.place < noteroutes::placeCount && destAt[static_cast<std::size_t>(s.place)].x > 0.0f)
            cables.push_back({at, destAt[static_cast<std::size_t>(s.place)], hue(s.place), false});
    }
    dl->PopClipRect();
}
