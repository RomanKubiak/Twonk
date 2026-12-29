#include "RecordStrip.hpp"

#include "NoteRecorder.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

/// @file RecordStrip.cpp
/// @brief The recording row's screen side.

namespace widgets {

namespace {
constexpr ImU32 red = IM_COL32(214, 40, 34, 255);
}

float recordStripHeight() { return Theme::px(38.0f); }

void recordCursor(ImVec2 a, ImVec2 b)
{
    const float beat = 0.55f + 0.45f * std::cos(static_cast<float>(std::fmod(ImGui::GetTime() * 2.0, 1.0)) * 6.2832f);
    ImGui::GetWindowDrawList()->AddRect(a, b, IM_COL32(230, 44, 36, static_cast<int>(120.0f + 135.0f * beat)), Theme::px(4.0f), Theme::px(3.0f));
}

void recordStrip(const std::string& owner, rec::Target& target, ImVec2 pos, ImVec2 size)
{
    rec::Recorder& r = rec::Recorder::get();
    r.run(owner, target, rec::Recorder::now());
    const rec::Mode mode = r.mode(owner);
    const float gap = Theme::px(5.0f), h = size.y, font = Theme::px(13.0f);
    const float unit = std::min(Theme::px(104.0f), (size.x - gap * 9.0f) / 11.0f);
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImGui::PushID(owner.c_str());
    ImGui::PushID("record");
    float x = pos.x;
    const auto key = [&](const char* id, const char* label, float w, bool lit, bool dead = false) {
        ImGui::SetCursorScreenPos(ImVec2(x, pos.y));
        bool tapped;
        if (lit) {   // recording is red, whatever the page's colour
            Theme::AccentScope tint(red);
            tapped = button(id, label, ImVec2(w, h), true, dead);
        } else {
            tapped = button(id, label, ImVec2(w, h), false, dead);
        }
        x += w + gap;
        return tapped;
    };
    // the lamp: it blinks while it records
    const bool on = mode != rec::off && std::fmod(ImGui::GetTime(), 0.8) < 0.5;
    d->AddCircleFilled(ImVec2(x + h * 0.4f, pos.y + h * 0.5f), h * 0.22f, on ? red : Theme::ink(mode != rec::off ? Theme::outlineAlpha : Theme::idleAlpha), 20);
    x += h * 0.8f + gap;
    textLeft(ImVec2(x, pos.y), ImVec2(x + Theme::px(34.0f), pos.y + h), "REC", font, Theme::ink(Theme::textAlpha));
    x += Theme::px(34.0f) + gap;
    if (key("step", "STEP", unit * 0.75f, mode == rec::step)) r.arm(owner, mode == rec::step ? rec::off : rec::step);
    if (key("live", "REALTIME", unit, mode == rec::live)) r.arm(owner, mode == rec::live ? rec::off : rec::live);
    if (target.lanes() > 1) {
        const bool chords = target.chords() > 2;
        const int count = std::min(r.count(), chords ? 3 : 2);
        static constexpr const char* names[] = {"ONE VOICE", "TWO VOICES", "POLY"};
        if (key("duo", names[count - 1], unit * 1.15f, count > 1 && mode != rec::off)) r.setCount(count % (chords ? 3 : 2) + 1);
        const int most = std::max(1, target.lanes() - (r.duo() ? 1 : 0));
        const int lane = std::min(r.lane(), most - 1);
        const std::string where = r.duo() ? target.laneName(lane) + " + " + target.laneName(lane + 1) : target.laneName(lane);
        const float w = std::max(unit * 1.1f, textSize(where.c_str(), Theme::px(14.0f)).x + Theme::px(16.0f));
        if (!target.lengths() && key("lane", where.c_str(), w, false, most < 2)) r.setLane((lane + 1) % most);
    }
    std::string say;
    if (mode == rec::step) {
        if (key("rest", "REST", unit * 0.7f, false)) r.rest(target);
        if (key("tie", "TIE", unit * 0.6f, false)) r.tie(target);
        if (key("back", "BACK", unit * 0.7f, false)) r.back(target);
        say = "STEP " + std::to_string(r.cursor(owner) + 1) + " / " + std::to_string(target.steps()) +
              (target.chords() > 2 && r.count() == rec::Recorder::poly ? "  -  play a chord, let go: the next step" : target.lanes() > 1 && r.duo() ? "  -  play one or two keys, let go: the next step" : "  -  play a key: the next step");
    } else if (mode == rec::live) {
        say = target.heard() < 0.0 ? "waiting: the first key starts the transport, and is recorded" : "recording: each key goes on the nearest step";
    } else {
        say = "from a MIDI controller: step by step, or in time as it runs";
    }
    if (!r.keyboard) {
        say = "no keyboard is listened to: turn its PLAY on in CONFIG > MIDI";
    } else if (mode != rec::off) {
        const int lane = std::clamp(r.lane(), 0, std::max(0, target.lanes() - 1));
        std::string why = target.mute(lane);
        if (why.empty() && r.duo() && lane + 1 < target.lanes()) why = target.mute(lane + 1);
        if (!why.empty()) say += "   (not heard: " + why + ")";
    }
    const float right = pos.x + size.x - unit * 0.8f;
    textLeft(ImVec2(x + gap, pos.y), ImVec2(right - gap, pos.y + h), say.c_str(), font, mode == rec::off && r.keyboard ? Theme::ink(Theme::labelAlpha) : red);
    if (mode != rec::off) {   // CLEAR: a second tap clears
        static std::string asked;
        static double askedAt = 0.0;
        const bool sure = asked == owner && ImGui::GetTime() - askedAt < 3.0;
        x = right;
        if (key("clear", sure ? "SURE?" : "CLEAR", unit * 0.8f, sure)) {
            if (sure) {
                r.clear(target);
                asked.clear();
            } else {
                asked = owner;
                askedAt = ImGui::GetTime();
            }
        }
    }
    ImGui::PopID();
    ImGui::PopID();
}

}  // namespace widgets
