#include "editor/plot.h"

#include <algorithm>

Plot drawPlotFrame(const Theme& theme, const char* id, const char* title, const char* top, const char* left, const char* right, float height,
                   const char* bottom)
{
    ImGui::TextUnformatted(title);
    const float line = ImGui::GetTextLineHeightWithSpacing();
    const float axis = std::max({ImGui::CalcTextSize("100.0%").x, ImGui::CalcTextSize(top).x, ImGui::CalcTextSize(bottom).x}) + ImGui::GetStyle().ItemSpacing.x;
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    const ImVec2 min(corner.x + axis, corner.y);
    const ImVec2 size(std::max(ImGui::GetContentRegionAvail().x - axis, 1.0f), std::max(height - line * 2, 40.0f));
    const ImVec2 max(min.x + size.x, min.y + size.y);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(min, max, theme.nodeBg);
    draw->AddLine(ImVec2(min.x, max.y), max, theme.previewText);
    draw->AddText(corner, theme.previewText, top);
    draw->AddText(ImVec2(corner.x, max.y - ImGui::GetTextLineHeight()), theme.previewText, bottom);
    ImGui::SetCursorScreenPos(min);
    ImGui::InvisibleButton(id, size);
    const bool hovered = ImGui::IsItemHovered();
    draw->AddText(ImVec2(min.x, max.y + 2), theme.previewText, left);
    draw->AddText(ImVec2(max.x - ImGui::CalcTextSize(right).x, max.y + 2), theme.previewText, right);
    ImGui::SetCursorScreenPos(ImVec2(corner.x, max.y + line + ImGui::GetStyle().ItemSpacing.y));
    ImGui::Dummy(ImVec2(0, 0));
    return {{min, max}, hovered};
}
