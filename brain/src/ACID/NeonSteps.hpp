#pragma once

#include "CELLS/SynthCell.hpp"
#include "CORE/Parameters.hpp"
#include "NOTES/NoteRecorder.hpp"
#include "NOTES/RecordStrip.hpp"
#include "UI/Widgets/Neon.hpp"
#include "UI/Widgets/Touch.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>

/// @file NeonSteps.hpp
/// @brief The step sequencer (NOTES/StepSeq.hpp) as the neon panels draw it: the ACID LAMA's and the VCS3's.

/// @brief A synth's step sequencer: the values of its page are bars to draw over. @p S: the synth (Lama, Vcs3).
template <class S> class NeonSteps {
public:
    static constexpr float width = 2000.0f, height = 520.0f;   ///< in its own units: how wide it likes to be for its height
    /// @brief Draw it over the whole of @p size and take its touches. @p owner: the synth's prefix ("lama.1"); @p edge: its frame.
    void draw(SynthCell<S>& synth, Parameters& params, const std::string& owner, ImVec2 pos, ImVec2 size, ImU32 edge)
    {
        using widgets::Neon;
        using N = Neon;
        const auto p = [&](int control) { return params.find(owner + "." + S::spec(control).key); };
        const auto sw = [&](int control) { const Parameter* q = p(control); return q ? q->intValue() : 0; };
        Neon ui;
        ui.fit(pos, size, size.x / (size.y / height), height);
        ui.stretch(0, size.x / (size.y / height) / width);
        ImGui::PushID("seq");
        ui.fill(0, 0, width, height, N::night);
        ui.frame(4, 4, width - 8, height - 8, N::tint(edge, 0.7f));
        static constexpr ImU32 pageHues[StepSeq::pages] = {N::pink, N::yellow, N::green};
        const int page = std::clamp(sw(S::sqPage), 0, StepSeq::pages - 1), length = std::clamp(sw(S::sqLength) + 1, 1, StepSeq::steps), now = synth.sqStepShown();
        const ImU32 hue = pageHues[page];
        const bool pitched = S::sqDestControl(sw(S::sqDest + page)) == -2;
        const float amount = p(S::sqAmount + page) ? p(S::sqAmount + page)->value() * 2.0f - 1.0f : 1.0f;
        const auto noteOf = [&](float v) {   // what a pitch page's bar sings
            static constexpr float octaves[3] = {1, 2, 5};
            static constexpr int shifts[3] = {12, 0, -12};
            return 48 + 12 * (sw(S::octave) - 2) + shifts[std::clamp(sw(S::sqTranspose), 0, 2)] + static_cast<int>(std::lround(amount * v * octaves[std::clamp(sw(S::sqRange), 0, 2)] * 12.0f));
        };

        // the pages, at the left: a tap shows one
        for (int pg = 0; pg < StepSeq::pages; ++pg) {
            ImGui::PushID(pg);
            const char letter[2] = {static_cast<char>('A' + pg), 0};
            if (ui.button("show", letter, 16, 16 + 92.0f * static_cast<float>(pg), 116, 84, pageHues[pg], pg == page, 8.0f))
                if (Parameter* q = p(S::sqPage)) q->set(static_cast<float>(pg));
            ui.write(S::positionName(S::sqDest + pg, sw(S::sqDest + pg)), 20, 90 + 92.0f * static_cast<float>(pg), 108, 2.0f, N::white);
            ImGui::PopID();
        }

        // the steps
        const float x0 = 146, stepW = (width - 16 - x0) / StepSeq::steps, barTop = 16, barH = 170;
        {   // the bars as one: a finger drawn along them sets each it passes
            ImGui::SetCursorScreenPos(ui.at(x0, barTop));
            ImGui::InvisibleButton("bars", ImVec2(ui.across(stepW * StepSeq::steps), ui.px(barH)));
            if (const widgets::touch::Hold hand = widgets::touch::hold(); hand.held) {
                const ImVec2 to = ui.under(hand.pos);
                const ImVec2 by(hand.delta.x / (ui.s * ui.wide), hand.delta.y / ui.s);
                const ImVec2 from = hand.began ? to : ImVec2(to.x - by.x, to.y - by.y);
                const int last = std::clamp(static_cast<int>((to.x - x0) / stepW), 0, StepSeq::steps - 1), firstStep = std::clamp(static_cast<int>((from.x - x0) / stepW), 0, StepSeq::steps - 1);
                for (int st = std::min(firstStep, last); st <= std::max(firstStep, last); ++st)
                    if (Parameter* q = p(S::sqKnob(page, st))) {
                        float v = std::clamp(1.0f - (to.y - barTop - 6) / (barH - 12), 0.0f, 1.0f);
                        if (pitched && sw(S::sqQuant) > 0) {   // onto the notes
                            static constexpr float octaves[3] = {1, 2, 5};
                            const float semis = octaves[std::clamp(sw(S::sqRange), 0, 2)] * 12.0f;
                            v = std::round(v * semis) / semis;
                        }
                        q->set(v);
                    }
            }
        }
        const double t = ImGui::GetTime();
        for (int st = 0; st < StepSeq::steps; ++st) {
            const float x = x0 + stepW * static_cast<float>(st), w = stepW - 6;
            const bool lit = st == now, in = st < length;
            const Parameter* const q = p(S::sqKnob(page, st));
            const float v = q ? q->value() : 0.0f, h = (barH - 12) * v;
            Parameter *const g = p(S::sqGate(st)), *const f = p(S::sqFlow(st));
            const int on = g ? g->intValue() : 2;
            const float shine = !in ? 0.15f : on == 0 ? 0.15f : on == 1 ? 0.4f : 1.0f;
            ImGui::PushID(st);
            ui.fill(x, barTop, w, barH, N::tint(st % 4 ? IM_COL32(20, 16, 50, 255) : IM_COL32(34, 22, 70, 255), 1.0f));
            ui.fill(x + 5, barTop + barH - 6 - h, w - 10, h, N::tint(hue, 0.45f * shine));
            ui.fill(x + 5, barTop + barH - 8 - h, w - 10, 5, N::tint(N::white, shine));
            char word[12];
            if (pitched) std::snprintf(word, sizeof word, "%s", note(noteOf(v)).c_str());
            else std::snprintf(word, sizeof word, "%.0f", static_cast<double>(v * amount * 100.0f));
            ui.write(word, x + 2, barTop + 16, w - 4, 3.0f, N::tint(N::white, std::max(0.3f, shine)));
            ui.frame(x, barTop, w, barH, lit ? N::white : N::tint(hue, in ? 0.5f : 0.2f), lit ? 4.0f : 2.0f, lit ? 9.0f : 0.0f);
            // the step's number is its JUMP; then SKIP / OFF / ON and STOP / CONT
            std::snprintf(word, sizeof word, "%d", st + 1);
            if (ui.button("jump", word, x, 192, w, 34, N::cyan, lit || t < jumped[static_cast<std::size_t>(st)], 3.0f)) {
                synth.sqJump(st);
                jumped[static_cast<std::size_t>(st)] = t + 0.18;
            }
            static constexpr const char* gates[3] = {"SKIP", "OFF", "ON"};
            if (g && ui.button("gate", gates[std::clamp(on, 0, 2)], x, 230, w, 34, on == 2 ? N::green : on == 1 ? N::violet : N::red, on == 2, 2.5f)) g->set(static_cast<float>(on == 2 ? 1 : on == 1 ? 0 : 2));
            const bool stops = f && f->intValue() == 0;
            if (f && ui.button("flow", stops ? "STOP" : "CONT", x, 268, w, 26, stops ? N::red : N::dim, stops, 2.0f)) f->set(stops ? 1.0f : 0.0f);
            if (st == rec::Recorder::get().cursor(owner)) widgets::recordCursor(ui.at(x, barTop), ui.at(x + w, 294));
            ImGui::PopID();
        }

        const auto cycle = [&](const char* id, int control, float x, float y, float w, float h, ImU32 c, const std::string& before = "") {
            Parameter* q = p(control);
            if (!q) return;
            const int n = S::spec(control).positions, v = q->intValue();
            ImGui::PushID(control);
            if (const int by = ui.stepper(id, before + S::positionName(control, v), x, y, w, h, c)) q->set(static_cast<float>((v + by + n) % n));
            ImGui::PopID();
        };
        // where each page goes, and how much of it
        ui.group("PAGES", 16, 304, 604, 204, N::pink);
        for (int pg = 0; pg < StepSeq::pages; ++pg) {
            const float y = 332 + 58.0f * static_cast<float>(pg);
            ui.write(std::string(1, static_cast<char>('A' + pg)), 24, y + 24, 36, 5.0f, pageHues[pg]);
            cycle("dest", S::sqDest + pg, 66, y, 280, 48, pageHues[pg]);
            if (Parameter* q = p(S::sqAmount + pg)) {
                float v = q->value();
                char word[16];
                std::snprintf(word, sizeof word, "%+.0f%%", static_cast<double>((v * 2.0f - 1.0f) * 100.0f));
                ImGui::PushID(pg + 40);
                if (ui.bar("amount", word, 356, y, 252, 48, pageHues[pg], v)) q->set(std::fabs(v - 0.5f) < 0.02f ? 0.5f : v);
                ImGui::PopID();
            }
        }
        ui.group("CLOCK", 632, 304, 330, 204, N::cyan);
        if (Parameter* q = p(S::sqClock)) {
            float v = q->value();
            char word[24];
            if (sw(S::sqSync) == 1) std::snprintf(word, sizeof word, "%s", StepSeq::divisionName(v));
            else std::snprintf(word, sizeof word, "%.1f HZ", static_cast<double>(StepSeq::hz(v)));
            if (ui.knob("clock", "RATE", word, 700, 408, 34, N::cyan, v, q->defaultValue())) q->set(v);
        }
        if (Parameter* q = p(S::sqWidth)) {
            float v = q->value();
            char word[16];
            std::snprintf(word, sizeof word, v >= 0.98f ? "TIED" : "%.0f%%", static_cast<double>(v * 100.0f));
            if (ui.knob("width", "LENGTH", word, 808, 408, 34, N::cyan, v, q->defaultValue())) q->set(v);
        }
        if (Parameter* q = p(S::sqSync))
            if (ui.button("sync", q->boolValue() ? "TEMPO" : "FREE", 866, 384, 88, 48, N::cyan, q->boolValue(), 2.5f)) q->set(q->boolValue() ? 0.0f : 1.0f);
        ui.group("PITCH", 974, 304, 330, 204, N::orange);
        cycle("t", S::sqTranspose, 986, 332, 306, 48, N::orange, "OCT ");
        cycle("r", S::sqRange, 986, 390, 306, 48, N::orange, "RANGE ");
        cycle("q", S::sqQuant, 986, 448, 306, 48, N::orange, "TO ");
        ui.group("ORDER", 1316, 304, 330, 204, N::yellow);
        cycle("d", S::sqDir, 1328, 332, 306, 48, N::yellow);
        if (Parameter* q = p(S::sqLength)) {
            float v = static_cast<float>(length) / 16.0f;
            if (ui.bar("len", std::to_string(length) + " STEPS", 1328, 390, 306, 48, N::yellow, v)) q->set(static_cast<float>(std::clamp(static_cast<int>(std::ceil(v * 16.0f)), 1, 16) - 1));
        }
        {
            char line[48];
            if (synth.sqHaltedShown() && now >= 0) std::snprintf(line, sizeof line, "STOPPED AT %d", now + 1);
            else if (now >= 0) std::snprintf(line, sizeof line, "STEP %d OF %d", now + 1, length);
            else std::snprintf(line, sizeof line, "STANDING");
            ui.write(line, 1328, 474, 306, 3.0f, N::white);
        }
        ui.group("RUN", 1658, 304, 326, 204, N::green);
        if (Parameter* q = p(S::sqRun))
            if (ui.button("run", q->boolValue() ? "STOP" : "START", 1670, 332, 302, 70, N::green, q->boolValue(), 6.0f)) q->set(q->boolValue() ? 0.0f : 1.0f);
        if (ui.button("reset", "RESET", 1670, 410, 146, 42, N::green, false, 3.0f)) synth.sqReset();
        if (ui.button("step", "STEP", 1826, 410, 146, 42, N::green, false, 3.0f)) synth.sqAdvance();
        if (ui.button("dice", "DICE THE PAGE", 1670, 460, 302, 38, hue, false, 2.5f))
            for (int st = 0; st < StepSeq::steps; ++st)
                if (Parameter* q = p(S::sqKnob(page, st))) {
                    float v = N::share(static_cast<int>(t * 977.0) + st * 31);
                    if (pitched) {   // a minor chord and its neighbours over the range
                        static constexpr float notes[10] = {0, 0, 0, 3, 5, 7, 7, 10, 12, 12};
                        static constexpr float octaves[3] = {1, 2, 5};
                        v = std::min(1.0f, notes[static_cast<int>(v * 9.99f)] / (12.0f * octaves[std::clamp(sw(S::sqRange), 0, 2)]));
                    }
                    q->set(v);
                }
        ui.scanlines(0, 0, width, height, 0.08f);
        ImGui::PopID();
    }

private:
    static std::string note(int n)
    {
        static constexpr const char* names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
        return std::string(names[(n % 12 + 12) % 12]) + std::to_string(n / 12 - 1);
    }
    std::array<double, 16> jumped{};   ///< until when a step's JUMP is lit
};
