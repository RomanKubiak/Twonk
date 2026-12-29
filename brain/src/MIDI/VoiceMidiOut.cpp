#include "VoiceMidiOut.hpp"

#include "MidiHub.hpp"
#include "CORE/Parameters.hpp"
#include "UI/Theme.hpp"
#include "UI/Widgets.hpp"

#include <cstdio>
#include <string>

/// @file VoiceMidiOut.cpp
/// @brief The choosers of a MIDI OUT (VoiceMidiOut.hpp).

bool midiOutChoice(const char* id, const char* title, int& destination, ImVec2 size, const char* prefix)
{
    const std::vector<int> list = MidiHub::outputChoices(destination);
    int at = 0;
    for (std::size_t i = 0; i < list.size(); ++i)
        if (list[i] == destination) at = static_cast<int>(i);
    const std::string before = prefix;
    if (!widgets::choice(id, title, at, static_cast<int>(list.size()),
                         [&](int i) { return before + MidiHub::destinationName(list[static_cast<std::size_t>(i)]); }, size))
        return false;
    destination = list[static_cast<std::size_t>(at)];
    return true;
}

float drawVoiceMidiOut(Parameters& params, int voice, ImVec2 pos, float height, float gap)
{
    const std::string p = "synth.v" + std::to_string(voice + 1) + ".midi";
    Parameter* dest = params.find(p + ".dest");
    Parameter* channel = params.find(p + ".channel");
    if (!dest || !channel)
        return 0.0f;
    const float destW = Theme::px(150.0f), chW = Theme::px(104.0f);
    char title[40];
    std::snprintf(title, sizeof title, "V%d  ->  MIDI OUT", voice + 1);
    ImGui::SetCursorScreenPos(pos);
    int d = dest->intValue();
    if (midiOutChoice("vdest", title, d, ImVec2(destW, height)))
        dest->set(static_cast<float>(d));
    ImGui::BeginDisabled(d == 0 || d == 1);   // OFF, ODDY: no channel to choose
    ImGui::SetCursorScreenPos(ImVec2(pos.x + destW + gap, pos.y));
    int ch = channel->intValue();
    if (widgets::choiceRange("vch", "MIDI CHANNEL", ch, 1, 16, "CH %d", ImVec2(chW, height)))
        channel->set(static_cast<float>(ch));
    ImGui::EndDisabled();
    return destW + chW + gap;
}
