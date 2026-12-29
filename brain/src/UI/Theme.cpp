#include "Theme.hpp"

/// @file Theme.cpp
/// @brief The inks, the accent and the scopes.

namespace {

// One ink on one background: the dark theme is the same two colours swapped, which is
// why every view gets it without knowing there is one.
constexpr ImVec4 lightInk{0.07f, 0.09f, 0.15f, 1.0f};
constexpr ImVec4 lightBackground{1.0f, 1.0f, 1.0f, 1.0f};
constexpr ImVec4 darkInk{0.90f, 0.92f, 0.95f, 1.0f};
constexpr ImVec4 darkBackground{0.08f, 0.09f, 0.12f, 1.0f};

ImVec4 inkColor = lightInk;
ImVec4 backgroundColor = lightBackground;

ImVec4 withAlpha(const ImVec4& color, float alpha)
{
    return ImVec4(color.x, color.y, color.z, alpha);
}

}

void Theme::setDark(bool on)
{
    dark = on;
    inkColor = on ? darkInk : lightInk;
    backgroundColor = on ? darkBackground : lightBackground;
    apply(currentScale);  // the ImGui colours are copies, so set them again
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

Theme::PaletteScope::PaletteScope(ImVec4 ink, ImVec4 background)
    : previousInk(inkColor)
    , previousBackground(backgroundColor)
{
    inkColor = ink;
    backgroundColor = background;
}

Theme::PaletteScope::~PaletteScope()
{
    inkColor = previousInk;
    backgroundColor = previousBackground;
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
    return ImGui::GetColorU32(withAlpha(currentAccent, alpha));
}

ImU32 Theme::onEnabled()
{
    return background();
}

ImU32 Theme::mix(ImU32 a, ImU32 b, float t)
{
    const ImVec4 from = ImGui::ColorConvertU32ToFloat4(a);
    const ImVec4 to = ImGui::ColorConvertU32ToFloat4(b);
    return ImGui::ColorConvertFloat4ToU32(ImVec4(from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t,
                                                 from.z + (to.z - from.z) * t, from.w + (to.w - from.w) * t));
}

ImU32 Theme::contrastOn(ImU32 color)
{
    const ImVec4 c = ImGui::ColorConvertU32ToFloat4(color);
    return 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z > 0.55f ? IM_COL32(17, 17, 17, 255) : IM_COL32_WHITE;
}

Theme::AccentScope::AccentScope(ImU32 color)
    : previous(currentAccent)
{
    currentAccent = ImGui::ColorConvertU32ToFloat4(color);
}

Theme::AccentScope::~AccentScope()
{
    currentAccent = previous;
}
