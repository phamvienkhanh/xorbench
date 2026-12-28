#include <algorithm>
#include <cstdio>

#include "core/group_test.h"
#include "editor/editor.h"
#include "imgui_internal.h"

// Bảng bit vào, bit ra của node Diffusion Test.

namespace {

constexpr int levels = 20;

// 0% là màu nền, 50% là màu chính, càng gần 100% càng ngả sang màu cảnh báo.
ImU32 shareColor(const Theme& theme, int level)
{
    const float share = static_cast<float>(level) / levels;
    const ImVec4 low = ImGui::ColorConvertU32ToFloat4(theme.previewBg);
    const ImVec4 middle = ImGui::ColorConvertU32ToFloat4(theme.borderSelected);
    const ImVec4 high = ImGui::ColorConvertU32ToFloat4(theme.error);
    return ImGui::ColorConvertFloat4ToU32(share < 0.5f ? ImLerp(low, middle, 0.15f + share * 1.7f) : ImLerp(middle, high, share * 2 - 1));
}

int levelOf(int changed, int samples)
{
    return changed == 0 ? 0 : std::max((changed * levels + samples / 2) / samples, 1);
}

}  // namespace

void Editor::drawDiffusion()
{
    const auto result = static_cast<const GroupTestNode&>(*graph_.find(viewer_->node)).result();
    if (result == nullptr || result->diffusion == nullptr) {
        ImGui::TextDisabled("No results yet");
        return;
    }
    const Diffusion& diffusion = *result->diffusion;
    const int count = static_cast<int>(diffusion.rounds.size());
    const int chosen = diffusionRound_ < 0 ? count - 1 : std::min(diffusionRound_, count - 1);
    ImGui::TextWrapped("%s. %d input bits, %d output bits, %d samples for each input bit.", result->status.c_str(), diffusion.inputs, diffusion.outputs,
                       diffusion.samples);
    ImGui::Spacing();
    constexpr ImGuiTableFlags flags = ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingFixedFit;
    if (ImGui::BeginTable("rounds", 4, flags, ImVec2(330.0f * scale_, 0))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        const auto column = [](const char* name, const char* help) {
            ImGui::TableNextColumn();
            ImGui::TableHeader(name);
            ImGui::SetItemTooltip("%s", help);
        };
        for (const char* name : {"Round", "Changed", "Weakest bit", "Linked"})
            ImGui::TableSetupColumn(name);
        ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
        column("Round", "Click a round to see its map");
        column("Changed", "How many output bits change when one input bit is flipped. 50% is ideal");
        column("Weakest bit", "The input bit that changes the fewest output bits, and how many");
        column("Linked", "Pairs of an input bit and an output bit where one can change the other");
        for (int i = 0; i < count; ++i) {
            const Diffusion::Round& round = diffusion.rounds[static_cast<std::size_t>(i)];
            ImGui::PushID(i);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (ImGui::Selectable(std::to_string(i + 1).c_str(), i == chosen, ImGuiSelectableFlags_SpanAllColumns))
                diffusionRound_ = i;
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(shareText(round.average).c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%d (%s)", round.weakest, shareText(round.weakestShare).c_str());
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(shareText(round.linked).c_str());
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::SameLine();
    ImGui::BeginGroup();
    drawDiffusionMap(diffusion, diffusion.rounds[static_cast<std::size_t>(chosen)].changed);
    ImGui::EndGroup();
}

// Mỗi hàng là một bit vào, mỗi cột là một bit ra.
void Editor::drawDiffusionMap(const Diffusion& diffusion, const std::vector<std::uint16_t>& changed)
{
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float line = ImGui::GetTextLineHeight();
    ImVec2 at = ImGui::GetCursorScreenPos();
    for (const auto& [share, name] : {std::pair(0, "never changes"), std::pair(levels / 2, "half of the time, ideal"), std::pair(levels, "always changes")}) {
        draw->AddRectFilled(at, ImVec2(at.x + line, at.y + line), shareColor(theme_, share), 3.0f * scale_);
        draw->AddRect(at, ImVec2(at.x + line, at.y + line), withAlpha(theme_.previewText, 90), 3.0f * scale_);
        draw->AddText(ImVec2(at.x + line * 1.4f, at.y), theme_.titleText, name);
        at.x += line * 2.6f + ImGui::CalcTextSize(name).x;
    }
    ImGui::Dummy(ImVec2(at.x - ImGui::GetCursorScreenPos().x, line));
    ImGui::TextDisabled("Rows are input bits, columns are output bits. Bit 0 is the highest bit of the first byte.");

    const ImVec2 room = ImGui::GetContentRegionAvail();
    const float cell = std::clamp(std::min(room.x / static_cast<float>(diffusion.outputs), room.y / static_cast<float>(diffusion.inputs)), 1.0f, 24.0f * scale_);
    const ImVec2 size(cell * static_cast<float>(diffusion.outputs), cell * static_cast<float>(diffusion.inputs));
    ImGui::BeginChild("map", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    draw = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("cells", size);
    const auto outputs = static_cast<std::size_t>(diffusion.outputs);
    draw->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + size.y), shareColor(theme_, 0));
    for (int in = 0; in < diffusion.inputs; ++in) {
        const std::uint16_t* const row = changed.data() + static_cast<std::size_t>(in) * outputs;
        const float top = origin.y + static_cast<float>(in) * cell;
        // Các ô cạnh nhau cùng màu thì vẽ gộp.
        for (std::size_t out = 0; out < outputs;) {
            const int level = levelOf(row[out], diffusion.samples);
            std::size_t next = out + 1;
            while (next < outputs && levelOf(row[next], diffusion.samples) == level)
                ++next;
            if (level > 0)
                draw->AddRectFilled(ImVec2(origin.x + static_cast<float>(out) * cell, top), ImVec2(origin.x + static_cast<float>(next) * cell, top + cell),
                                    shareColor(theme_, level));
            out = next;
        }
    }
    // Vạch chia theo byte.
    if (cell >= 3)
        for (int byte = 1; byte * 8 < std::max(diffusion.inputs, diffusion.outputs); ++byte) {
            const float step = static_cast<float>(byte * 8) * cell;
            if (byte * 8 < diffusion.inputs)
                draw->AddLine(ImVec2(origin.x, origin.y + step), ImVec2(origin.x + size.x, origin.y + step), withAlpha(theme_.previewText, 60));
            if (byte * 8 < diffusion.outputs)
                draw->AddLine(ImVec2(origin.x + step, origin.y), ImVec2(origin.x + step, origin.y + size.y), withAlpha(theme_.previewText, 60));
        }
    if (ImGui::IsItemHovered()) {
        const ImVec2 mouse = ImGui::GetMousePos();
        const int in = std::clamp(static_cast<int>((mouse.y - origin.y) / cell), 0, diffusion.inputs - 1);
        const int out = std::clamp(static_cast<int>((mouse.x - origin.x) / cell), 0, diffusion.outputs - 1);
        const int times = changed[static_cast<std::size_t>(in) * outputs + static_cast<std::size_t>(out)];
        ImGui::SetTooltip("Input bit %d (byte %d)\nOutput bit %d (byte %d)\nChanged %d of %d times", in, in / 8, out, out / 8, times, diffusion.samples);
    }
    ImGui::EndChild();
}
