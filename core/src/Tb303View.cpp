#include "Tb303View.hpp"
#include "VoiceMidiOut.hpp"

#include "Parameters.hpp"
#include "MidiHub.hpp"
#include "Tb303.hpp"
#include "Tb303Bank.hpp"
#include "Theme.hpp"
#include "Transport.hpp"
#include "Widgets.hpp"
#include "Widgets/Hardware.hpp"
#include "Widgets/Knob.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace {

constexpr const char* keyNames[13] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B", "C"};

/// @brief A panel's colours: the original's silver or the TD-3-MO's blue-grey, light or dark.
struct Look {
    ImVec4 panel, ink;
};

Look lookFor(bool mo, bool dark)
{
    if (mo)
        return dark ? Look{ImVec4(0.10f, 0.105f, 0.12f, 1.0f), ImVec4(0.60f, 0.67f, 0.75f, 1.0f)}
                    : Look{ImVec4(0.70f, 0.75f, 0.80f, 1.0f), ImVec4(0.09f, 0.12f, 0.17f, 1.0f)};
    return dark ? Look{ImVec4(0.20f, 0.20f, 0.21f, 1.0f), ImVec4(0.89f, 0.89f, 0.87f, 1.0f)}
                : Look{ImVec4(0.81f, 0.81f, 0.79f, 1.0f), ImVec4(0.10f, 0.10f, 0.11f, 1.0f)};
}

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

bool Tb303View::blackKnobs() const
{
    const Parameter* model = param("model");
    return model && model->intValue() == 1;
}

void Tb303View::draw(ImVec2 pos, ImVec2 size)
{
    const float pad = Theme::px(6.0f);
    const float gap = Theme::px(4.0f);
    const ImVec2 at(pos.x + pad, pos.y + pad);
    const float inner = size.x - 2.0f * pad;

    // A wide screen: all four, two by two, each a whole 303 with its sequencer.
    if (inner >= Theme::px(1200.0f)) {
        const float cellGap = Theme::px(10.0f);
        const ImVec2 cell((inner - cellGap) * 0.5f, (size.y - 2.0f * pad - cellGap) * 0.5f);
        for (int v = 0; v < voices; ++v) {
            ImGui::PushID(1000 + v);
            drawPanel(v, ImVec2(at.x + static_cast<float>(v % 2) * (cell.x + cellGap), at.y + static_cast<float>(v / 2) * (cell.y + cellGap)), cell);
            ImGui::PopID();
        }
        return;
    }

    // A narrow one: which 303, which page, and whether the sequencers are running
    const float headH = Theme::px(30.0f);
    const float voiceW = Theme::px(68.0f);
    for (int v = 0; v < voices; ++v) {
        char label[8];
        std::snprintf(label, sizeof label, "303-%d", v + 1);
        ImGui::SetCursorScreenPos(ImVec2(at.x + static_cast<float>(v) * (voiceW + gap), at.y));
        ImGui::PushID(v);
        if (widgets::button("voice", label, ImVec2(voiceW, headH), voice == v)) voice = v;
        ImGui::PopID();
    }
    played = voice;
    const char* pages[3] = {"SEQ", "CONTROLS", "MODS"};
    const float pageW = Theme::px(104.0f);
    const float pagesX = at.x + static_cast<float>(voices) * (voiceW + gap) + Theme::px(10.0f);
    for (int p = 0; p < 3; ++p) {
        ImGui::SetCursorScreenPos(ImVec2(pagesX + static_cast<float>(p) * (pageW + gap), at.y));
        ImGui::PushID(10 + p);
        if (widgets::button("tbpage", pages[p], ImVec2(pageW, headH), page == p)) page = p;
        ImGui::PopID();
    }
    // POWER for the 303 shown
    Parameter* power = param("power");
    const bool on = !power || power->boolValue();
    ImGui::SetCursorScreenPos(ImVec2(pagesX + 3.0f * (pageW + gap) + Theme::px(10.0f), at.y));
    if (power && widgets::button("power", on ? "POWER ON" : "POWER OFF", ImVec2(Theme::px(120.0f), headH), on))
        power->set(on ? 0.0f : 1.0f);
    const bool running = transport.isPlaying();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 lamp(at.x + inner - Theme::px(52.0f), at.y + headH * 0.5f);
    draw->AddCircleFilled(lamp, Theme::px(6.0f), running ? IM_COL32(230, 40, 30, 255) : Theme::ink(Theme::idleAlpha * 2.0f));
    widgets::textLeft(ImVec2(lamp.x + Theme::px(10.0f), at.y), ImVec2(at.x + inner, at.y + headH), running ? "RUN" : "STOP",
                      Theme::px(12.0f), Theme::ink(Theme::labelAlpha));

    const ImVec2 body(at.x, at.y + headH + Theme::px(8.0f));
    const ImVec2 bodySize(inner, size.y - 2.0f * pad - headH - Theme::px(8.0f));
    if (page == 0) {
        const float barH = Theme::px(30.0f);
        drawPatternBar(body, bodySize.x, barH);
        const ImVec2 below(body.x, body.y + barH + gap);
        const ImVec2 belowSize(bodySize.x, bodySize.y - barH - gap);
        if (view[static_cast<std::size_t>(voice)] == 1)
            drawRandom(below, belowSize);
        else
            drawSequencer(below, belowSize);
    } else if (page == 1)
        drawControls(body, bodySize);
    else
        drawMods(body, bodySize);
}

void Tb303View::knob(int k, ImVec2 pos, ImVec2 size)
{
    Parameter* p = param(Tb303::key(k));
    if (!p)
        return;
    float v = p->value();
    char text[24];
    Tb303::valueText(k, v, text, sizeof text);
    ImGui::SetCursorScreenPos(pos);
    ImGui::PushID(k);
    if (widgets::knob("knob", size, &v, Tb303::label(k), text, blackKnobs() ? widgets::KnobStyle::black : widgets::KnobStyle::silver,
                      true))
        p->set(v);
    ImGui::PopID();
}

void Tb303View::mixKnob(const char* which, ImVec2 pos, ImVec2 size)
{
    Parameter* p = param(which);
    if (!p)
        return;
    char text[24];
    const bool level = which[0] == 'l';
    if (level) {
        if (p->value() <= p->min() + 0.05f) std::snprintf(text, sizeof text, "OFF");
        else std::snprintf(text, sizeof text, "%+.1f dB", static_cast<double>(p->value()));
    } else {
        const float v = p->value();
        if (std::fabs(v) < 0.02f) std::snprintf(text, sizeof text, "C");
        else std::snprintf(text, sizeof text, "%s %.0f", v < 0.0f ? "L" : "R", static_cast<double>(std::fabs(v) * 100.0f));
    }
    float t = p->normalized();
    ImGui::SetCursorScreenPos(pos);
    ImGui::PushID(which);
    if (widgets::knob("mix", size, &t, level ? "LEVEL" : "PAN", text,
                      blackKnobs() ? widgets::KnobStyle::black : widgets::KnobStyle::silver, true))
        p->setNormalized(t);
    ImGui::PopID();
}

void Tb303View::switchButton(int k, const char* label, ImVec2 pos, ImVec2 size)
{
    Parameter* p = param(Tb303::key(k));
    if (!p)
        return;
    const int n = std::max(2, Tb303::positions(k));
    int at = std::clamp(static_cast<int>(std::lround(p->value() * static_cast<float>(n - 1))), 0, n - 1);
    // each position's name, as the panels print them
    static const char* const sweepNames[] = {"FAST", "NORM", "SLOW"};
    static const char* const threeNames[] = {"0", "1", "2"};
    static const char* const onOff[] = {"OFF", "ON"};
    const char* const* names = k == Tb303::sweepSpeed ? sweepNames : n == 3 ? threeNames : onOff;
    ImGui::SetCursorScreenPos(pos);
    ImGui::PushID(500 + k);
    if (widgets::toggleSwitch("sw", size, label, names, n, &at))
        p->set(static_cast<float>(at) / static_cast<float>(n - 1));
    ImGui::PopID();
}

void Tb303View::drawPanel(int v, ImVec2 pos, ImVec2 size)
{
    voice = v;
    if (ImGui::IsMouseClicked(0) && ImGui::IsMouseHoveringRect(pos, ImVec2(pos.x + size.x, pos.y + size.y), false)) played = v;
    const Parameter* model = param("model");
    const Parameter* lookParam = param("look");
    const bool mo = model && model->intValue() == 1;
    const bool dark = lookParam && lookParam->intValue() == 1;
    const Look look = lookFor(mo, dark);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 end(pos.x + size.x, pos.y + size.y);
    draw->AddRectFilled(pos, end, ImGui::GetColorU32(look.panel), Theme::px(8.0f));
    const Theme::PaletteScope palette(look.ink, look.panel);
    draw->AddRect(pos, end, Theme::ink(Theme::outlineAlpha), Theme::px(8.0f), Theme::px(1.2f));

    const float pad = Theme::px(10.0f);
    const float gap = Theme::px(6.0f);
    const float headH = Theme::px(44.0f);
    const ImVec2 at(pos.x + pad, pos.y + pad);
    const float inner = size.x - 2.0f * pad;

    // the name, as each panel prints it, then its choices and the run light
    char title[32];
    std::snprintf(title, sizeof title, mo ? "303-%d   MODDED OUT" : "303-%d   BASS LINE", v + 1);
    widgets::textLeft(at, ImVec2(at.x + inner * 0.5f, at.y + headH), title, Theme::px(mo ? 18.0f : 17.0f), Theme::ink(Theme::textAlpha));
    const float bw = Theme::px(84.0f);
    float bx = at.x + inner - Theme::px(70.0f) - 4.0f * (bw + gap);
    drawMidiOut(ImVec2(bx - Theme::px(266.0f), at.y + (headH - Theme::px(30.0f)) * 0.5f), Theme::px(30.0f));
    Parameter* modelSet = param("model");
    Parameter* lookSet = param("look");
    Parameter* mute = param("mute");
    static const char* const modelNames[] = {"303", "MO"};
    static const char* const lookNames[] = {"LIGHT", "DARK"};
    ImGui::SetCursorScreenPos(ImVec2(bx, at.y));
    int m = mo ? 1 : 0;
    if (modelSet && widgets::toggleSwitch("model", ImVec2(bw, headH), "MODEL", modelNames, 2, &m))
        modelSet->set(static_cast<float>(m));
    bx += bw + gap;
    ImGui::SetCursorScreenPos(ImVec2(bx, at.y));
    int l = dark ? 1 : 0;
    if (lookSet && widgets::toggleSwitch("look", ImVec2(bw, headH), "LOOK", lookNames, 2, &l))
        lookSet->set(static_cast<float>(l));
    bx += bw + gap;
    ImGui::SetCursorScreenPos(ImVec2(bx, at.y));
    if (mute && widgets::keyCap("mute", ImVec2(bw, headH), "MUTE", mute->boolValue(), mo ? widgets::CapStyle::black : widgets::CapStyle::grey))
        mute->set(mute->boolValue() ? 0.0f : 1.0f);
    // POWER: off, the voice is not run at all (muting only silences it)
    Parameter* power = param("power");
    const bool on = !power || power->boolValue();
    bx += bw + gap;
    ImGui::SetCursorScreenPos(ImVec2(bx, at.y));
    if (power && widgets::keyCap("power", ImVec2(bw, headH), "POWER", on, mo ? widgets::CapStyle::black : widgets::CapStyle::grey))
        power->set(on ? 0.0f : 1.0f);
    const bool running = transport.isPlaying() && on;
    const ImVec2 lamp(at.x + inner - Theme::px(52.0f), at.y + headH * 0.5f);
    draw->AddCircleFilled(lamp, Theme::px(6.0f), running ? IM_COL32(230, 40, 30, 255) : Theme::ink(Theme::idleAlpha * 2.0f));
    widgets::textLeft(ImVec2(lamp.x + Theme::px(10.0f), at.y), ImVec2(at.x + inner, at.y + headH), !on ? "OFF" : running ? "RUN" : "STOP",
                      Theme::px(12.0f), Theme::ink(Theme::labelAlpha));
    if (!on) {   // switched off: the panel dimmed under its header, and nothing else to do
        const ImVec2 b0(pos.x + Theme::px(2.0f), at.y + headH + gap), b1(end.x - Theme::px(2.0f), end.y - Theme::px(2.0f));
        draw->AddRectFilled(b0, b1, (ImGui::GetColorU32(look.panel) & 0x00FFFFFFu) | 0xD8000000u, Theme::px(6.0f));
        widgets::textCentered(b0, b1, "OFF  -  not running, no CPU  (POWER to switch it on)", Theme::px(16.0f), Theme::ink(Theme::labelAlpha));
        return;
    }

    // the knobs: the 303's six, the mods' six, then volume and the mix. The TD-3-MO boxes its
    // groups' names; the original prints them plainly.
    const float groupH = Theme::px(16.0f);
    const float knobsTop = at.y + headH + gap;
    const float kwGuess = (inner - Theme::px(36.0f)) / 17.0f;
    const float knobsH = groupH + Theme::px(2.0f) + Theme::px(16.0f) + kwGuess + Theme::px(4.0f);   // group, name, knob
    const int main[6] = {Tb303::tuning, Tb303::cutoff, Tb303::resonance, Tb303::envMod, Tb303::decay, Tb303::accent};
    const int mods[7] = {Tb303::softAttack, Tb303::accentDecay, Tb303::overdrive, Tb303::filterTracking, Tb303::filterFm,
                         Tb303::filterIn, Tb303::slideTime};
    const float groupGap = Theme::px(12.0f);
    const float kw = (inner - 3.0f * groupGap) / 17.0f;
    const auto group = [&](float x, float w, const char* name) {
        const ImVec2 g0(x + Theme::px(2.0f), knobsTop), g1(x + w - Theme::px(2.0f), knobsTop + groupH);
        if (mo) {
            draw->AddRectFilled(g0, g1, Theme::ink(0.85f), Theme::px(3.0f));
            widgets::textCentered(g0, g1, name, Theme::px(11.0f), ImGui::GetColorU32(look.panel));
        } else {
            draw->AddLine(ImVec2(g0.x, g1.y), ImVec2(g1.x, g1.y), Theme::ink(Theme::outlineAlpha), Theme::px(1.0f));
            widgets::textCentered(g0, g1, name, Theme::px(10.0f), Theme::ink(Theme::labelAlpha));
        }
    };
    const float ky = knobsTop + groupH + Theme::px(2.0f);
    const ImVec2 ks(kw, knobsH - groupH - Theme::px(2.0f));
    float kx = at.x;
    group(kx, 6.0f * kw, "TONE");
    for (int k : main) { knob(k, ImVec2(kx, ky), ks); kx += kw; }
    kx += groupGap;
    group(kx, 7.0f * kw, mo ? "MODS" : "DEVIL FISH");
    for (int k : mods) { knob(k, ImVec2(kx, ky), ks); kx += kw; }
    kx += groupGap;
    group(kx, 3.0f * kw, "OUTPUT");
    knob(Tb303::volume, ImVec2(kx, ky), ks);
    mixKnob("level", ImVec2(kx + kw, ky), ks);
    mixKnob("pan", ImVec2(kx + 2.0f * kw, ky), ks);
    kx += 3.0f * kw + groupGap;
    group(kx, kw, "SEQ");
    knob(Tb303::shuffle, ImVec2(kx, ky), ks);

    // the switches: the waveform, and the mods' switches
    const float swY = knobsTop + knobsH + gap;
    const float swH = Theme::px(58.0f);
    const float sw = (inner - 7.0f * gap) / 8.0f;
    if (Parameter* wave = param("waveform")) {
        static const char* const waveNames[] = {"SAW", "SQUARE"};
        int w = wave->value() > 0.5f ? 1 : 0;
        ImGui::SetCursorScreenPos(ImVec2(at.x, swY));
        if (widgets::toggleSwitch("wave", ImVec2(sw, swH), "WAVE", waveNames, 2, &w))
            wave->set(static_cast<float>(w));
    }
    switchButton(Tb303::sweepSpeed, "SWEEP", ImVec2(at.x + 1.0f * (sw + gap), swY), ImVec2(sw, swH));
    switchButton(Tb303::accentSweep, "ACC SWEEP", ImVec2(at.x + 2.0f * (sw + gap), swY), ImVec2(sw, swH));
    switchButton(Tb303::hiRes, "HI RES", ImVec2(at.x + 3.0f * (sw + gap), swY), ImVec2(sw, swH));
    switchButton(Tb303::muffler, "MUFFLER", ImVec2(at.x + 4.0f * (sw + gap), swY), ImVec2(sw, swH));
    switchButton(Tb303::subOsc, "SUB OSC", ImVec2(at.x + 5.0f * (sw + gap), swY), ImVec2(sw, swH));
    switchButton(Tb303::decayRange, "DEC RANGE", ImVec2(at.x + 6.0f * (sw + gap), swY), ImVec2(sw, swH));
    switchButton(Tb303::outLevel, "LEVEL", ImVec2(at.x + 7.0f * (sw + gap), swY), ImVec2(sw, swH));

    // the pattern bar, then its sequencer or its random generator
    const float barY = swY + swH + gap;
    const float barH = Theme::px(30.0f);
    drawPatternBar(ImVec2(at.x, barY), inner, barH);
    const float seqY = barY + barH + gap;
    if (view[static_cast<std::size_t>(v)] == 1)
        drawRandom(ImVec2(at.x, seqY), ImVec2(inner, end.y - pad - seqY));
    else
        drawSequencer(ImVec2(at.x, seqY), ImVec2(inner, end.y - pad - seqY));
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
        Parameter* tie = stepParam(s, "tie");
        if (!key || !oct || !accent || !slide || !gate) continue;
        const Parameter* lengthParam = param("length");
        const bool past = lengthParam && s >= static_cast<int>(Tb303::toUnits(Tb303::length, lengthParam->value()));
        ImGui::SetCursorScreenPos(at);
        ImGui::PushID(100 + s);
        if (ImGui::InvisibleButton("step", ImVec2(stepW, stepH)) && widgets::isTap()) selected[static_cast<std::size_t>(voice)] = s;
        ImGui::PopID();
        draw->AddRectFilled(at, end, Theme::ink((s % 4 == 0 ? Theme::groupAlpha : Theme::idleAlpha) * (past ? 0.35f : 1.0f)), Theme::px(5.0f));
        if (s == selected[static_cast<std::size_t>(voice)])
            draw->AddRect(at, end, Theme::ink(Theme::enabledAlpha), Theme::px(5.0f), Theme::px(2.0f));
        // the running light, a red LED as the 303's
        draw->AddCircleFilled(ImVec2(at.x + stepW * 0.5f, at.y + Theme::px(8.0f)), Theme::px(4.0f),
                              s == playing ? IM_COL32(230, 40, 30, 255) : Theme::ink(Theme::idleAlpha * 2.0f));
        char text[8];
        std::snprintf(text, sizeof text, "%d", s + 1);
        widgets::textCentered(ImVec2(at.x, at.y + Theme::px(14.0f)), ImVec2(end.x, at.y + Theme::px(26.0f)), text,
                              Theme::px(10.0f), Theme::ink(Theme::labelAlpha));
        const bool open = gate->boolValue();
        const bool tied = tie && tie->boolValue();
        widgets::textCentered(ImVec2(at.x, at.y + Theme::px(26.0f)), ImVec2(end.x, at.y + Theme::px(46.0f)),
                              tied ? "~" : (open ? keyNames[std::clamp(key->intValue(), 0, 12)] : "-"), Theme::px(16.0f),
                              Theme::ink(open || tied ? Theme::textAlpha : Theme::outlineAlpha));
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
    Parameter* selKey = stepParam(selected[static_cast<std::size_t>(voice)], "key");
    Parameter* selGate = stepParam(selected[static_cast<std::size_t>(voice)], "gate");
    const auto write = [&](int k) {   // the 303's way: the note goes in, the gate opens, on to the next step
        if (!selKey || !selGate) return;
        selKey->set(static_cast<float>(k));
        selGate->set(1.0f);
        selected[static_cast<std::size_t>(voice)] = (selected[static_cast<std::size_t>(voice)] + 1) % Tb303::steps;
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

    // the step's buttons, as the panel's keys: octave, accent, slide, rest - and moving between steps
    const widgets::CapStyle capStyle = blackKnobs() ? widgets::CapStyle::black : widgets::CapStyle::grey;
    const float bx = pos.x + keysW + Theme::px(16.0f);
    const float bw = (pos.x + size.x - bx - 4.0f * gap) / 5.0f;
    const float bh = (keysH - gap) / 2.0f;
    Parameter* tie = stepParam(selected[static_cast<std::size_t>(voice)], "tie");
    Parameter* oct = stepParam(selected[static_cast<std::size_t>(voice)], "oct");
    Parameter* accent = stepParam(selected[static_cast<std::size_t>(voice)], "accent");
    Parameter* slide = stepParam(selected[static_cast<std::size_t>(voice)], "slide");
    const auto cell = [&](int column, int row) {
        ImGui::SetCursorScreenPos(ImVec2(bx + static_cast<float>(column) * (bw + gap), keysTop + static_cast<float>(row) * (bh + gap)));
        return ImVec2(bw, bh);
    };
    if (oct) {
        if (widgets::keyCap("down", cell(0, 0), "DOWN", oct->intValue() < 0, capStyle)) oct->set(oct->intValue() < 0 ? 0.0f : -1.0f);
        if (widgets::keyCap("up", cell(1, 0), "UP", oct->intValue() > 0, capStyle)) oct->set(oct->intValue() > 0 ? 0.0f : 1.0f);
    }
    if (accent && widgets::keyCap("accent", cell(2, 0), "ACCENT", accent->boolValue(), capStyle)) accent->set(accent->boolValue() ? 0.0f : 1.0f);
    if (slide && widgets::keyCap("slide", cell(3, 0), "SLIDE", slide->boolValue(), capStyle)) slide->set(slide->boolValue() ? 0.0f : 1.0f);
    // TIE: the note before goes on through this step (the 303's time mode)
    if (tie && widgets::keyCap("tie", cell(4, 0), "TIE", tie->boolValue(), capStyle)) tie->set(tie->boolValue() ? 0.0f : 1.0f);
    if (selGate && widgets::keyCap("rest", cell(0, 1), "REST", !selGate->boolValue(), capStyle))   // lit on a rest
        selGate->set(selGate->boolValue() ? 0.0f : 1.0f);
    if (widgets::keyCap("clear", cell(1, 1), "CLEAR", false, capStyle)) {
        for (int s = 0; s < Tb303::steps; ++s)
            for (const char* f : {"key", "oct", "accent", "slide", "gate", "tie"})
                if (Parameter* p = stepParam(s, f)) p->set(0.0f);
        selected[static_cast<std::size_t>(voice)] = 0;
    }
    if (widgets::keyCap("back", cell(2, 1), "< STEP", false, capStyle))
        selected[static_cast<std::size_t>(voice)] = (selected[static_cast<std::size_t>(voice)] + Tb303::steps - 1) % Tb303::steps;
    if (widgets::keyCap("next", cell(3, 1), "STEP >", false, capStyle))
        selected[static_cast<std::size_t>(voice)] = (selected[static_cast<std::size_t>(voice)] + 1) % Tb303::steps;
}

void Tb303View::drawControls(ImVec2 pos, ImVec2 size)
{
    // the 303's row of knobs, then the voice's place in the mix
    const float rowH = (size.y - Theme::px(10.0f)) * 0.5f;
    const float knobW = size.x / 8.0f;
    char text[24];
    for (int k = 0; k < Tb303::volume + 1; ++k)   // WAVEFORM .. VOLUME on the top row
        knob(k, ImVec2(pos.x + static_cast<float>(k) * knobW, pos.y), ImVec2(knobW, rowH));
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
        if (widgets::keyCap("mute", ImVec2(knobW - Theme::px(20.0f), rowH * 0.5f), "MUTE", mute->boolValue(),
                            blackKnobs() ? widgets::CapStyle::black : widgets::CapStyle::grey))
            mute->set(mute->boolValue() ? 0.0f : 1.0f);
    }
}

void Tb303View::drawMods(ImVec2 pos, ImVec2 size)
{
    // the mods: their knobs on top, the switches under them
    const float rowH = (size.y - Theme::px(10.0f)) * 0.6f;
    const int mods[8] = {Tb303::softAttack, Tb303::accentDecay, Tb303::overdrive, Tb303::filterTracking, Tb303::filterFm,
                         Tb303::filterIn, Tb303::slideTime, Tb303::shuffle};
    const float knobW = size.x / 8.0f;
    for (int i = 0; i < 8; ++i)
        knob(mods[i], ImVec2(pos.x + static_cast<float>(i) * knobW, pos.y), ImVec2(knobW, rowH));
    const float gap = Theme::px(6.0f);
    const float y = pos.y + rowH + Theme::px(10.0f);
    const float w = (size.x - 6.0f * gap) / 7.0f;
    const float h = std::min(Theme::px(52.0f), pos.y + size.y - y);
    switchButton(Tb303::sweepSpeed, "SWEEP", ImVec2(pos.x, y), ImVec2(w, h));
    switchButton(Tb303::accentSweep, "ACC SWEEP", ImVec2(pos.x + (w + gap), y), ImVec2(w, h));
    switchButton(Tb303::hiRes, "HI RES", ImVec2(pos.x + 2.0f * (w + gap), y), ImVec2(w, h));
    switchButton(Tb303::muffler, "MUFFLER", ImVec2(pos.x + 3.0f * (w + gap), y), ImVec2(w, h));
    switchButton(Tb303::subOsc, "SUB OSC", ImVec2(pos.x + 4.0f * (w + gap), y), ImVec2(w, h));
    switchButton(Tb303::decayRange, "DEC RANGE", ImVec2(pos.x + 5.0f * (w + gap), y), ImVec2(w, h));
    switchButton(Tb303::outLevel, "LEVEL", ImVec2(pos.x + 6.0f * (w + gap), y), ImVec2(w, h));
}

void Tb303View::writePattern(const Tb303Pattern& pattern)
{
    Tb303Bank::load(params, voice, pattern);
}

void Tb303View::drawMidiOut(ImVec2 pos, float height)
{
    Parameter* dest = param("midi.dest");
    Parameter* channel = param("midi.channel");
    if (!dest || !channel)
        return;
    const float gap = Theme::px(4.0f);
    const float labelW = Theme::px(60.0f), destW = Theme::px(100.0f), chW = Theme::px(92.0f);
    widgets::textLeft(pos, ImVec2(pos.x + labelW, pos.y + height), "MIDI OUT", Theme::px(10.5f), Theme::ink(Theme::labelAlpha));
    char title[40];
    std::snprintf(title, sizeof title, "303-%d  ->  MIDI OUT", voice + 1);
    int d = dest->intValue();
    ImGui::SetCursorScreenPos(ImVec2(pos.x + labelW, pos.y));
    if (midiOutChoice("mdest", title, d, ImVec2(destW, height)))
        dest->set(static_cast<float>(d));
    ImGui::BeginDisabled(d == 0);
    int ch = channel->intValue();
    ImGui::SetCursorScreenPos(ImVec2(pos.x + labelW + destW + gap, pos.y));
    if (widgets::choiceRange("mch", "MIDI CHANNEL", ch, 1, 16, "CH %d", ImVec2(chW, height)))
        channel->set(static_cast<float>(ch));
    ImGui::EndDisabled();
}

void Tb303View::drawPatternBar(ImVec2 pos, float width, float height)
{
    const float gap = Theme::px(4.0f);
    float x = pos.x;
    const auto place = [&](float w) { ImGui::SetCursorScreenPos(ImVec2(x, pos.y)); x += w + gap; return ImVec2(w, height); };
    int& shown = view[static_cast<std::size_t>(voice)];
    if (widgets::button("steps", "STEPS", place(Theme::px(70.0f)), shown == 0)) shown = 0;
    if (widgets::button("random", "RANDOM", place(Theme::px(80.0f)), shown == 1)) shown = 1;
    x += Theme::px(8.0f);

    // the eight patterns: the current one lit; a tap swaps the edited steps for that one
    Parameter* current = param("pattern");
    const float patW = std::max(Theme::px(26.0f), std::min(Theme::px(34.0f), (width - Theme::px(560.0f)) / 8.0f));
    for (int p = 0; p < Tb303Bank::patterns; ++p) {
        char label[4];
        std::snprintf(label, sizeof label, "%d", p + 1);
        ImGui::PushID(700 + p);
        if (widgets::button("pat", label, place(patW), current && current->intValue() == p) && bank)
            bank->select(params, voice, p);
        ImGui::PopID();
    }
    x += Theme::px(8.0f);
    if (widgets::button("copy", "COPY", place(Theme::px(58.0f)))) {
        const Tb303Pattern p = Tb303Bank::edited(params, voice);
        clipSteps = p.steps;
        clipLength = p.length;
        haveClip = true;
    }
    ImGui::BeginDisabled(!haveClip);
    if (widgets::button("paste", "PASTE", place(Theme::px(62.0f)))) {
        Tb303Pattern p;
        p.steps = clipSteps;
        p.length = clipLength;
        writePattern(p);
    }
    ImGui::EndDisabled();
    x += Theme::px(8.0f);

    // length and transpose, the 303's way: whole steps and semitones
    if (Parameter* len = param("length")) {
        int n = static_cast<int>(Tb303::toUnits(Tb303::length, len->value()));
        if (widgets::choiceRange("len", "PATTERN LENGTH", n, 1, 16, "LEN %d", place(Theme::px(100.0f))))
            len->set(static_cast<float>(n - 1) / 15.0f);
    }
    if (Parameter* tr = param("transpose")) {
        int n = static_cast<int>(Tb303::toUnits(Tb303::transpose, tr->value()));
        if (widgets::choiceRange("tr", "TRANSPOSE", n, -12, 12, "TR %+d", place(Theme::px(100.0f))))
            tr->set(static_cast<float>(n + 12) / 24.0f);
    }
}

void Tb303View::drawRandom(ImVec2 pos, ImVec2 size)
{
    // the abl3's page: a black panel with the scale, the four amounts, the root and the seed
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 end(pos.x + size.x, pos.y + size.y);
    const ImVec4 panel(0.04f, 0.04f, 0.05f, 1.0f), ink(0.93f, 0.93f, 0.95f, 1.0f);
    draw->AddRectFilled(pos, end, ImGui::GetColorU32(panel), Theme::px(6.0f));
    const Theme::PaletteScope palette(ink, panel);

    Parameter* rootP = param("rand.root");
    Parameter* scaleP = param("rand.scale");
    Parameter* octP = param("rand.oct");
    Parameter* seedP = param("rand.seed");
    if (!rootP || !scaleP || !octP || !seedP)
        return;
    const float pad = Theme::px(8.0f), gap = Theme::px(4.0f);
    const float top = pos.y + pad;
    const float titleH = Theme::px(14.0f);

    // the pattern these settings make, along the top
    const Parameter* lengthParam = param("length");
    const int length = lengthParam ? static_cast<int>(Tb303::toUnits(Tb303::length, lengthParam->value())) : 16;
    const Tb303Bank::Random settings = Tb303Bank::randomOf(params, voice);
    const Tb303Pattern preview = Tb303Bank::generate(settings, length);
    const float previewH = Theme::px(26.0f);
    const float cw = (size.x - 2.0f * pad) / 16.0f;
    for (int s = 0; s < 16; ++s) {
        const Tb303::Step& st = preview.steps[static_cast<std::size_t>(s)];
        const ImVec2 c0(pos.x + pad + static_cast<float>(s) * cw + Theme::px(1.0f), top);
        const ImVec2 c1(c0.x + cw - Theme::px(2.0f), top + previewH);
        draw->AddRectFilled(c0, c1, Theme::ink(s < length ? 0.14f : 0.05f), Theme::px(3.0f));
        char text[8];
        std::snprintf(text, sizeof text, "%s%s", st.gate ? keyNames[st.key % 13] : "-", st.gate && st.octave > 0 ? "'" : (st.gate && st.octave < 0 ? "," : ""));
        widgets::textCentered(c0, c1, text, Theme::px(11.0f), st.accent ? IM_COL32(255, 120, 60, 255) : Theme::ink(st.gate ? 0.95f : 0.4f));
        if (st.slide)
            draw->AddLine(ImVec2(c0.x + Theme::px(3.0f), c1.y - Theme::px(3.0f)), ImVec2(c1.x - Theme::px(3.0f), c1.y - Theme::px(3.0f)),
                          IM_COL32(120, 200, 255, 255), Theme::px(2.0f));
    }
    const float y0 = top + previewH + gap * 2.0f;
    const float bodyH = pos.y + size.y - pad - y0;

    // SCALE: the notes it may use as a little keyboard, and the octaves
    const float scaleW = size.x * 0.26f;
    widgets::textCentered(ImVec2(pos.x + pad, y0), ImVec2(pos.x + pad + scaleW, y0 + titleH), "SCALE", Theme::px(11.0f), Theme::ink(0.9f));
    const int whites[7] = {0, 2, 4, 5, 7, 9, 11};
    const int blacks[5] = {1, 3, 6, 8, 10};
    const float blackAt[5] = {0.5f, 1.5f, 3.5f, 4.5f, 5.5f};
    const float kw = (scaleW - 6.0f * gap) / 7.0f;
    const float kh = std::min(Theme::px(26.0f), (bodyH - titleH - 3.0f * gap) / 3.0f);
    int scale = scaleP->intValue();
    const auto noteKey = [&](int n, float x, float y) {
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        ImGui::PushID(800 + n);
        if (widgets::button("note", keyNames[n], ImVec2(kw, kh), (scale >> n) & 1)) {
            scale ^= 1 << n;
            scaleP->set(static_cast<float>(scale));
        }
        ImGui::PopID();
    };
    const float ky1 = y0 + titleH + gap;
    for (int b = 0; b < 5; ++b)
        noteKey(blacks[b], pos.x + pad + blackAt[b] * (kw + gap), ky1);
    for (int w = 0; w < 7; ++w)
        noteKey(whites[w], pos.x + pad + static_cast<float>(w) * (kw + gap), ky1 + kh + gap);
    int oct = octP->intValue();
    const char* octNames[3] = {"DOWN", "MID", "UP"};
    const float ow = (scaleW - 2.0f * gap) / 3.0f;
    for (int o = 0; o < 3; ++o) {
        ImGui::SetCursorScreenPos(ImVec2(pos.x + pad + static_cast<float>(o) * (ow + gap), ky1 + 2.0f * (kh + gap)));
        ImGui::PushID(820 + o);
        if (widgets::button("oct", octNames[o], ImVec2(ow, kh), (oct >> o) & 1)) {
            oct ^= 1 << o;
            octP->set(static_cast<float>(oct));
        }
        ImGui::PopID();
    }

    // NOTE, GATE, SLIDE, ACCENT: how much of each, as the abl3's four faders
    const char* amountNames[4] = {"NOTE", "GATE", "SLIDE", "ACCENT"};
    const char* amountKeys[4] = {"rand.note", "rand.gate", "rand.slide", "rand.accent"};
    const float fx = pos.x + pad + scaleW + Theme::px(14.0f);
    const float fw = size.x * 0.07f;
    for (int a = 0; a < 4; ++a) {
        Parameter* p = param(amountKeys[a]);
        if (!p) continue;
        const float x = fx + static_cast<float>(a) * (fw + gap);
        widgets::textCentered(ImVec2(x, y0), ImVec2(x + fw, y0 + titleH), amountNames[a], Theme::px(11.0f), Theme::ink(0.9f));
        char text[8];
        std::snprintf(text, sizeof text, "%.0f%%", static_cast<double>(p->value() * 100.0f));
        float v = p->value();
        ImGui::SetCursorScreenPos(ImVec2(x, y0 + titleH + gap));
        ImGui::PushID(840 + a);
        if (widgets::panelSlider("amt", ImVec2(fw, bodyH - titleH - gap), &v, widgets::CapColour::grey, false, text))
            p->set(v);
        ImGui::PopID();
    }

    // ROOT: the twelve notes round a circle; the one tapped is where the line centres
    const float rx = fx + 4.0f * (fw + gap) + Theme::px(14.0f);
    const float rootW = size.x * 0.24f;
    widgets::textCentered(ImVec2(rx, y0), ImVec2(rx + rootW, y0 + titleH), "ROOT", Theme::px(11.0f), Theme::ink(0.9f));
    const float cr = std::min(rootW, bodyH - titleH) * 0.5f - Theme::px(12.0f);
    const ImVec2 cc(rx + rootW * 0.5f, y0 + titleH + (bodyH - titleH) * 0.5f);
    const int root = rootP->intValue();
    draw->AddCircle(cc, cr * 0.55f, Theme::ink(0.7f), 40, Theme::px(1.5f));
    const float rootA = -3.14159265f * 0.5f + static_cast<float>(root) * 3.14159265f / 6.0f + 3.14159265f;   // C at the bottom
    draw->AddLine(cc, ImVec2(cc.x + std::cos(rootA) * cr * 0.5f, cc.y + std::sin(rootA) * cr * 0.5f), Theme::ink(0.9f), Theme::px(2.0f));
    const float bs = std::max(Theme::px(16.0f), cr * 0.34f);
    for (int n = 0; n < 12; ++n) {
        const float a = -3.14159265f * 0.5f + static_cast<float>(n) * 3.14159265f / 6.0f + 3.14159265f;
        ImGui::SetCursorScreenPos(ImVec2(cc.x + std::cos(a) * cr - bs * 0.5f, cc.y + std::sin(a) * cr - bs * 0.5f));
        ImGui::PushID(860 + n);
        if (widgets::button("root", keyNames[n], ImVec2(bs, bs), n == root))
            rootP->set(static_cast<float>(n));
        ImGui::PopID();
    }

    // the seed, and what to do with the result
    const float bx = rx + rootW + Theme::px(14.0f);
    const float bw = end.x - pad - bx;
    const float bh = std::min(Theme::px(34.0f), (bodyH - 4.0f * gap) / 5.0f);
    char seedText[24];
    std::snprintf(seedText, sizeof seedText, "SEED %d", seedP->intValue());
    widgets::textCentered(ImVec2(bx, y0), ImVec2(bx + bw, y0 + bh), seedText, Theme::px(12.0f), Theme::ink(0.95f));
    float by = y0 + bh + gap;
    ImGui::SetCursorScreenPos(ImVec2(bx, by));
    if (widgets::button("next", "NEXT SEED", ImVec2(bw, bh))) seedP->set(static_cast<float>(seedP->intValue() % 9999 + 1));
    by += bh + gap;
    ImGui::SetCursorScreenPos(ImVec2(bx, by));
    if (widgets::button("prev", "PREV SEED", ImVec2(bw, bh))) seedP->set(static_cast<float>(seedP->intValue() > 1 ? seedP->intValue() - 1 : 9999));
    by += bh + gap;
    ImGui::SetCursorScreenPos(ImVec2(bx, by));
    if (widgets::button("fix", "FIX SCALE", ImVec2(bw, bh)))   // the edited pattern's notes into the scale
        writePattern(Tb303Bank::fixScale(Tb303Bank::edited(params, voice), settings));
    by += bh + gap;
    ImGui::SetCursorScreenPos(ImVec2(bx, by));
    if (widgets::button("apply", "APPLY", ImVec2(bw, end.y - pad - by), true))   // the preview becomes the pattern
        writePattern(preview);
}
