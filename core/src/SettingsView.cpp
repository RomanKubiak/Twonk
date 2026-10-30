#include "SettingsView.hpp"

#include "Theme.hpp"
#include "Widgets.hpp"

#include <cstddef>
#include <cstdio>

SettingsView::SettingsView(Engine& engine) : engine(engine) {}

void SettingsView::refresh()
{
    audioList = engine.audioDevices();
    midiList = engine.midiPorts();
    loaded = true;
}

void SettingsView::draw(ImVec2 pos, ImVec2 size)
{
    if (!loaded && engine.isRunning())
        refresh();

    // A wide, always-visible scrollbar: dragging it is far easier on the touch panel than flicking
    // the list itself (which also competes with the rows' tap handling).
    const float scrollbar = Theme::px(28.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, scrollbar);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, Theme::px(6.0f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, Theme::ink(Theme::idleAlpha * 0.6f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, Theme::ink(Theme::outlineAlpha));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, Theme::ink(Theme::touchedAlpha));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, Theme::ink(Theme::enabledAlpha));

    ImGui::SetCursorScreenPos(pos);
    ImGui::BeginChild("settings", size, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_AlwaysVerticalScrollbar);
    const ImVec2 origin = ImGui::GetCursorScreenPos();  // scroll-adjusted top-left

    const float pad = Theme::px(12.0f);
    const float gap = Theme::px(6.0f);
    const float rowHeight = Theme::px(42.0f);
    const float labelHeight = Theme::px(26.0f);
    const float width = size.x - 2.0f * pad - scrollbar;  // leave room for the scrollbar
    const float font = ImGui::GetFontSize();
    ImVec2 cursor(origin.x + pad, origin.y + pad);

    // Header: engine status on the left, a REFRESH button on the right.
    char status[96];
    if (engine.isRunning())
        std::snprintf(status, sizeof status, "ENGINE  %u Hz  %u ch", engine.sampleRate(), engine.channels());
    else
        std::snprintf(status, sizeof status, "ENGINE  stopped");
    Widgets::textLeft(cursor, ImVec2(cursor.x + width, cursor.y + rowHeight), status, font, Theme::ink(Theme::labelAlpha));
    const float refreshWidth = Theme::px(120.0f);
    ImGui::SetCursorScreenPos(ImVec2(origin.x + size.x - pad - scrollbar - refreshWidth, cursor.y));
    if (Widgets::button("refresh", "REFRESH", ImVec2(refreshWidth, rowHeight)))
        refresh();
    cursor.y += rowHeight + 2.0f * gap;

    // Audio output devices.
    Widgets::textLeft(cursor, ImVec2(cursor.x + width, cursor.y + labelHeight), "AUDIO OUTPUT", font, Theme::ink(Theme::labelAlpha));
    cursor.y += labelHeight;
    if (audioList.empty()) {
        Widgets::textLeft(cursor, ImVec2(cursor.x + width, cursor.y + rowHeight), "no devices", font, Theme::ink(Theme::outlineAlpha));
        cursor.y += rowHeight + gap;
    }
    for (std::size_t i = 0; i < audioList.size(); ++i) {
        ImGui::PushID(static_cast<int>(i));
        ImGui::SetCursorScreenPos(cursor);
        const bool current = static_cast<int>(i) == engine.currentAudioDevice();
        if (Widgets::button("audio", audioList[i].name.c_str(), ImVec2(width, rowHeight), current))
            engine.setAudioDevice(static_cast<int>(i));
        ImGui::PopID();
        cursor.y += rowHeight + gap;
    }
    cursor.y += gap;

    // MIDI output ports, with an explicit "none".
    Widgets::textLeft(cursor, ImVec2(cursor.x + width, cursor.y + labelHeight), "MIDI OUTPUT", font, Theme::ink(Theme::labelAlpha));
    cursor.y += labelHeight;
    ImGui::PushID(-1);
    ImGui::SetCursorScreenPos(cursor);
    if (Widgets::button("midinone", "(none)", ImVec2(width, rowHeight), engine.currentMidiPort() < 0))
        engine.setMidiPort(-1);
    ImGui::PopID();
    cursor.y += rowHeight + gap;
    for (std::size_t i = 0; i < midiList.size(); ++i) {
        ImGui::PushID(1000 + static_cast<int>(i));
        ImGui::SetCursorScreenPos(cursor);
        const bool current = static_cast<int>(i) == engine.currentMidiPort();
        if (Widgets::button("midi", midiList[i].c_str(), ImVec2(width, rowHeight), current))
            engine.setMidiPort(static_cast<int>(i));
        ImGui::PopID();
        cursor.y += rowHeight + gap;
    }

    // Set the content extent so the child scrolls if the lists overflow.
    ImGui::SetCursorScreenPos(cursor);
    ImGui::Dummy(ImVec2(width, gap));
    ImGui::EndChild();
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar(2);
}
