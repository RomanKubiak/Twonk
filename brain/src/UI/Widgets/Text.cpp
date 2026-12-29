#include "Text.hpp"

#include <cfloat>
#include <cmath>
#include <string>

/// @file Text.cpp
/// @brief Text measured and drawn.

namespace widgets {

ImVec2 textSize(const char* text, float fontSize)
{
    return ImGui::GetFont()->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text);
}

void text(ImVec2 pos, const char* text, float fontSize, ImU32 color)
{
    ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), fontSize, pos, color, text);
}

std::string fitted(const char* text, float fontSize, float room)
{
    // a box too small to mean anything (or none given) leaves the text as it is
    if (room < 12.0f || textSize(text, fontSize).x <= room + 0.5f) return text;
    std::string shown(text);
    const float dots = textSize("...", fontSize).x;
    while (!shown.empty() && textSize(shown.c_str(), fontSize).x + dots > room) {
        shown.pop_back();
        while (!shown.empty() && (static_cast<unsigned char>(shown.back()) & 0xC0) == 0x80) shown.pop_back();   // whole UTF-8 characters
    }
    while (!shown.empty() && shown.back() == ' ') shown.pop_back();
    return shown + "...";
}

void textCentered(ImVec2 min, ImVec2 max, const char* text, float fontSize, ImU32 color)
{
    const std::string shown = fitted(text, fontSize, max.x - min.x);
    const ImVec2 size = textSize(shown.c_str(), fontSize);
    widgets::text(ImVec2(std::floor((min.x + max.x - size.x) * 0.5f), std::floor((min.y + max.y - size.y) * 0.5f)),
                  shown.c_str(), fontSize, color);
}

void textLeft(ImVec2 min, ImVec2 max, const char* text, float fontSize, ImU32 color)
{
    const std::string shown = fitted(text, fontSize, max.x - min.x);
    const ImVec2 size = textSize(shown.c_str(), fontSize);
    widgets::text(ImVec2(min.x, std::floor((min.y + max.y - size.y) * 0.5f)), shown.c_str(), fontSize, color);
}

void textVertical(ImVec2 min, ImVec2 max, const char* text, float fontSize, ImU32 color)
{
    // cut the text until it fits along the box
    std::string shown(text);
    const float room = max.y - min.y;
    while (!shown.empty() && textSize(shown.c_str(), fontSize).x > room)
        shown.pop_back();
    const ImVec2 size = textSize(shown.c_str(), fontSize);
    const ImVec2 center((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f);

    // draw it level, then turn its vertices a quarter turn about the centre
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const int first = drawList->VtxBuffer.Size;
    drawList->AddText(ImGui::GetFont(), fontSize, ImVec2(center.x - size.x * 0.5f, center.y - size.y * 0.5f), color, shown.c_str());
    for (int i = first; i < drawList->VtxBuffer.Size; ++i) {
        ImVec2& p = drawList->VtxBuffer[i].pos;
        const ImVec2 d(p.x - center.x, p.y - center.y);
        p = ImVec2(center.x + d.y, center.y - d.x);
    }
}

}  // namespace widgets
