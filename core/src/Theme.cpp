#include "Theme.hpp"

namespace {

const ImVec4 inkColor{0.07f, 0.09f, 0.15f, 1.0f};
const ImVec4 accentColor{1.0f, 0.36f, 0.12f, 1.0f};
const ImVec4 backgroundColor{1.0f, 1.0f, 1.0f, 1.0f};

ImVec4 withAlpha(const ImVec4& color, float alpha)
{
    return ImVec4(color.x, color.y, color.z, alpha);
}

}

void Theme::apply(float uiScale)
{
    currentScale = uiScale;

    ImGuiStyle& style = ImGui::GetStyle();
    style = ImGuiStyle();
    style.WindowPadding = ImVec2(0.0f, 0.0f);
    style.WindowBorderSize = 0.0f;
    style.ChildBorderSize = 0.0f;
    style.FrameRounding = 6.0f;
    style.GrabRounding = 6.0f;
    style.ScrollbarSize = 6.0f;
    style.ScrollbarRounding = 3.0f;
    style.ItemSpacing = ImVec2(6.0f, 6.0f);
    style.TouchExtraPadding = ImVec2(2.0f, 2.0f);
    style.ScaleAllSizes(uiScale);

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_WindowBg] = backgroundColor;
    colors[ImGuiCol_ChildBg] = backgroundColor;
    colors[ImGuiCol_PopupBg] = backgroundColor;
    colors[ImGuiCol_Text] = withAlpha(inkColor, textAlpha);
    colors[ImGuiCol_TextDisabled] = withAlpha(inkColor, labelAlpha * 0.6f);
    colors[ImGuiCol_Border] = withAlpha(inkColor, outlineAlpha);
    colors[ImGuiCol_FrameBg] = withAlpha(inkColor, idleAlpha);
    // touch screen: there is no hover, so hovered looks like idle
    colors[ImGuiCol_FrameBgHovered] = withAlpha(inkColor, idleAlpha);
    colors[ImGuiCol_FrameBgActive] = withAlpha(inkColor, touchedAlpha);
    colors[ImGuiCol_Button] = withAlpha(inkColor, idleAlpha);
    colors[ImGuiCol_ButtonHovered] = withAlpha(inkColor, idleAlpha);
    colors[ImGuiCol_ButtonActive] = withAlpha(inkColor, touchedAlpha);
    colors[ImGuiCol_ScrollbarBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
    colors[ImGuiCol_ScrollbarGrab] = withAlpha(inkColor, groupAlpha);
    colors[ImGuiCol_ScrollbarGrabHovered] = withAlpha(inkColor, groupAlpha);
    colors[ImGuiCol_ScrollbarGrabActive] = withAlpha(inkColor, touchedAlpha);
}

ImU32 Theme::background()
{
    return ImGui::GetColorU32(backgroundColor);
}

ImU32 Theme::ink(float alpha)
{
    return ImGui::GetColorU32(withAlpha(inkColor, alpha));
}

ImU32 Theme::accent(float alpha)
{
    return ImGui::GetColorU32(withAlpha(accentColor, alpha));
}

ImU32 Theme::onEnabled()
{
    return background();
}
