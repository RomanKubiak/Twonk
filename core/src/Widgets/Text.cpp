#include "Widgets/Text.hpp"

#include <cfloat>
#include <cmath>
#include <string>

namespace widgets {

ImVec2 textSize(const char* text, float fontSize)
{
    return ImGui::GetFont()->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text);
}

void text(ImVec2 pos, const char* text, float fontSize, ImU32 color)
{
    ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), fontSize, pos, color, text);
}

void textCentered(ImVec2 min, ImVec2 max, const char* text, float fontSize, ImU32 color)
{
    const ImVec2 size = textSize(text, fontSize);
    widgets::text(ImVec2(std::floor((min.x + max.x - size.x) * 0.5f), std::floor((min.y + max.y - size.y) * 0.5f)),
                  text, fontSize, color);
}

void textLeft(ImVec2 min, ImVec2 max, const char* text, float fontSize, ImU32 color)
{
    const ImVec2 size = textSize(text, fontSize);
    widgets::text(ImVec2(min.x, std::floor((min.y + max.y - size.y) * 0.5f)), text, fontSize, color);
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
