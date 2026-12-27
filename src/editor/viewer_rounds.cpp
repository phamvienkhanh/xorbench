#include <algorithm>
#include <cstdio>

#include "editor/editor.h"
#include "editor/plot.h"
#include "editor/widgets.h"
#include "misc/cpp/imgui_stdlib.h"
#include "project/group.h"

// Bảng và biểu đồ kết quả các vòng của nhóm lặp.

void Editor::drawRounds()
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
        // Đang ở trang biểu đồ thì các hàng của bảng có thể chưa được lọc lại.
        exported_ = toCsv(table, rounds_.sorted ? rounds_.rows : pickRows(table, rounds_.filter, rounds_.hideFailed && failures, RoundColumn, false));
        openProjectDialog(DialogPurpose::SaveCsv);
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%lld rounds%s", static_cast<long long>(result->ran), table.cut ? ", later rounds are not kept" : "");
    if (!result->error.empty())
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(theme_.errorText), "%s", result->error.c_str());

    if (changed) {
        rounds_.sorted = false;
        rounds_.series.reset();
    }
    if (!ImGui::BeginTabBar("pages"))
        return;
    if (ImGui::BeginTabItem("Table")) {
        drawRoundTable(end, failures);
        ImGui::EndTabItem();
    }
    if (viewer_ && !table.columns.empty() && ImGui::BeginTabItem("Chart")) {
        drawRoundChart(end, failures);
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
}

// Đóng cửa sổ và mở nhóm ở vòng này.
void Editor::showRound(GroupEndNode& end, std::int64_t round)
{
    end.view(round);
    openGroup_ = viewer_->node;
    viewer_.reset();
}

void Editor::drawRoundTable(GroupEndNode& end, bool failures)
{
    const RoundTable& table = rounds_.result->table;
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
        if (ImGuiTableSortSpecs* sort = ImGui::TableGetSortSpecs(); sort != nullptr && (sort->SpecsDirty || !rounds_.sorted)) {
            const int column = sort->SpecsCount > 0 ? sort->Specs[0].ColumnIndex : 0;
            rounds_.rows = pickRows(table, rounds_.filter, rounds_.hideFailed && failures,
                                    column == 0                                        ? static_cast<int>(RoundColumn)
                                    : column > static_cast<int>(table.columns.size()) ? static_cast<int>(ErrorColumn)
                                                                                       : column - 1,
                                    sort->SpecsCount > 0 && sort->Specs[0].SortDirection == ImGuiSortDirection_Descending);
            sort->SpecsDirty = false;
            rounds_.sorted = true;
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
                if (ImGui::Selectable(number, false, ImGuiSelectableFlags_SpanAllColumns))
                    showRound(end, row.round);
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
    ImGui::TextDisabled("%zu rows. Click a row to look at that round inside the group", rounds_.rows.size());
}

// Một cột của bảng vẽ theo số thứ tự vòng.
void Editor::drawRoundChart(GroupEndNode& end, bool failures)
{
    const RoundTable& table = rounds_.result->table;
    rounds_.charted = std::min(rounds_.charted, static_cast<int>(table.columns.size()) - 1);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Value");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(260.0f * scale_);
    if (ImGui::BeginCombo("##column", table.columns[static_cast<std::size_t>(rounds_.charted)].name.c_str())) {
        for (int i = 0; i < static_cast<int>(table.columns.size()); ++i) {
            ImGui::PushID(i);
            if (ImGui::Selectable(table.columns[static_cast<std::size_t>(i)].name.c_str(), i == rounds_.charted)) {
                rounds_.charted = i;
                rounds_.series.reset();
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    if (!rounds_.series)
        rounds_.series = seriesOf(table, pickRows(table, rounds_.filter, rounds_.hideFailed && failures, RoundColumn, false), rounds_.charted);
    const std::vector<RoundSeries::Point>& points = rounds_.series->points;
    if (points.empty()) {
        ImGui::TextDisabled("No values to draw");
        return;
    }
    const auto [low, high] = std::minmax_element(points.begin(), points.end(), [](const auto& a, const auto& b) { return a.value < b.value; });
    double sum = 0;
    for (const RoundSeries::Point& point : points)
        sum += point.value;
    ImGui::SameLine();
    ImGui::TextDisabled("Lowest %.10g in round %lld, highest %.10g in round %lld, average %.6g", low->value, static_cast<long long>(low->round) + 1,
                        high->value, static_cast<long long>(high->round) + 1, sum / static_cast<double>(points.size()));

    // Mọi giá trị như nhau thì đường nằm giữa khung.
    const bool flat = low->value == high->value;
    const double bottom = flat ? low->value - 1 : low->value;
    const double top = flat ? high->value + 1 : high->value;
    const std::int64_t first = points.front().round;
    const std::int64_t last = std::max(points.back().round, first + 1);
    const auto text = [](double value) {
        char out[32];
        std::snprintf(out, sizeof out, "%.6g", value);
        return std::string(out);
    };
    const std::string name = table.columns[static_cast<std::size_t>(rounds_.charted)].name;
    const std::string title = (rounds_.series->lengths ? "Length of " + name + " in bytes" : name) + ", by round";
    const auto [area, hovered] =
        drawPlotFrame(theme_, "rounds", title.c_str(), text(top).c_str(), ("round " + std::to_string(first + 1)).c_str(),
                      std::to_string(last + 1).c_str(), ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing() * 2, text(bottom).c_str());
    const float pad = 5.0f * scale_;  // chỗ cho dấu tròn ở mép
    const auto place = [&, area = area](const RoundSeries::Point& point) {
        return ImVec2(area.Min.x + pad + static_cast<float>(static_cast<double>(point.round - first) / static_cast<double>(last - first)) * (area.GetWidth() - pad * 2),
                      area.Max.y - pad - static_cast<float>((point.value - bottom) / (top - bottom)) * (area.GetHeight() - pad * 2));
    };
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImU32 color = theme_.borderSelected;
    // Mỗi đoạn vòng liền nhau là một đường. Nhiều điểm rơi vào cùng một cột pixel thì chỉ giữ thấp nhất và cao nhất.
    std::vector<ImVec2> path;
    const auto flush = [&] {
        if (path.size() == 1)
            draw->AddCircleFilled(path[0], 3.0f * scale_, color);
        else
            draw->AddPolyline(path.data(), static_cast<int>(path.size()), color, 2.0f * scale_);
        path.clear();
    };
    for (std::size_t i = 0; i < points.size();) {
        const ImVec2 start = place(points[i]);
        ImVec2 least = start;
        ImVec2 most = start;
        std::size_t next = i + 1;
        while (next < points.size() && points[next].round == points[next - 1].round + 1) {
            const ImVec2 p = place(points[next]);
            if (p.x >= start.x + 1.0f)
                break;
            least = p.y > least.y ? p : least;
            most = p.y < most.y ? p : most;
            ++next;
        }
        path.push_back(least);
        if (most.y != least.y)
            path.push_back(most);
        if (next < points.size() && points[next].round != points[next - 1].round + 1)
            flush();
        i = next;
    }
    flush();

    if (hovered) {
        const float x = ImGui::GetMousePos().x;
        const auto after = std::partition_point(points.begin(), points.end(), [&](const auto& point) { return place(point).x < x; });
        const auto near = after == points.end() || (after != points.begin() && x - place(*(after - 1)).x < place(*after).x - x) ? after - 1 : after;
        const ImVec2 at = place(*near);
        draw->AddLine(ImVec2(at.x, area.Min.y), ImVec2(at.x, area.Max.y), withAlpha(theme_.titleText, 90));
        draw->AddCircleFilled(at, 4.0f * scale_, color);
        const RoundTable::Row& row = table.rows[static_cast<std::size_t>(near->row)];
        std::string value = cellText(table, row, rounds_.charted, 32);
        std::replace(value.begin(), value.end(), '\n', ' ');
        ImGui::SetTooltip("Round %lld\n%s%s", static_cast<long long>(near->round) + 1, value.c_str(),
                          rounds_.series->lengths ? ("\n" + text(near->value) + " bytes").c_str() : "");
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            showRound(end, near->round);
            return;
        }
    }
    ImGui::TextDisabled("Click the chart to look at that round inside the group");
}
