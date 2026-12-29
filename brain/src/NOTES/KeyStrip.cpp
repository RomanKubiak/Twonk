#include "KeyStrip.hpp"

#include "NoteRecorder.hpp"
#include "NoteSources.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"

#include <algorithm>
#include <cmath>
#include <string>

/// @file KeyStrip.cpp
/// @brief The keyboard row's screen side.
namespace widgets {

namespace {
constexpr ImU32 green = IM_COL32(40, 160, 90, 255);

std::string keyName(int note)
{
    static const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return std::string(names[note % 12]) + std::to_string(note / 12 - 1);
}
}  // namespace

float keyStripHeight() { return Theme::px(38.0f); }

void keyStrip(NoteSource& source, ImVec2 pos, ImVec2 size)
{
    KeyTrigger* keys = source.keys();
    if (!keys) return;
    const float gap = Theme::px(5.0f), h = size.y, font = Theme::px(13.0f);
    const int lanes = std::max(1, source.lanes());
    ImGui::PushID("keys");
    Theme::AccentScope tint(green);
    float x = pos.x;
    const auto place = [&](float w) {
        ImGui::SetCursorScreenPos(ImVec2(x, pos.y));
        x += w + gap;
        return ImVec2(w, h);
    };
    textLeft(ImVec2(x, pos.y), ImVec2(x + Theme::px(44.0f), pos.y + h), "KEYS", font, Theme::ink(Theme::textAlpha));
    x += Theme::px(44.0f);
    const int was = keys->mode;
    choice("mode", "A KEY PLAYS IT  ->  WHILE HELD / UNTIL STRUCK AGAIN / ONCE THROUGH", keys->mode, KeyTrigger::modeCount,
           [](int i) { return std::string(KeyTrigger::modeName(i)); }, place(Theme::px(130.0f)));
    if (keys->mode != was) keys->letGo();
    if (keys->mode != KeyTrigger::off && !rec::Recorder::get().keyboard) {
        // (the lamps' place, and all after it, is for this)
        const char* none = "no keyboard is listened to: turn its PLAY on in CONFIG > MIDI";
        textLeft(ImVec2(pos.x + size.x - textSize(none, font).x - gap, pos.y), ImVec2(pos.x + size.x, pos.y + h), none, font, IM_COL32(214, 40, 34, 255));
    }
    if (keys->mode == KeyTrigger::off) {
        textLeft(ImVec2(x + gap, pos.y), ImVec2(pos.x + size.x, pos.y + h),
                 "a MIDI keyboard starts, stops and transposes it in time: GATE while a key is held, LATCH until it is struck again, ONCE one time through", font,
                 Theme::ink(Theme::labelAlpha));
        ImGui::PopID();
        return;
    }
    choice("quantize", "IT STARTS  ->  ON THE NEXT", keys->quantize, KeyTrigger::quantizeCount,
           [](int i) { return std::string(i == 0 ? "AT ONCE" : KeyTrigger::quantizeName(i)); }, place(Theme::px(130.0f)));
    if (button("run", keys->runOn ? "RUN ON" : "RESTART", place(Theme::px(92.0f)))) {
        keys->runOn = !keys->runOn;
        keys->letGo();
    }
    if (button("each", keys->each ? "A KEY EACH" : "ONE FOR ALL", place(Theme::px(112.0f)), keys->each)) {
        keys->each = !keys->each;
        keys->letGo();
    }
    if (keys->each)
        choice("first", "THE FIRST LANE'S KEY  ->  THE OTHERS' FOLLOW IT", keys->first, 128 - lanes + 1,
               [lanes](int i) { return keyName(i) + " - " + keyName(std::min(127, i + lanes - 1)); }, place(Theme::px(160.0f)));
    if (button("transpose", "TRANSPOSE", place(Theme::px(108.0f)), keys->transpose)) keys->transpose = !keys->transpose;
    if (keys->transpose)
        choice("zero", keys->each ? "THE KEYS BESIDE THE LANES' TRANSPOSE  ->  AS WRITTEN AT" : "TRANSPOSE  ->  AS WRITTEN AT", keys->zero, 128,
               [](int i) { return "0 = " + keyName(i); }, place(Theme::px(128.0f)));
    choice("channel", "MIDI CHANNEL", keys->channel, 17, [](int i) { return i == 0 ? std::string("ANY CH") : "CH " + std::to_string(i); }, place(Theme::px(136.0f)));
    if (button("always", keys->always ? "EVERY PAGE" : "THIS PAGE", place(Theme::px(104.0f)), keys->always)) keys->always = !keys->always;
    // a lamp a lane: lit while it plays, blinking while it waits for its boundary
    ImDrawList* d = ImGui::GetWindowDrawList();
    const float lamp = std::min(Theme::px(30.0f), (pos.x + size.x - x - Theme::px(60.0f)) / static_cast<float>(lanes));
    if (lamp > Theme::px(10.0f)) {
        x += gap;
        for (int l = 0; l < lanes; ++l) {
            const bool on = (keys->playing() >> l) & 1u, waits = keys->pending(l) && std::fmod(ImGui::GetTime() * 5.0, 1.0) < 0.5;
            const ImVec2 a(x, pos.y + h * 0.2f), b(x + lamp - Theme::px(3.0f), pos.y + h * 0.8f);
            d->AddRectFilled(a, b, on || waits ? green : Theme::ink(Theme::idleAlpha), Theme::px(4.0f));
            const std::string n = source.laneName(l);
            textCentered(a, b, n.c_str(), Theme::px(12.0f), on || waits ? IM_COL32(255, 255, 255, 255) : Theme::ink(Theme::labelAlpha));
            x += lamp;
        }
        if (const int semis = keys->semitones()) {
            const std::string t = (semis > 0 ? "+" : "") + std::to_string(semis);
            textLeft(ImVec2(x + gap, pos.y), ImVec2(pos.x + size.x, pos.y + h), t.c_str(), font, green);
        }
    }
    ImGui::PopID();
}

}  // namespace widgets
