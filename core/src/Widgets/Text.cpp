#include "Widgets/Text.hpp"

#include <cfloat>
#include <cmath>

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

}  // namespace widgets
