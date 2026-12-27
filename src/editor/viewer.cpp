#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <utility>

#include "editor/editor.h"
#include "editor/node_view.h"
#include "editor/widgets.h"
#include "imgui_internal.h"
#include "misc/cpp/imgui_stdlib.h"
#include "project/group.h"

// Cửa sổ lớn giữa màn hình, cho những dữ liệu cần nhiều chỗ hơn panel.
void Editor::openViewer(Viewer viewer, BytesPage page)
{
    viewer_ = viewer;
    bytes_ = {};
    bytes_.page = page;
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
        if (alive && viewer_->kind == ViewerKind::Rounds)
            drawRounds();
        else if (alive && (viewer_->kind == ViewerKind::Diff || viewer_->kind == ViewerKind::Changes))
            drawDiffViewer();
        else if (alive)
            drawByteViewer();
        if (!alive || outside || escaped || !viewer_)
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    } else {
        viewer_.reset();
        rounds_ = {};
        bytes_ = {};
    }
    ImGui::PopStyleVar(2);
}

std::string Editor::viewerTitle() const
{
    const Node& node = *graph_.nodes().at(viewer_->node);
    const std::string name = titleOf(viewer_->node);
    if (viewer_->kind == ViewerKind::Rounds)
        return "Rounds of " + name;
    if (viewer_->kind == ViewerKind::Diff)
        return name;
    if (viewer_->kind == ViewerKind::Changes)
        return name + ", " + node.outputs()[viewer_->port].shownName() + ": before and now";
    return name + ", " + (viewer_->input ? node.inputs()[viewer_->port].shownName() : node.outputs()[viewer_->port].shownName())
           + ": " + std::to_string(portData(viewer_->node, viewer_->input, viewer_->port).size()) + " bytes";
}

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

namespace {

constexpr int viewerColumns = 16;
constexpr std::size_t maxMatches = 100'000;

ImVec2 moved(ImVec2 p, float x, float y)
{
    return ImVec2(p.x + x, p.y + y);
}

}  // namespace

// Dữ liệu của một input (nối dây thì lấy từ dây) hoặc một output.
const Bytes& Editor::portData(NodeId id, bool input, int port) const
{
    const Node& node = *graph_.nodes().at(id);
    if (!input)
        return node.outputValue(port);
    return graph_.linkTo(id, port) != nullptr ? node.inputValue(port) : node.inputs()[port].local;
}

void Editor::jumpTo(std::size_t begin, std::size_t size)
{
    bytes_.anchor = begin;
    bytes_.caret = begin + std::max<std::size_t>(size, 1) - 1;
    bytes_.follow = true;
}

void Editor::drawByteViewer()
{
    const Bytes& data = portData(viewer_->node, viewer_->input, viewer_->port);
    if (data.empty()) {
        ImGui::TextDisabled("No data");
        return;
    }
    if (!ImGui::BeginTabBar("pages"))
        return;
    const std::optional<BytesPage> go = std::exchange(bytes_.page, std::nullopt);
    const auto page = [&](const char* name, BytesPage which, void (Editor::*content)(const Bytes&)) {
        if (!ImGui::BeginTabItem(name, nullptr, go == which ? ImGuiTabItemFlags_SetSelected : 0))
            return;
        (this->*content)(data);
        ImGui::EndTabItem();
    };
    page("Bytes", BytesPage::Bytes, &Editor::drawBytesPage);
    page("Text", BytesPage::Text, &Editor::drawTextPage);
    page("Statistics", BytesPage::Statistics, &Editor::drawStatisticsPage);
    page("Blocks", BytesPage::Blocks, &Editor::drawBlocksPage);
    page("Picture", BytesPage::Picture, &Editor::drawPicturePage);
    page("Columns", BytesPage::Columns, &Editor::drawColumnsPage);
    ImGui::EndTabBar();
}

namespace {

// Khung biểu đồ: tên ở trên, mức cao nhất và thấp nhất ghi ở bên trái, chú thích trục ngang ở dưới.
struct Plot {
    ImRect area;
    bool hovered;
};

Plot drawPlotFrame(const Theme& theme, const char* id, const char* title, const char* top, const char* left, const char* right, float height,
                   const char* bottom = "0")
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

}  // namespace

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

// Giữ dữ liệu đang xem cho việc chạy nền, kể cả khi node đổi hoặc bị xóa.
SharedBytes Editor::keepViewed(const Bytes& data) const
{
    const Node& node = *graph_.nodes().at(viewer_->node);
    const SharedBytes& kept = viewer_->input ? node.sharedInput(viewer_->port) : node.sharedOutput(viewer_->port);
    return kept && kept->data() == data.data() ? kept : share(Bytes(data));
}

// Entropy dọc theo dữ liệu, và khoảng cách mà dữ liệu hay lặp lại.
void Editor::drawStatisticsPage(const Bytes& data)
{
    if (bytes_.studied != data.data() && !bytes_.studying.valid()) {
        bytes_.statistics.reset();
        bytes_.studied = data.data();
        bytes_.studying = std::async(std::launch::async, [kept = keepViewed(data)] { return study(*kept); });
    }
    if (bytes_.studying.valid() && bytes_.studying.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        bytes_.statistics = bytes_.studying.get();
    if (!bytes_.statistics) {
        ImGui::TextDisabled("Working...");
        return;
    }
    const Statistics& shown = *bytes_.statistics;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImU32 color = theme_.borderSelected;
    const float half = (ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing() * 3) * 0.5f;

    ImGui::TextDisabled("%zu bytes, entropy %.2f of 8 bits per byte", data.size(), entropyOf(shown.counts, data.size()));
    char title[128];
    std::snprintf(title, sizeof title, "Entropy along the data, in windows of %zu bytes", shown.window);
    const auto [line, overLine] = drawPlotFrame(theme_, "entropy", title, "8 bits", "0", std::to_string(data.size()).c_str(), half);
    // Điểm nằm ở giữa đoạn của nó.
    const auto place = [&, line = line](std::size_t i) {
        const double middle = static_cast<double>(i * shown.step) + static_cast<double>(shown.window) * 0.5;
        return ImVec2(line.Min.x + static_cast<float>(middle / static_cast<double>(data.size())) * line.GetWidth(),
                      line.Max.y - shown.entropy[i] / 8.0f * (line.GetHeight() - 4.0f * scale_));
    };
    std::vector<ImVec2> path;
    for (std::size_t i = 0; i < shown.entropy.size(); ++i)
        path.push_back(place(i));
    if (path.size() == 1)
        draw->AddCircleFilled(path[0], 4.0f * scale_, color);
    draw->AddPolyline(path.data(), static_cast<int>(path.size()), color, 2.0f * scale_);
    if (overLine) {
        const float x = ImGui::GetMousePos().x;
        const auto near = std::min_element(path.begin(), path.end(), [x](ImVec2 a, ImVec2 b) { return std::abs(a.x - x) < std::abs(b.x - x); });
        const auto i = static_cast<std::size_t>(near - path.begin());
        const std::size_t begin = i * shown.step;
        draw->AddLine(ImVec2(near->x, line.Min.y), ImVec2(near->x, line.Max.y), withAlpha(theme_.titleText, 90));
        draw->AddCircleFilled(*near, 4.0f * scale_, color);
        ImGui::SetTooltip("Bytes %zu to %zu\n%.2f bits per byte\nClick to see these bytes", begin, begin + shown.window - 1,
                          static_cast<double>(shown.entropy[i]));
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            jumpTo(begin, shown.window);
            bytes_.page = BytesPage::Bytes;
        }
    }

    ImGui::Spacing();
    if (shown.same.empty()) {
        ImGui::TextDisabled("Too short to look for repeating distances");
        return;
    }
    const float most = std::max(*std::max_element(shown.same.begin(), shown.same.end()), 0.01f);
    char top[16];
    std::snprintf(top, sizeof top, "%.1f%%", static_cast<double>(most) * 100);
    const auto [bars, overBars] = drawPlotFrame(theme_, "same", "Bytes equal to the byte a distance later", top, "distance 1",
                                                std::to_string(shown.same.size()).c_str(), half);
    const float width = bars.GetWidth() / static_cast<float>(shown.same.size());
    const int over = overBars
                         ? std::clamp(static_cast<int>((ImGui::GetMousePos().x - bars.Min.x) / width), 0, static_cast<int>(shown.same.size()) - 1)
                         : -1;
    for (std::size_t i = 0; i < shown.same.size(); ++i) {
        const float x = bars.Min.x + width * static_cast<float>(i);
        const float height = shown.same[i] / most * (bars.GetHeight() - 4.0f * scale_);
        const float thick = std::clamp(width - 2.0f * scale_, 1.0f, 24.0f * scale_);
        draw->AddRectFilled(ImVec2(x, bars.Max.y - height), ImVec2(x + thick, bars.Max.y),
                            static_cast<int>(i) == over ? theme_.titleText : color);
    }
    if (over >= 0) {
        ImGui::SetTooltip("Distance %d\n%.2f%% of bytes are equal\nRandom data gives about 0.39%%\nClick to see columns of this length", over + 1,
                          static_cast<double>(shown.same[static_cast<std::size_t>(over)]) * 100);
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            bytes_.columnWidth = over + 1;
            bytes_.page = BytesPage::Columns;
        }
    }
    ImGui::TextDisabled("Peaks at multiples of a number suggest a repeating XOR key or records of that length");
}

// Mỗi khối là một ô, khối giống nhau cùng màu. Dữ liệu mã hóa bằng ECB để lộ các vùng lặp lại.
namespace {

constexpr int hues = 8;

// Các màu phân biệt được với nhau và với nền của theme, luôn dùng theo thứ tự này.
ImU32 hueOf(const Theme& theme, int index)
{
    const ImVec4 surface = ImGui::ColorConvertU32ToFloat4(theme.nodeBg);
    const bool dark = surface.x + surface.y + surface.z < 1.5f;
    constexpr ImU32 onDark[hues] = {IM_COL32(51, 140, 237, 255), IM_COL32(231, 102, 36, 255), IM_COL32(0, 168, 136, 255),
                                    IM_COL32(210, 142, 5, 255),  IM_COL32(226, 77, 139, 255), IM_COL32(10, 172, 35, 255),
                                    IM_COL32(152, 135, 239, 255), IM_COL32(235, 98, 99, 255)};
    constexpr ImU32 onLight[hues] = {IM_COL32(37, 125, 224, 255), IM_COL32(244, 114, 48, 255), IM_COL32(0, 184, 148, 255),
                                     IM_COL32(242, 166, 0, 255),  IM_COL32(238, 127, 172, 255), IM_COL32(0, 138, 23, 255),
                                     IM_COL32(106, 76, 226, 255), IM_COL32(236, 70, 71, 255)};
    return (dark ? onDark : onLight)[index];
}

// Cách tô màu của trang Picture.
constexpr const char* pictureKinds[] = {"00", "Printable text", "Other below 80", "80 to FE", "FF"};

int kindOf(std::uint8_t byte)
{
    if (byte == 0 || byte == 0xFF)
        return byte == 0 ? 0 : 4;
    if (byte >= 0x80)
        return 3;
    return byte >= 0x20 && byte < 0x7F ? 1 : 2;
}

ImU32 kindColor(const Theme& theme, int kind)
{
    return kind == 0 ? withAlpha(theme.previewText, 45) : kind == 4 ? theme.titleText : hueOf(theme, kind - 1);
}

}  // namespace

// Mỗi byte là một điểm, để nhìn ra cấu trúc bằng mắt: đúng độ rộng thì các hàng thẳng cột.
void Editor::drawPicturePage(const Bytes& data)
{
    constexpr std::size_t most = std::size_t{4} << 20;
    const float field = 110.0f * scale_;
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Bytes per row");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(field);
    if (ImGui::InputInt("##width", &bytes_.pictureWidth, 1, 16))
        bytes_.pictureWidth = std::clamp(bytes_.pictureWidth, 8, 4096);
    ImGui::SetItemTooltip("Change it until the rows line up");
    ImGui::SameLine();
    ImGui::TextUnformatted("Dot size");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(field);
    ImGui::SliderInt("##dot", &bytes_.pictureDot, 3, 12, "%d", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SameLine();
    ImGui::TextUnformatted("Color by");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(field * 1.4f);
    ImGui::Combo("##color", &bytes_.pictureByKind, "Value\0Kind of byte\0");
    if (data.size() > most) {
        ImGui::SameLine();
        ImGui::TextDisabled("first 4 MB");
    }

    // Độ sáng chỉ có 32 mức, để các byte gần giống nhau cạnh nhau vẽ gộp được.
    const bool byKind = bytes_.pictureByKind == 1;
    const auto shadeOf = [&](std::uint8_t byte) { return byKind ? kindOf(byte) : byte >> 3; };
    const auto colorOf = [&](int shade) {
        const int gray = shade * 255 / 31;
        return byKind ? kindColor(theme_, shade) : IM_COL32(gray, gray, gray, 255);
    };

    const float side = 250.0f * scale_;
    const ImVec2 room = ImGui::GetContentRegionAvail();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme_.nodeBg);
    ImGui::BeginChild("picture", ImVec2(room.x - side - ImGui::GetStyle().ItemSpacing.x, room.y), ImGuiChildFlags_Borders,
                      ImGuiWindowFlags_HorizontalScrollbar);
    ImGui::PopStyleColor();
    const std::size_t count = std::min(data.size(), most);
    const std::size_t perRow = static_cast<std::size_t>(bytes_.pictureWidth);
    const float dot = static_cast<float>(bytes_.pictureDot);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 clipMin = draw->GetClipRectMin();
    const ImVec2 clipMax = draw->GetClipRectMax();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>((count + perRow - 1) / perRow), dot);
    while (clipper.Step())
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            const ImVec2 left = ImGui::GetCursorScreenPos();
            const std::size_t first = static_cast<std::size_t>(row) * perRow;
            const std::size_t size = std::min(perRow, count - first);
            const auto column = [&](float x) { return static_cast<std::size_t>(std::max((x - left.x) / dot, 0.0f)); };
            const std::size_t end = std::min(column(clipMax.x) + 1, size);
            for (std::size_t i = column(clipMin.x); i < end;) {
                const int shade = shadeOf(data[first + i]);
                std::size_t next = i + 1;
                while (next < end && shadeOf(data[first + next]) == shade)
                    ++next;
                draw->AddRectFilled(moved(left, static_cast<float>(i) * dot, 0), moved(left, static_cast<float>(next) * dot, dot), colorOf(shade));
                i = next;
            }
            ImGui::PushID(row);
            ImGui::InvisibleButton("row", ImVec2(static_cast<float>(size) * dot, dot));
            ImGui::PopID();
            if (!ImGui::IsItemHovered())
                continue;
            const std::size_t at = first + std::min(column(ImGui::GetMousePos().x), size - 1);
            ImGui::SetTooltip("Offset %zu (0x%zX), row %d, column %zu\n%02X\nClick to see this byte", at, at, row, at - first, data[at]);
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                jumpTo(at, 1);
                bytes_.page = BytesPage::Bytes;
            }
        }
    ImGui::PopStyleVar();
    ImGui::EndChild();

    ImGui::SameLine();
    ImGui::BeginChild("legend", ImVec2(side, room.y));
    const auto swatch = [&](ImU32 color, const char* name) {
        const ImVec2 corner = ImGui::GetCursorScreenPos();
        const float size = ImGui::GetTextLineHeight();
        ImGui::GetWindowDrawList()->AddRectFilled(corner, moved(corner, size, size), color, 3.0f * scale_);
        ImGui::GetWindowDrawList()->AddRect(corner, moved(corner, size, size), withAlpha(theme_.previewText, 90), 3.0f * scale_);
        ImGui::Dummy(ImVec2(size, size));
        ImGui::SameLine();
        ImGui::TextUnformatted(name);
    };
    if (byKind) {
        for (int kind = 0; kind < static_cast<int>(std::size(pictureKinds)); ++kind)
            swatch(kindColor(theme_, kind), pictureKinds[kind]);
    } else {
        swatch(colorOf(0), "00");
        swatch(colorOf(16), "80");
        swatch(colorOf(31), "FF");
    }
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, theme_.previewText);
    ImGui::TextWrapped("%s", "Each dot is one byte. Records, tables and raw images show as columns when the row length is right; "
                             "encrypted and compressed data looks like noise.");
    ImGui::PopStyleColor();
    ImGui::EndChild();
}

// Dữ liệu dạng text, có số dòng; dòng dài thì tự xuống hàng.
void Editor::drawTextPage(const Bytes& data)
{
    const float letter = ImGui::CalcTextSize("0").x;  // chữ rộng bằng nhau
    const float gutter = letter * 9.0f;
    const float room = ImGui::GetContentRegionAvail().x - gutter - ImGui::GetStyle().ScrollbarSize - ImGui::GetStyle().WindowPadding.x * 2;
    const std::pair<const std::uint8_t*, std::size_t> wanted(data.data(), static_cast<std::size_t>(std::max(room / letter, 20.0f)));
    if (bytes_.wrapped != wanted) {
        bytes_.wrapped = wanted;
        bytes_.rows = textRows(data, wanted.second);
    }
    const auto last = std::find_if(bytes_.rows.rbegin(), bytes_.rows.rend(), [](const TextRow& row) { return row.line != 0; });
    ImGui::TextDisabled("%u lines, %zu bytes%s", last->line, data.size(), data.size() > maxTextBytes ? ", showing the first 4 MB" : "");

    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme_.nodeBg);
    ImGui::BeginChild("text", ImVec2(0, 0), ImGuiChildFlags_Borders);
    ImGui::PopStyleColor();
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(bytes_.rows.size()));
    while (clipper.Step())
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
            const TextRow& row = bytes_.rows[static_cast<std::size_t>(i)];
            ImGui::PushID(i);
            if (ImGui::Selectable("##row") && row.size > 0) {
                jumpTo(row.begin, row.size);
                bytes_.page = BytesPage::Bytes;
            }
            ImGui::SetItemTooltip("Offset %u\nClick to see these bytes", row.begin);
            ImGui::PopID();
            ImGui::SameLine(0, 0);
            const float left = ImGui::GetStyle().WindowPadding.x;
            ImGui::SetCursorPosX(left);
            if (row.line != 0)
                ImGui::TextDisabled("%7u", row.line);
            else
                ImGui::TextUnformatted("");
            ImGui::SameLine(left + gutter);
            ImGui::TextUnformatted(rowText(data, row).c_str());
        }
    ImGui::EndChild();
}

// Mỗi cột của các bản ghi dài bằng nhau: cột nào đứng yên, cột nào đổi.
void Editor::drawColumnsPage(const Bytes& data)
{
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Record length");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(110.0f * scale_);
    if (ImGui::InputInt("##length", &bytes_.columnWidth, 1, 16))
        bytes_.columnWidth = std::clamp(bytes_.columnWidth, 1, 4096);
    ImGui::SetItemTooltip("Peaks in Statistics suggest a length; click one to open it here");

    const std::pair<const std::uint8_t*, int> wanted(data.data(), bytes_.columnWidth);
    if (bytes_.columned != wanted) {
        bytes_.columned = wanted;
        bytes_.columns = studyColumns(data, static_cast<std::size_t>(bytes_.columnWidth));
    }
    const std::vector<ColumnStats>& columns = bytes_.columns;
    const std::size_t rows = columns.front().rows;
    ImGui::SameLine();
    ImGui::TextDisabled("%zu records%s", rows, data.size() > maxColumnBytes ? " in the first 4 MB" : "");
    if (rows < 2) {
        ImGui::TextDisabled("Too short for two records of this length");
        return;
    }

    // Ít bản ghi thì entropy không thể tới 8, nên mức cao nhất là mức có thể đạt được.
    const double limit = std::log2(static_cast<double>(std::min<std::size_t>(rows, 256)));
    char top[16];
    std::snprintf(top, sizeof top, "%.1f", limit);
    const float height = (ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing() * 2) * 0.6f;
    const auto [bars, hovered] = drawPlotFrame(theme_, "columns", "How much each byte of a record changes, in bits of entropy", top, "byte 0",
                                               std::to_string(columns.size() - 1).c_str(), height);
    const float width = bars.GetWidth() / static_cast<float>(columns.size());
    const auto over = static_cast<std::size_t>(
        std::clamp((ImGui::GetMousePos().x - bars.Min.x) / width, 0.0f, static_cast<float>(columns.size() - 1)));
    ImDrawList* draw = ImGui::GetWindowDrawList();
    for (std::size_t i = 0; i < columns.size(); ++i) {
        const float x = bars.Min.x + width * static_cast<float>(i);
        const float tall = std::max(static_cast<float>(columns[i].entropy / limit) * (bars.GetHeight() - 4.0f * scale_), 2.0f * scale_);
        draw->AddRectFilled(ImVec2(x, bars.Max.y - tall), ImVec2(x + std::clamp(width - 2.0f * scale_, 1.0f, 24.0f * scale_), bars.Max.y),
                            hovered && i == over ? theme_.titleText : theme_.borderSelected);
    }
    if (hovered) {
        const ColumnStats& column = columns[over];
        ImGui::SetTooltip("Byte %zu of each record\n%.2f bits of entropy, %zu different values\nMost common: %02X, %.1f%% of records\nClick to see the first one",
                          over, column.entropy, column.distinct, column.common,
                          static_cast<double>(column.count) * 100 / static_cast<double>(column.rows));
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            jumpTo(over, 1);
            bytes_.page = BytesPage::Bytes;
        }
    }

    // Các cột đứng yên cạnh nhau gộp thành một dòng.
    ImGui::TextUnformatted("Bytes that never change");
    ImGui::BeginChild("still", ImVec2(0, 0));
    bool any = false;
    for (std::size_t i = 0; i < columns.size();) {
        std::size_t end = i;
        Bytes same;
        for (; end < columns.size() && columns[end].distinct == 1; ++end)
            same.push_back(columns[end].common);
        if (same.empty()) {
            ++i;
            continue;
        }
        any = true;
        const std::string place = std::to_string(i) + (same.size() > 1 ? " to " + std::to_string(end - 1) : "");
        ImGui::TextWrapped("%s:  %s", place.c_str(), hexText(same, " ").c_str());
        i = end;
    }
    if (!any)
        ImGui::TextDisabled("None");
    ImGui::EndChild();
}

void Editor::drawBlocksPage(const Bytes& data)
{
    const float field = 110.0f * scale_;
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Block size");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(field);
    if (ImGui::InputInt("##size", &bytes_.blockSize))
        bytes_.blockSize = std::clamp(bytes_.blockSize, 1, 4096);
    ImGui::SameLine();
    ImGui::TextUnformatted("Blocks per row");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(field);
    if (ImGui::InputInt("##row", &bytes_.blocksPerRow))
        bytes_.blocksPerRow = std::clamp(bytes_.blocksPerRow, 0, 1024);
    ImGui::SetItemTooltip("0 fits the window. For a picture, use its width in bytes divided by the block size.");

    const std::pair<const std::uint8_t*, int> wanted(data.data(), bytes_.blockSize);
    if (bytes_.mapped != wanted && !bytes_.mapping.valid()) {
        bytes_.blocks.reset();
        bytes_.lit = 0;
        bytes_.mapped = wanted;
        bytes_.mapping = std::async(std::launch::async, [kept = keepViewed(data), size = static_cast<std::size_t>(bytes_.blockSize)] {
            return mapBlocks(*kept, size);
        });
    }
    if (bytes_.mapping.valid() && bytes_.mapping.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        bytes_.blocks = bytes_.mapping.get();
    if (!bytes_.blocks) {
        ImGui::TextDisabled("Working...");
        return;
    }
    const BlockMap& map = *bytes_.blocks;
    std::size_t inGroups = 0;
    for (const BlockMap::Group& group : map.repeated)
        inGroups += group.count;
    ImGui::SameLine();
    ImGui::TextDisabled("%zu of %zu%s blocks appear more than once", inGroups, map.groups.size(), map.cut ? " first" : "");
    if (map.groups.empty()) {
        ImGui::TextDisabled("The data is shorter than one block");
        return;
    }

    // Tám nhóm đông nhất có màu riêng, các nhóm còn lại chung một màu xám: nhiều màu hơn thì mắt không phân biệt được.
    const std::uint32_t lit = bytes_.lit;
    const auto colorOf = [&](std::uint32_t group) {
        const ImU32 color = group == 0 ? withAlpha(theme_.previewText, 45)
                            : group <= hues ? hueOf(theme_, static_cast<int>(group) - 1)
                                            : withAlpha(theme_.previewText, 170);
        return lit == 0 || group == lit ? color : withAlpha(color, group == 0 ? 25 : 60);
    };
    const auto blockHex = [&](std::size_t block) {
        const auto from = data.begin() + static_cast<std::ptrdiff_t>(block * map.blockSize);
        const std::size_t shown = std::min<std::size_t>(map.blockSize, 16);
        return hexText(Bytes(from, from + static_cast<std::ptrdiff_t>(shown)), " ") + (shown < map.blockSize ? " ..." : "");
    };
    std::uint32_t over = 0;

    const float side = 250.0f * scale_;
    const ImVec2 room = ImGui::GetContentRegionAvail();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme_.nodeBg);
    ImGui::BeginChild("map", ImVec2(room.x - side - ImGui::GetStyle().ItemSpacing.x, room.y), ImGuiChildFlags_Borders);
    ImGui::PopStyleColor();
    const float width = ImGui::GetContentRegionAvail().x;
    const int perRow = bytes_.blocksPerRow > 0 ? bytes_.blocksPerRow : std::max(static_cast<int>(width / (14.0f * scale_)), 1);
    const float cell = std::clamp(std::floor(width / static_cast<float>(perRow)), 1.0f, 14.0f * scale_);
    const float gap = cell >= 6.0f ? 1.0f : 0.0f;
    const std::size_t count = map.groups.size();
    const int rows = static_cast<int>((count + static_cast<std::size_t>(perRow) - 1) / static_cast<std::size_t>(perRow));
    ImDrawList* draw = ImGui::GetWindowDrawList();
    ImGuiListClipper clipper;
    clipper.Begin(rows, cell);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    while (clipper.Step())
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            const ImVec2 left = ImGui::GetCursorScreenPos();
            const std::size_t first = static_cast<std::size_t>(row) * static_cast<std::size_t>(perRow);
            const std::size_t end = std::min(first + static_cast<std::size_t>(perRow), count);
            for (std::size_t i = first; i < end;) {
                // Ô nhỏ không có khe hở thì vẽ gộp cả đoạn cùng màu.
                std::size_t next = i + 1;
                while (gap == 0 && next < end && map.groups[next] == map.groups[i])
                    ++next;
                draw->AddRectFilled(ImVec2(left.x + static_cast<float>(i - first) * cell, left.y),
                                    ImVec2(left.x + static_cast<float>(next - first) * cell - gap, left.y + cell - gap), colorOf(map.groups[i]));
                i = next;
            }
            ImGui::PushID(row);
            ImGui::InvisibleButton("row", ImVec2(static_cast<float>(end - first) * cell, cell));
            ImGui::PopID();
            if (!ImGui::IsItemHovered())
                continue;
            const std::size_t block = std::min(first + static_cast<std::size_t>(std::max((ImGui::GetMousePos().x - left.x) / cell, 0.0f)), end - 1);
            over = map.groups[block];
            const std::size_t times = over == 0 ? 1 : map.repeated[over - 1].count;
            ImGui::SetTooltip("Block %zu, offset %zu\n%s\n%s\nClick to see these bytes", block, block * map.blockSize,
                              blockHex(block).c_str(), times == 1 ? "Appears once" : ("Appears " + std::to_string(times) + " times").c_str());
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                jumpTo(block * map.blockSize, map.blockSize);
                bytes_.page = BytesPage::Bytes;
            }
        }
    ImGui::PopStyleVar();
    ImGui::EndChild();

    ImGui::SameLine();
    ImGui::BeginChild("groups", ImVec2(side, room.y));
    ImGui::TextDisabled("%s", map.repeated.empty() ? "No block repeats" : "Most repeated blocks");
    const auto swatch = [&](ImU32 color) {
        const ImVec2 corner = ImGui::GetCursorScreenPos();
        const float size = ImGui::GetTextLineHeight();
        ImGui::GetWindowDrawList()->AddRectFilled(corner, moved(corner, size, size), color, 3.0f * scale_);
        ImGui::Dummy(ImVec2(size, size));
        ImGui::SameLine();
    };
    for (std::uint32_t group = 1; group <= std::min<std::size_t>(map.repeated.size(), hues); ++group) {
        const BlockMap::Group& shown = map.repeated[group - 1];
        ImGui::BeginGroup();
        swatch(colorOf(group));
        ImGui::Text("%zu times", shown.count);
        ImGui::PushStyleColor(ImGuiCol_Text, theme_.previewText);
        ImGui::TextWrapped("%s", blockHex(shown.first).c_str());
        ImGui::PopStyleColor();
        ImGui::EndGroup();
        if (ImGui::IsItemHovered())
            over = group;
        ImGui::Spacing();
    }
    if (map.repeated.size() > hues) {
        swatch(withAlpha(theme_.previewText, 170));
        ImGui::Text("%zu other repeated blocks", map.repeated.size() - hues);
    }
    swatch(withAlpha(theme_.previewText, 45));
    ImGui::TextUnformatted("Appears once");
    ImGui::EndChild();
    bytes_.lit = over;
}

// Đánh dấu của dữ liệu đang xem. Xem ở input có dây thì vẫn là đánh dấu của output nối vào nó.
std::vector<Mark>* Editor::viewedMarks(bool create)
{
    const std::optional<PortRef> output = viewedOutput();
    const MarkedPort wanted{output ? output->node : viewer_->node, !output, output ? output->port : viewer_->port, {}};
    for (MarkedPort& m : marked_)
        if (m.node == wanted.node && m.input == wanted.input && m.port == wanted.port)
            return &m.marks;
    if (!create)
        return nullptr;
    marked_.push_back(wanted);
    return &marked_.back().marks;
}

void Editor::drawMarks(const Bytes& data, std::size_t begin, std::size_t size)
{
    ImGui::TextDisabled("MARKS");
    if (ImGui::Button("Mark the selected bytes", ImVec2(-FLT_MIN, 0))) {
        std::vector<Mark>& marks = *viewedMarks(true);
        const auto number = marks.size();
        marks.push_back({begin, size, "mark " + std::to_string(number + 1), static_cast<int>(number) % markColors});
    }
    std::vector<Mark>* marks = viewedMarks(false);
    if (marks == nullptr || marks->empty())
        return;
    const float swatch = ImGui::GetFrameHeight();
    const float spacing = ImGui::GetStyle().ItemInnerSpacing.x;
    std::optional<std::size_t> removed;
    for (std::size_t i = 0; i < marks->size(); ++i) {
        Mark& mark = (*marks)[i];
        ImGui::PushID(static_cast<int>(i));
        const ImVec2 corner = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("color", ImVec2(swatch, swatch)))
            mark.color = (mark.color + 1) % markColors;
        ImGui::SetItemTooltip("Change the color");
        const float inset = swatch * 0.2f;
        ImGui::GetWindowDrawList()->AddRectFilled(moved(corner, inset, inset), moved(corner, swatch - inset, swatch - inset),
                                                  markColor(theme_, mark.color), 3.0f * scale_);
        ImGui::SameLine(0, spacing);
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - swatch - spacing);
        ImGui::InputText("##name", &mark.name);
        ImGui::SameLine(0, spacing);
        if (ImGui::Button("x", ImVec2(swatch, 0)))
            removed = i;
        const std::string where = std::to_string(mark.begin) + " to " + std::to_string(mark.begin + mark.size - 1) + ", "
                                  + std::to_string(mark.size) + (mark.size == 1 ? " byte" : " bytes");
        const bool outside = mark.begin >= data.size();
        ImGui::PushStyleColor(ImGuiCol_Text, outside ? theme_.errorText : theme_.previewText);
        if (ImGui::Selectable(where.c_str()) && !outside)
            jumpTo(mark.begin, std::min(mark.size, data.size() - mark.begin));
        ImGui::PopStyleColor();
        ImGui::PopID();
    }
    if (removed)
        marks->erase(marks->begin() + static_cast<std::ptrdiff_t>(*removed));
    if (marks->empty()) {
        std::erase_if(marked_, [](const MarkedPort& m) { return m.marks.empty(); });
        return;
    }

    const MarkLayout layout = layoutOf(*marks, data.size());
    const std::string problem = !viewedOutput() ? "This data was typed into the node, there is no output to connect" : layout.error;
    ImGui::BeginDisabled(!problem.empty());
    if (ImGui::Button("Split with an Unpack node", ImVec2(-FLT_MIN, 0)))
        unpackMarks(layout.text);
    ImGui::EndDisabled();
    if (!problem.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s", problem.c_str());
}

void Editor::unpackMarks(const std::string& layout)
{
    const PortRef source = *viewedOutput();
    const NodeId id = addBehind(source, "Unpack");
    graph_.find(id)->setLocal(1, toBytes(layout));
    graph_.connect(source.node, source.port, id, 0);
}

std::optional<Editor::PortRef> Editor::viewedOutput() const
{
    if (!viewer_->input)
        return PortRef{viewer_->node, viewer_->port};
    const Link* link = graph_.linkTo(viewer_->node, viewer_->port);
    return link != nullptr ? std::optional(PortRef{link->from, link->fromPort}) : std::nullopt;
}

// Thêm một node ở bên phải source, cùng nhóm với nó, chọn node đó và đóng cửa sổ đang xem. Nơi gọi nối dây.
NodeId Editor::addBehind(const PortRef& source, const char* typeName)
{
    const auto type = std::find_if(types_.begin(), types_.end(), [&](const NodeType& t) { return t.name == typeName; });
    const Placed box = placedOf(boxOf(graph_, placed_, source.node, false));
    ImVec2 pos(box.pos.x + layoutNode(viewOf(box), theme_, ImVec2(0, 0), 1.0f).frame.max.x + 80.0f, box.pos.y);
    // Mỗi lần thêm thì xếp xuống dưới node đã có ở chỗ đó.
    const auto taken = [&] {
        return std::any_of(placed_.begin(), placed_.end(), [&](const Placed& p) {
            return p.group == box.group && std::fabs(p.pos.x - pos.x) < 1.0f && std::fabs(p.pos.y - pos.y) < 1.0f;
        });
    };
    while (taken())
        pos.y += 160.0f;
    addNode(static_cast<int>(type - types_.begin()), pos);
    const NodeId id = placed_.back().id;
    placed_.back().group = box.group;
    if (box.group != view_)
        goTo(id);
    viewer_->node = 0;  // cửa sổ tự đóng ở lần vẽ tới
    return id;
}

void Editor::sliceSelection(std::size_t begin, std::size_t size)
{
    const PortRef source = *viewedOutput();
    const NodeId id = addBehind(source, "Slice");
    Node& slice = *graph_.find(id);
    slice.setNumber(0, static_cast<std::int64_t>(begin));
    slice.setNumber(1, static_cast<std::int64_t>(size));
    graph_.connect(source.node, source.port, id, 0);
}

void Editor::drawBytesPage(const Bytes& data)
{
    bytes_.anchor = std::min(bytes_.anchor, data.size() - 1);
    bytes_.caret = std::min(bytes_.caret, data.size() - 1);

    // Tìm kiếm
    const decltype(bytes_.seen) seen = {{data.data(), data.size()}};
    bool search = bytes_.seen != seen;
    bytes_.seen = seen;
    ImGui::SetNextItemWidth(80.0f * scale_);
    search |= ImGui::Combo("##kind", &bytes_.searchKind, "Text\0Hex\0");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(240.0f * scale_);
    const bool typed = ImGui::InputTextWithHint("##search", bytes_.searchKind == 0 ? "Find text" : "Find hex: de ad be ef", &bytes_.search);
    // Enter tới chỗ khớp tiếp theo mà không rời ô tìm kiếm.
    const bool enter = ImGui::IsItemFocused() && (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter));
    if (enter)
        ImGui::SetKeyboardFocusHere(-1);
    if (search || typed) {
        const std::optional<Bytes> pattern = bytes_.searchKind == 0 ? std::optional(toBytes(bytes_.search)) : parseHex(bytes_.search);
        bytes_.matches = pattern ? findAll(data, *pattern, maxMatches) : std::vector<std::size_t>{};
        bytes_.matchSize = pattern ? pattern->size() : 0;
        bytes_.match = 0;
        if (typed && !bytes_.matches.empty())
            jumpTo(bytes_.matches[0], bytes_.matchSize);
    }
    const auto step = [&](bool forward) {
        const std::size_t count = bytes_.matches.size();
        bytes_.match = (bytes_.match + (forward ? 1 : count - 1)) % count;
        jumpTo(bytes_.matches[bytes_.match], bytes_.matchSize);
    };
    ImGui::SameLine();
    ImGui::BeginDisabled(bytes_.matches.empty());
    if (ImGui::ArrowButton("previous", ImGuiDir_Up))
        step(false);
    ImGui::SameLine();
    if (ImGui::ArrowButton("next", ImGuiDir_Down) || (enter && !typed && !bytes_.matches.empty()))
        step(true);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (!bytes_.matches.empty())
        ImGui::TextDisabled("%zu of %zu%s", bytes_.match + 1, bytes_.matches.size(), bytes_.matches.size() == maxMatches ? "+" : "");
    else
        ImGui::TextDisabled("%s", bytes_.search.empty() ? "" : bytes_.searchKind == 1 && !parseHex(bytes_.search) ? "Not hex" : "Not found");
    ImGui::SameLine(ImGui::GetContentRegionMax().x - 150.0f * scale_);
    ImGui::SetNextItemWidth(150.0f * scale_);
    if (ImGui::InputTextWithHint("##goto", "Go to 100 or 0x64", &bytes_.go))
        if (const auto offset = parseOffset(bytes_.go); offset && *offset < data.size())
            jumpTo(*offset, 1);

    // Lưới bên trái, cách hiểu vùng chọn ở bên phải.
    const float side = 250.0f * scale_;
    const ImVec2 room = ImGui::GetContentRegionAvail();
    moveByteCaret(data.size());
    drawByteGrid("bytes", data, nullptr, false, ImVec2(room.x - side - ImGui::GetStyle().ItemSpacing.x, room.y));
    ImGui::SameLine();
    ImGui::BeginChild("selection", ImVec2(side, room.y));
    const std::size_t begin = std::min(bytes_.anchor, bytes_.caret);
    const std::size_t count = std::max(bytes_.anchor, bytes_.caret) - begin + 1;
    const auto line = [&](const std::string& name, const std::string& value) {
        ImGui::TextDisabled("%s", name.c_str());
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(value.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
    };
    char at[64];
    std::snprintf(at, sizeof at, "%zu (0x%zX)", begin, begin);
    line("offset", at);
    line("selected", std::to_string(count) + (count == 1 ? " byte" : " bytes"));
    constexpr std::size_t most = 256;
    const auto from = data.begin() + static_cast<std::ptrdiff_t>(begin);
    for (const auto& [name, value] : describe(Bytes(from, from + static_cast<std::ptrdiff_t>(std::min(count, most)))))
        line(count > most ? name + " (first " + std::to_string(most) + " bytes)" : name, value);
    const Bytes selected = count <= (std::size_t{16} << 20) ? Bytes(from, from + static_cast<std::ptrdiff_t>(count)) : Bytes{};
    ImGui::BeginDisabled(selected.empty());
    const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::Combo("##format", &copyFormat_, copyFormatNames, static_cast<int>(std::size(copyFormatNames)));
    if (ImGui::Button("Copy", ImVec2(half, 0))
        || (!ImGui::IsAnyItemActive() && ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_C, false)))
        ImGui::SetClipboardText(copyText(selected, static_cast<CopyFormat>(copyFormat_)).c_str());
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Save...", ImVec2(half, 0)))
        ImGui::OpenPopup("save_bytes");
    if (ImGui::BeginPopup("save_bytes")) {
        const bool chosen = ImGui::MenuItem("Selected bytes");
        if (chosen || ImGui::MenuItem("All bytes")) {
            const std::ptrdiff_t size = static_cast<std::ptrdiff_t>(chosen ? count : data.size());
            const auto first = chosen ? from : data.begin();
            exported_.assign(first, first + size);
            openProjectDialog(DialogPurpose::SaveBytes);
        }
        ImGui::EndPopup();
    }
    ImGui::BeginDisabled(!viewedOutput());
    if (ImGui::Button("Cut out with a Slice node", ImVec2(-FLT_MIN, 0)))
        sliceSelection(begin, count);
    ImGui::EndDisabled();
    if (!viewedOutput() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("This data was typed into the node. Put it in a Hex or Text node to slice it.");
    ImGui::Spacing();
    if (viewer_->node != 0)  // vừa bấm nút ở trên thì cửa sổ đang đóng
        drawMarks(data, begin, count);
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, theme_.previewText);
    ImGui::TextWrapped("Drag to select, Shift+click to extend. Select 1, 2, 4 or 8 bytes to read them as a number.");
    ImGui::PopStyleColor();
    ImGui::EndChild();
}

// Phím mũi tên và PageUp, PageDown dời con trỏ; giữ Shift thì chọn thêm. Rồi cuộn tới vùng chọn nếu cần.
void Editor::moveByteCaret(std::size_t length)
{
    if (!ImGui::IsAnyItemActive()) {
        const auto page = static_cast<std::ptrdiff_t>(bytes_.visible) * viewerColumns;
        const std::pair<ImGuiKey, std::ptrdiff_t> keys[] = {{ImGuiKey_LeftArrow, -1},
                                                           {ImGuiKey_RightArrow, 1},
                                                           {ImGuiKey_UpArrow, -viewerColumns},
                                                           {ImGuiKey_DownArrow, viewerColumns},
                                                           {ImGuiKey_PageUp, -page},
                                                           {ImGuiKey_PageDown, page}};
        for (const auto& [key, by] : keys) {
            if (!ImGui::IsKeyPressed(key))
                continue;
            const auto to = static_cast<std::ptrdiff_t>(bytes_.caret) + by;
            if (to >= 0 && to < static_cast<std::ptrdiff_t>(length))
                bytes_.caret = static_cast<std::size_t>(to);
            if (!ImGui::GetIO().KeyShift)
                bytes_.anchor = bytes_.caret;
            bytes_.follow = true;
        }
    }
    if (!std::exchange(bytes_.follow, false))
        return;
    for (const std::size_t end : {bytes_.anchor, bytes_.caret}) {
        const auto row = static_cast<ImS64>(end / viewerColumns);
        if (row < bytes_.top || row >= bytes_.top + bytes_.visible)
            bytes_.top = row - bytes_.visible / 3;
    }
}

// Tự cuộn theo số hàng: dữ liệu dài thì chiều cao tính bằng pixel vượt quá độ chính xác của float.
void Editor::drawByteGrid(const char* name, const Bytes& data, const Bytes* other, bool second, ImVec2 size)
{
    const std::size_t length = other != nullptr ? bytes_.lines.length : data.size();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme_.nodeBg);
    ImGui::BeginChild(name, size, ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::PopStyleColor();
    const float rowHeight = theme_.hexCellHeight * scale_;
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float bar = ImGui::GetStyle().ScrollbarSize;
    const ImVec2 area(ImGui::GetContentRegionAvail().x - bar, ImGui::GetContentRegionAvail().y);
    const auto rows = static_cast<ImS64>((length + viewerColumns - 1) / viewerColumns);
    const auto visible = std::max<ImS64>(static_cast<ImS64>(area.y / rowHeight), 1);
    bytes_.visible = visible;

    ImGui::InvisibleButton("grid", ImVec2(std::max(area.x, 1.0f), std::max(area.y, 1.0f)));
    if (ImGui::IsItemHovered())
        bytes_.top -= static_cast<ImS64>(ImGui::GetIO().MouseWheel * 3.0f);
    const float text = theme_.textSize * scale_;
    ImFont* font = ImGui::GetFont();
    const float letter = font->CalcTextSizeA(text, FLT_MAX, 0.0f, "0").x;
    const float offsetWidth = letter * 11;
    const float letters = letter * (viewerColumns + 1);
    const float cell = std::max((area.x - offsetWidth - letters - letter * 2) / viewerColumns, letter * 2.4f);
    const float textLeft = offsetWidth + cell * viewerColumns + letter * 2;

    // Chọn bằng chuột, trên cả lưới hex lẫn phần chữ. Kéo ra ngoài mép trên hoặc dưới thì cuộn theo.
    if (ImGui::IsItemActive()) {
        const ImVec2 mouse = ImGui::GetMousePos();
        const float x = mouse.x - origin.x;
        const float column = x < textLeft ? (x - offsetWidth) / cell : (x - textLeft) / letter;
        const auto row = std::clamp<ImS64>(bytes_.top + static_cast<ImS64>(std::floor((mouse.y - origin.y) / rowHeight)), 0, rows - 1);
        const auto index = static_cast<std::size_t>(row) * viewerColumns
                           + static_cast<std::size_t>(std::clamp(static_cast<int>(column), 0, viewerColumns - 1));
        bytes_.caret = std::min(index, length - 1);
        if (ImGui::IsItemClicked() && !ImGui::GetIO().KeyShift)
            bytes_.anchor = bytes_.caret;
        if (row < bytes_.top)
            bytes_.top = row;
        else if (row >= bytes_.top + visible)
            bytes_.top = row - visible + 1;
    }
    bytes_.top = std::clamp<ImS64>(bytes_.top, 0, std::max<ImS64>(rows - visible, 0));

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const std::size_t begin = std::min(bytes_.anchor, bytes_.caret);
    const std::size_t end = std::max(bytes_.anchor, bytes_.caret);
    const auto matched = [&](std::size_t i) {
        const auto after = std::upper_bound(bytes_.matches.begin(), bytes_.matches.end(), i);
        return after != bytes_.matches.begin() && i < *(after - 1) + bytes_.matchSize;
    };
    const std::vector<Mark>* marks = other == nullptr ? viewedMarks(false) : nullptr;
    int pointed = -1;
    for (ImS64 row = bytes_.top; row < std::min(rows, bytes_.top + visible + 1); ++row) {
        const float y = origin.y + static_cast<float>(row - bytes_.top) * rowHeight;
        const auto first = static_cast<std::size_t>(row) * viewerColumns;
        char offset[24];
        std::snprintf(offset, sizeof offset, "%08zX", other != nullptr ? bytes_.lines.sourceFrom(first, second) : first);
        const float inset = (rowHeight - text) * 0.5f;
        draw->AddText(font, text, ImVec2(origin.x, y + inset), theme_.previewText, offset);
        for (std::size_t i = first; i < std::min(length, first + viewerColumns); ++i) {
            const auto column = static_cast<float>(i - first);
            const ImVec2 hex(origin.x + offsetWidth + column * cell, y);
            const ImVec2 character(origin.x + textLeft + column * letter, y);
            const bool chosen = i >= begin && i <= end;
            const std::optional<std::size_t> here = other != nullptr ? bytes_.lines.source(i, second) : i;
            const std::optional<std::size_t> beside = other != nullptr ? bytes_.lines.source(i, !second) : std::nullopt;
            const bool differs = other != nullptr && here && (!beside || (*other)[*beside] != data[*here]);
            if (const int mark = marks != nullptr ? markAt(*marks, i) : -1; mark >= 0) {
                const ImU32 color = markColor(theme_, (*marks)[static_cast<std::size_t>(mark)].color);
                draw->AddRectFilled(hex, moved(hex, cell, rowHeight), withAlpha(color, 75));
                draw->AddRectFilled(character, moved(character, letter, rowHeight), withAlpha(color, 75));
                if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(hex, moved(hex, cell, rowHeight)))
                    pointed = mark;
            }
            if (chosen || differs || matched(i)) {
                const ImU32 color = differs  ? withAlpha(theme_.error, chosen ? 190 : 110)
                                    : chosen ? withAlpha(theme_.borderSelected, 110)
                                             : withAlpha(theme_.portText, 70);
                draw->AddRectFilled(hex, moved(hex, cell, rowHeight), color);
                draw->AddRectFilled(character, moved(character, letter, rowHeight), color);
            }
            if (!here) {  // chỉ bên kia có byte này
                const float middle = y + rowHeight * 0.5f;
                draw->AddLine(ImVec2(hex.x, middle), ImVec2(hex.x + cell, middle), withAlpha(theme_.error, 90), scale_);
                continue;
            }
            const std::uint8_t byte = data[*here];
            char value[4];
            std::snprintf(value, sizeof value, "%02X", static_cast<unsigned>(byte));
            draw->AddText(font, text, moved(hex, (cell - letter * 2) * 0.5f, inset),
                          byte == 0 ? theme_.previewText : theme_.titleText, value);
            const bool printable = byte >= 0x20 && byte < 0x7F;
            const char shown[2] = {printable ? static_cast<char>(byte) : '.', '\0'};
            draw->AddText(font, text, moved(character, 0, inset), printable ? theme_.labelText : theme_.previewText, shown);
        }
    }
    if (pointed >= 0 && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        const Mark& mark = (*marks)[static_cast<std::size_t>(pointed)];
        ImGui::SetTooltip("%s, %zu bytes", mark.name.c_str(), mark.size);
    }
    if (rows > visible) {
        const ImRect box(ImVec2(origin.x + area.x, origin.y), ImVec2(origin.x + area.x + bar, origin.y + area.y));
        ImGui::ScrollbarEx(box, ImGui::GetID("scroll"), ImGuiAxis_Y, &bytes_.top, visible, rows);
    }
    ImGui::EndChild();
}

void Editor::drawDiffViewer()
{
    const bool changes = viewer_->kind == ViewerKind::Changes;
    const Bytes& a = changes ? *remembered_.at({viewer_->node, viewer_->port}) : portData(viewer_->node, true, 0);
    const Bytes& b = changes ? portData(viewer_->node, false, viewer_->port) : portData(viewer_->node, true, 1);
    const char* const nameA = changes ? "before" : "a";
    const char* const nameB = changes ? "now" : "b";
    if (std::max(a.size(), b.size()) == 0 || (!changes && !graph_.find(viewer_->node)->comparesInputs())) {
        ImGui::TextDisabled("No data");
        return;
    }
    const auto show = [this](std::size_t index) {
        bytes_.at = index;
        const auto [begin, end] = bytes_.lines.different.ranges[index];
        jumpTo(begin, end - begin);
    };
    const decltype(bytes_.seen) seen = {{a.data(), a.size()}, {b.data(), b.size()}};
    if (bytes_.seen != seen) {
        const bool first = bytes_.seen.empty();
        bytes_.seen = seen;
        bytes_.lines = byPosition(a, b, maxMatches);
        bytes_.linedUp = false;
        bytes_.bits = a.size() == b.size() ? ", " + differentBits(a, b) : "";
        // Chỉ chừa chỗ khi nhờ vậy mà khớp hơn hẳn, nếu không thì so theo vị trí dễ hiểu hơn.
        if (bytes_.lineUp && bytes_.lines.different.bytes > 0) {
            std::optional<Alignment> lined = lineUp(a, b, maxMatches);
            if (lined && lined->different.bytes * 2 <= bytes_.lines.different.bytes) {
                bytes_.lines = std::move(*lined);
                bytes_.linedUp = true;
            }
        }
        bytes_.at = 0;
        if (first && !bytes_.lines.different.ranges.empty())
            show(0);
    }
    const std::size_t length = bytes_.lines.length;
    bytes_.anchor = std::min(bytes_.anchor, length - 1);
    bytes_.caret = std::min(bytes_.caret, length - 1);

    const std::size_t count = bytes_.lines.different.ranges.size();
    ImGui::BeginDisabled(count == 0);
    if (ImGui::ArrowButton("previous", ImGuiDir_Up))
        show((bytes_.at + count - 1) % count);
    ImGui::SameLine();
    if (ImGui::ArrowButton("next", ImGuiDir_Down) || (count > 0 && ImGui::IsKeyPressed(ImGuiKey_Enter)))
        show((bytes_.at + 1) % count);
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (count == 0)
        ImGui::TextDisabled("%s and %s are the same", nameA, nameB);
    else
        ImGui::TextDisabled("Difference %zu of %zu%s, %zu of %zu bytes differ%s", bytes_.at + 1, count,
                            count == maxMatches ? "+" : "", bytes_.lines.different.bytes, length,
                            !bytes_.lineUp ? "" : bytes_.linedUp ? ", lined up" : ", by position");
    ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize("Line up inserted bytes").x - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemInnerSpacing.x);
    if (ImGui::Checkbox("Line up inserted bytes", &bytes_.lineUp))
        bytes_.seen.clear();
    ImGui::SetItemTooltip("Leave gaps where bytes were added or lost, when that makes the rest match");

    moveByteCaret(length);
    const float line = ImGui::GetTextLineHeightWithSpacing();
    const ImVec2 room = ImGui::GetContentRegionAvail();
    const ImVec2 half((room.x - ImGui::GetStyle().ItemSpacing.x) * 0.5f, room.y - line * 2);
    ImGui::TextDisabled("%s, %zu bytes", nameA, a.size());
    ImGui::SameLine(half.x + ImGui::GetStyle().ItemSpacing.x + ImGui::GetStyle().WindowPadding.x);
    ImGui::TextDisabled("%s, %zu bytes%s", nameB, b.size(), bytes_.bits.c_str());
    drawByteGrid("a", a, &b, false, half);
    ImGui::SameLine();
    drawByteGrid("b", b, &a, true, half);

    const std::optional<std::size_t> inA = bytes_.lines.source(bytes_.caret, false);
    const std::optional<std::size_t> inB = bytes_.lines.source(bytes_.caret, true);
    const auto at = [&](const Bytes& data, std::optional<std::size_t> index) {
        if (!index)
            return std::string("none");
        char text[96];
        std::snprintf(text, sizeof text, "0x%02X (%u) at %zu (0x%zX)", static_cast<unsigned>(data[*index]), static_cast<unsigned>(data[*index]), *index, *index);
        return std::string(text);
    };
    char tail[32] = "";
    if (inA && inB)
        std::snprintf(tail, sizeof tail, "   xor = 0x%02X", static_cast<unsigned>(a[*inA] ^ b[*inB]));
    ImGui::TextDisabled("%s = %s   %s = %s%s", nameA, at(a, inA).c_str(), nameB, at(b, inB).c_str(), tail);
}
