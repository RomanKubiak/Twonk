#include "Tb303View.hpp"

#include "Parameters.hpp"
#include "Tb303.hpp"
#include "Theme.hpp"
#include "Transport.hpp"
#include "Widgets.hpp"
#include "Widgets/Knob.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace {

constexpr const char* keyNames[13] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B", "C"};
constexpr const char* knobKeys[Tb303::paramCount] = {"waveform", "tuning", "cutoff", "reso", "envmod",
                                                    "decay", "accent", "volume", "slide"};

}  // namespace

Tb303View::Tb303View(Parameters& params, Transport& transport)
    : params(params)
    , transport(transport)
{
}

Parameter* Tb303View::param(const char* suffix) const
{
    return params.find("tb303." + std::to_string(voice + 1) + "." + suffix);
}

Parameter* Tb303View::stepParam(int step, const char* field) const
{
    return params.find("tb303." + std::to_string(voice + 1) + ".step." + std::to_string(step + 1) + "." + field);
}

void Tb303View::draw(ImVec2 pos, ImVec2 size)
{
    const float pad = Theme::px(6.0f);
    const float gap = Theme::px(4.0f);
    const float headH = Theme::px(30.0f);
    const ImVec2 at(pos.x + pad, pos.y + pad);
    const float inner = size.x - 2.0f * pad;

    // which 303, which page, and whether the sequencers are running
    const float voiceW = Theme::px(76.0f);
    for (int v = 0; v < 2; ++v) {
        char label[8];
        std::snprintf(label, sizeof label, "303-%d", v + 1);
        ImGui::SetCursorScreenPos(ImVec2(at.x + static_cast<float>(v) * (voiceW + gap), at.y));
        ImGui::PushID(v);
        if (widgets::button("voice", label, ImVec2(voiceW, headH), voice == v)) voice = v;
        ImGui::PopID();
    }
    const char* pages[2] = {"SEQ", "CONTROLS"};
    const float pageW = Theme::px(120.0f);
    const float pagesX = at.x + 2.0f * (voiceW + gap) + Theme::px(12.0f);
    for (int p = 0; p < 2; ++p) {
        ImGui::SetCursorScreenPos(ImVec2(pagesX + static_cast<float>(p) * (pageW + gap), at.y));
        ImGui::PushID(10 + p);
        if (widgets::button("page", pages[p], ImVec2(pageW, headH), page == p)) page = p;
        ImGui::PopID();
    }
    const bool running = transport.isPlaying();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 lamp(at.x + inner - Theme::px(70.0f), at.y + headH * 0.5f);
    draw->AddCircleFilled(lamp, Theme::px(6.0f), running ? IM_COL32(230, 40, 30, 255) : Theme::ink(Theme::idleAlpha * 2.0f));
    widgets::textLeft(ImVec2(lamp.x + Theme::px(10.0f), at.y), ImVec2(at.x + inner, at.y + headH), running ? "RUN" : "STOP",
                      Theme::px(12.0f), Theme::ink(Theme::labelAlpha));

    const ImVec2 body(at.x, at.y + headH + Theme::px(8.0f));
    const ImVec2 bodySize(inner, size.y - 2.0f * pad - headH - Theme::px(8.0f));
    if (page == 0)
        drawSequencer(body, bodySize);
    else
        drawControls(body, bodySize);
}

void Tb303View::drawSequencer(ImVec2 pos, ImVec2 size)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float gap = Theme::px(4.0f);

    // the 16 steps: note, octave, accent, slide; a rest is a dash; the playing one is lit
    const float stepH = Theme::px(74.0f);
    const float stepW = (size.x - 15.0f * gap) / 16.0f;
    const int playing = transport.isPlaying() ? static_cast<int>((transport.tick() / 6) % Tb303::steps) : -1;   // 24 PPQN: a 16th is 6 ticks
    for (int s = 0; s < Tb303::steps; ++s) {
        const ImVec2 at(pos.x + static_cast<float>(s) * (stepW + gap), pos.y);
        const ImVec2 end(at.x + stepW, at.y + stepH);
        Parameter* key = stepParam(s, "key");
        Parameter* oct = stepParam(s, "oct");
        Parameter* accent = stepParam(s, "accent");
        Parameter* slide = stepParam(s, "slide");
        Parameter* gate = stepParam(s, "gate");
        if (!key || !oct || !accent || !slide || !gate) continue;
        ImGui::SetCursorScreenPos(at);
        ImGui::PushID(100 + s);
        if (ImGui::InvisibleButton("step", ImVec2(stepW, stepH)) && widgets::isTap()) selected = s;
        ImGui::PopID();
        draw->AddRectFilled(at, end, Theme::ink(s % 4 == 0 ? Theme::groupAlpha : Theme::idleAlpha), Theme::px(5.0f));
        if (s == selected)
            draw->AddRect(at, end, Theme::ink(Theme::enabledAlpha), Theme::px(5.0f), Theme::px(2.0f));
        // the running light, a red LED as the 303's
        draw->AddCircleFilled(ImVec2(at.x + stepW * 0.5f, at.y + Theme::px(8.0f)), Theme::px(4.0f),
                              s == playing ? IM_COL32(230, 40, 30, 255) : Theme::ink(Theme::idleAlpha * 2.0f));
        char text[8];
        std::snprintf(text, sizeof text, "%d", s + 1);
        widgets::textCentered(ImVec2(at.x, at.y + Theme::px(14.0f)), ImVec2(end.x, at.y + Theme::px(26.0f)), text,
                              Theme::px(10.0f), Theme::ink(Theme::labelAlpha));
        const bool open = gate->boolValue();
        widgets::textCentered(ImVec2(at.x, at.y + Theme::px(26.0f)), ImVec2(end.x, at.y + Theme::px(46.0f)),
                              open ? keyNames[std::clamp(key->intValue(), 0, 12)] : "-", Theme::px(16.0f),
                              Theme::ink(open ? Theme::textAlpha : Theme::outlineAlpha));
        const int o = oct->intValue();
        widgets::textCentered(ImVec2(at.x, at.y + Theme::px(46.0f)), ImVec2(end.x, at.y + Theme::px(58.0f)),
                              o > 0 ? "UP" : (o < 0 ? "DN" : ""), Theme::px(10.0f), Theme::ink(Theme::labelAlpha));
        std::snprintf(text, sizeof text, "%s%s", accent->boolValue() ? "A" : "", slide->boolValue() ? (accent->boolValue() ? " S" : "S") : "");
        widgets::textCentered(ImVec2(at.x, at.y + Theme::px(58.0f)), ImVec2(end.x, end.y - Theme::px(2.0f)), text,
                              Theme::px(11.0f), Theme::accent(1.0f));
    }

    // the keyboard: one octave and the C above, as the 303's thirteen note keys
    const float keysTop = pos.y + stepH + Theme::px(14.0f);
    const float keysH = size.y - stepH - Theme::px(14.0f);
    const float keysW = size.x * 0.62f;
    const int whites[8] = {0, 2, 4, 5, 7, 9, 11, 12};
    const int blacks[5] = {1, 3, 6, 8, 10};
    const float blackAfter[5] = {1.0f, 2.0f, 4.0f, 5.0f, 6.0f};   // the white key each black one sits after
    const float whiteW = keysW / 8.0f;
    Parameter* selKey = stepParam(selected, "key");
    Parameter* selGate = stepParam(selected, "gate");
    const auto write = [&](int k) {   // the 303's way: the note goes in, the gate opens, on to the next step
        if (!selKey || !selGate) return;
        selKey->set(static_cast<float>(k));
        selGate->set(1.0f);
        selected = (selected + 1) % Tb303::steps;
    };
    // White keys first, each letting later items overlap it, then the black ones: the item
    // submitted last takes the touch, so a black key wins where it sits over two whites.
    for (int w = 0; w < 8; ++w) {
        const ImVec2 at(pos.x + static_cast<float>(w) * whiteW, keysTop);
        ImGui::SetCursorScreenPos(at);
        ImGui::PushID(300 + w);
        ImGui::SetNextItemAllowOverlap();
        if (ImGui::InvisibleButton("white", ImVec2(whiteW - Theme::px(2.0f), keysH)) && widgets::isTap()) write(whites[w]);
        ImGui::PopID();
    }
    for (int b = 0; b < 5; ++b) {
        const float x = pos.x + blackAfter[b] * whiteW - whiteW * 0.32f;
        ImGui::SetCursorScreenPos(ImVec2(x, keysTop));
        ImGui::PushID(200 + b);
        if (ImGui::InvisibleButton("black", ImVec2(whiteW * 0.64f, keysH * 0.6f)) && widgets::isTap()) write(blacks[b]);
        ImGui::PopID();
    }
    // drawn afterwards, whites under blacks
    const int current = selGate && selGate->boolValue() && selKey ? selKey->intValue() : -1;
    for (int w = 0; w < 8; ++w) {
        const ImVec2 at(pos.x + static_cast<float>(w) * whiteW, keysTop);
        const ImVec2 end(at.x + whiteW - Theme::px(2.0f), keysTop + keysH);
        draw->AddRectFilled(at, end, whites[w] == current ? IM_COL32(255, 196, 120, 255) : IM_COL32(242, 242, 238, 255), Theme::px(4.0f));
        draw->AddRect(at, end, IM_COL32(60, 60, 60, 255), Theme::px(4.0f), Theme::px(1.0f));
        widgets::textCentered(ImVec2(at.x, end.y - Theme::px(20.0f)), end, keyNames[whites[w]], Theme::px(11.0f), IM_COL32(60, 60, 60, 255));
    }
    for (int b = 0; b < 5; ++b) {
        const float x = pos.x + blackAfter[b] * whiteW - whiteW * 0.32f;
        const ImVec2 at(x, keysTop), end(x + whiteW * 0.64f, keysTop + keysH * 0.6f);
        draw->AddRectFilled(at, end, blacks[b] == current ? IM_COL32(230, 120, 40, 255) : IM_COL32(28, 28, 30, 255), Theme::px(3.0f));
    }

    // the step's buttons: octave, accent, slide, rest - and moving between steps
    const float bx = pos.x + keysW + Theme::px(16.0f);
    const float bw = (pos.x + size.x - bx - gap) / 2.0f;
    const float bh = (keysH - 3.0f * gap) / 4.0f;
    Parameter* oct = stepParam(selected, "oct");
    Parameter* accent = stepParam(selected, "accent");
    Parameter* slide = stepParam(selected, "slide");
    const auto cell = [&](int column, int row) {
        ImGui::SetCursorScreenPos(ImVec2(bx + static_cast<float>(column) * (bw + gap), keysTop + static_cast<float>(row) * (bh + gap)));
        return ImVec2(bw, bh);
    };
    if (oct) {
        if (widgets::button("down", "DOWN", cell(0, 0), oct->intValue() < 0)) oct->set(oct->intValue() < 0 ? 0.0f : -1.0f);
        if (widgets::button("up", "UP", cell(1, 0), oct->intValue() > 0)) oct->set(oct->intValue() > 0 ? 0.0f : 1.0f);
    }
    if (accent && widgets::button("accent", "ACCENT", cell(0, 1), accent->boolValue())) accent->set(accent->boolValue() ? 0.0f : 1.0f);
    if (slide && widgets::button("slide", "SLIDE", cell(1, 1), slide->boolValue())) slide->set(slide->boolValue() ? 0.0f : 1.0f);
    if (selGate && widgets::button("rest", "REST", cell(0, 2), !selGate->boolValue()))   // lit on a rest
        selGate->set(selGate->boolValue() ? 0.0f : 1.0f);
    if (widgets::button("clear", "CLEAR", cell(1, 2))) {
        for (int s = 0; s < Tb303::steps; ++s)
            for (const char* f : {"key", "oct", "accent", "slide", "gate"})
                if (Parameter* p = stepParam(s, f)) p->set(0.0f);
        selected = 0;
    }
    if (widgets::button("back", "<  STEP", cell(0, 3))) selected = (selected + Tb303::steps - 1) % Tb303::steps;
    if (widgets::button("next", "STEP  >", cell(1, 3))) selected = (selected + 1) % Tb303::steps;
}

void Tb303View::drawControls(ImVec2 pos, ImVec2 size)
{
    // the 303's row of knobs, then the voice's place in the mix
    const float rowH = (size.y - Theme::px(10.0f)) * 0.5f;
    const float knobW = size.x / 8.0f;
    char text[24];
    for (int k = 0; k < Tb303::volume + 1; ++k) {   // WAVEFORM .. VOLUME on the top row
        Parameter* p = param(knobKeys[k]);
        if (!p) continue;
        float v = p->value();
        Tb303::valueText(k, v, text, sizeof text);
        ImGui::SetCursorScreenPos(ImVec2(pos.x + static_cast<float>(k) * knobW, pos.y));
        ImGui::PushID(k);
        if (widgets::knob("knob", ImVec2(knobW, rowH), &v, Tb303::label(k), text)) p->set(v);
        ImGui::PopID();
    }
    const float y2 = pos.y + rowH + Theme::px(10.0f);
    if (Parameter* p = param("slide")) {
        float v = p->value();
        Tb303::valueText(Tb303::slideTime, v, text, sizeof text);
        ImGui::SetCursorScreenPos(ImVec2(pos.x, y2));
        if (widgets::knob("slide", ImVec2(knobW, rowH), &v, "SLIDE TIME", text)) p->set(v);
    }
    if (Parameter* level = param("level")) {
        float v = level->normalized();
        if (level->value() <= level->min() + 0.05f) std::snprintf(text, sizeof text, "OFF");
        else std::snprintf(text, sizeof text, "%+.1f dB", static_cast<double>(level->value()));
        ImGui::SetCursorScreenPos(ImVec2(pos.x + 2.0f * knobW, y2));
        if (widgets::knob("level", ImVec2(knobW, rowH), &v, "LEVEL", text)) level->setNormalized(v);
    }
    if (Parameter* pan = param("pan")) {
        float v = pan->normalized();
        const float p = pan->value();
        if (std::fabs(p) < 0.02f) std::snprintf(text, sizeof text, "C");
        else std::snprintf(text, sizeof text, "%s %.0f", p < 0.0f ? "L" : "R", static_cast<double>(std::fabs(p) * 100.0f));
        ImGui::SetCursorScreenPos(ImVec2(pos.x + 3.0f * knobW, y2));
        if (widgets::knob("pan", ImVec2(knobW, rowH), &v, "PAN", text)) pan->setNormalized(v);
    }
    if (Parameter* mute = param("mute")) {
        ImGui::SetCursorScreenPos(ImVec2(pos.x + 4.0f * knobW + Theme::px(10.0f), y2 + rowH * 0.3f));
        if (widgets::button("mute", "MUTE", ImVec2(knobW - Theme::px(20.0f), rowH * 0.4f), mute->boolValue()))
            mute->set(mute->boolValue() ? 0.0f : 1.0f);
    }
}
