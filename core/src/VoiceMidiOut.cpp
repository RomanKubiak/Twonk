#include "VoiceMidiOut.hpp"

#include "Parameters.hpp"
#include "Theme.hpp"
#include "Widgets.hpp"

#include <cstdio>
#include <string>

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
    const std::vector<std::string>& names = dest->options();
    if (widgets::choice("vdest", title, d, static_cast<int>(names.size()),
                        [&names](int i) { return names[static_cast<std::size_t>(i)]; }, ImVec2(destW, height)))
        dest->set(static_cast<float>(d));
    ImGui::BeginDisabled(d == 0 || d == 1);   // OFF, ODDY: no channel to choose
    ImGui::SetCursorScreenPos(ImVec2(pos.x + destW + gap, pos.y));
    int ch = channel->intValue();
    if (widgets::choiceRange("vch", "MIDI CHANNEL", ch, 1, 16, "CH %d", ImVec2(chW, height)))
        channel->set(static_cast<float>(ch));
    ImGui::EndDisabled();
    return destW + chW + gap;
}
