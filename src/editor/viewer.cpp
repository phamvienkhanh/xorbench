#include <algorithm>
#include <cstdio>

#include "editor/editor.h"
#include "editor/widgets.h"
#include "misc/cpp/imgui_stdlib.h"
#include "project/group.h"

// Cửa sổ lớn giữa màn hình, cho những dữ liệu cần nhiều chỗ hơn panel.
void Editor::openViewer(Viewer viewer)
{
    viewer_ = std::move(viewer);
    openViewer_ = true;
}

void Editor::drawViewer()
{
    if (openViewer_)
        ImGui::OpenPopup("###Viewer");
    openViewer_ = false;
    if (!viewer_)
        return;
    const bool alive = graph_.find(viewer_->node) != nullptr;
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(viewport->WorkSize.x * 0.86f, viewport->WorkSize.y * 0.86f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f * scale_, 14.0f * scale_));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 10.0f * scale_);
    bool open = true;
    const std::string title = (alive ? viewerTitle() : std::string("Viewer")) + "###Viewer";
    if (ImGui::BeginPopupModal(title.c_str(), &open,
                               ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse)) {
        const bool outside = ImGui::IsMouseClicked(ImGuiMouseButton_Left)
                             && !ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows
                                                      | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem
                                                      | ImGuiHoveredFlags_AllowWhenBlockedByPopup);
        const bool escaped = ImGui::IsKeyPressed(ImGuiKey_Escape) && !ImGui::IsAnyItemActive();
        if (alive)
            drawRoundTable();
        if (!alive || outside || escaped || !viewer_)
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    } else {
        viewer_.reset();
        rounds_ = {};
    }
    ImGui::PopStyleVar(2);
}

std::string Editor::viewerTitle() const
{
    const Node& node = *graph_.nodes().at(viewer_->node);
    return "Rounds of " + (node.name().empty() ? node.label() : node.name());
}

void Editor::drawRoundTable()
{
    const NodeId group = viewer_->node;
    auto& end = static_cast<GroupEndNode&>(*graph_.find(endOf(graph_, placed_, group, GroupRole::Outputs)));
    const std::shared_ptr<const RepeatResult> result = end.result();
    if (!result) {
        rounds_ = {};
        ImGui::TextDisabled("%s", end.busy() ? end.progress().c_str() : "No results yet");
        return;
    }
    const RoundTable& table = result->table;
    const bool failures = std::any_of(table.rows.begin(), table.rows.end(), [](const auto& row) { return !row.error.empty(); });

    bool changed = rounds_.result != result;
    rounds_.result = result;
    ImGui::SetNextItemWidth(260.0f * scale_);
    changed |= ImGui::InputTextWithHint("##filter", "Filter: text, hex or number", &rounds_.filter);
    if (failures) {
        ImGui::SameLine();
        changed |= ImGui::Checkbox("Hide failed", &rounds_.hideFailed);
    }
    ImGui::SameLine();
    if (ImGui::Button("Export CSV...")) {
        csv_ = toCsv(table, rounds_.rows);
        openProjectDialog(DialogPurpose::SaveCsv);
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%zu of %lld rounds%s", rounds_.rows.size(), static_cast<long long>(result->ran),
                        table.cut ? ", later rounds are not kept" : "");
    if (!result->error.empty())
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(theme_.errorText), "%s", result->error.c_str());

    const int columns = static_cast<int>(table.columns.size()) + (failures ? 2 : 1);
    constexpr ImGuiTableFlags flags = ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg
                                      | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable | ImGuiTableFlags_Sortable
                                      | ImGuiTableFlags_SizingFixedFit;
    const float hint = ImGui::GetTextLineHeightWithSpacing();
    // Số cột đổi thì phải là một bảng khác.
    if (ImGui::BeginTable(("rounds" + std::to_string(columns)).c_str(), columns, flags, ImVec2(0, -hint))) {
        ImGui::TableSetupScrollFreeze(1, 1);
        ImGui::TableSetupColumn("Round", ImGuiTableColumnFlags_DefaultSort);
        for (const RoundTable::Column& column : table.columns)
            ImGui::TableSetupColumn(column.name.c_str(), 0, isShort(column.type) ? 0.0f : 260.0f * scale_);
        if (failures)
            ImGui::TableSetupColumn("Error");
        ImGui::TableHeadersRow();
        if (ImGuiTableSortSpecs* sort = ImGui::TableGetSortSpecs(); sort != nullptr && (sort->SpecsDirty || changed)) {
            const int column = sort->SpecsCount > 0 ? sort->Specs[0].ColumnIndex : 0;
            rounds_.rows = pickRows(table, rounds_.filter, rounds_.hideFailed && failures,
                                    column == 0                                        ? static_cast<int>(RoundColumn)
                                    : column > static_cast<int>(table.columns.size()) ? static_cast<int>(ErrorColumn)
                                                                                       : column - 1,
                                    sort->SpecsCount > 0 && sort->Specs[0].SortDirection == ImGuiSortDirection_Descending);
            sort->SpecsDirty = false;
        }
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(rounds_.rows.size()));
        while (clipper.Step()) {
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                const RoundTable::Row& row = table.rows[static_cast<std::size_t>(rounds_.rows[static_cast<std::size_t>(i)])];
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                char number[32];
                std::snprintf(number, sizeof number, "%lld", static_cast<long long>(row.round) + 1);
                if (ImGui::Selectable(number, false, ImGuiSelectableFlags_SpanAllColumns)) {
                    end.view(row.round);
                    openGroup_ = group;
                    viewer_.reset();
                }
                for (int c = 0; c < static_cast<int>(table.columns.size()); ++c) {
                    ImGui::TableNextColumn();
                    std::string text = cellText(table, row, c, 64);
                    std::replace(text.begin(), text.end(), '\n', ' ');
                    ImGui::TextUnformatted(text.c_str());
                }
                if (failures) {
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(row.error.c_str());
                }
                if (!viewer_)
                    break;
            }
            if (!viewer_)
                break;
        }
        ImGui::EndTable();
    }
    ImGui::TextDisabled("Click a row to look at that round inside the group");
}
