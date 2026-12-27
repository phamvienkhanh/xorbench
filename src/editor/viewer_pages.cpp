#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <utility>

#include "editor/editor.h"
#include "editor/node_view.h"
#include "editor/plot.h"
#include "editor/widgets.h"

// Các trang của cửa sổ Inspect, trừ trang Bytes.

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

// Mỗi giá trị byte xuất hiện nhiều hay ít trong hai dữ liệu đang so, vẽ chồng lên nhau.
void Editor::drawSharesPage(const char* nameA, const char* nameB)
{
    const std::array<double, 256>* const shares[] = {&bytes_.sharesA, &bytes_.sharesB};
    const char* const names[] = {nameA, nameB};
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float size = ImGui::GetTextLineHeight();
    for (int i = 0; i < 2; ++i) {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        draw->AddRectFilled(ImVec2(at.x, at.y + size * 0.35f), ImVec2(at.x + size, at.y + size * 0.65f), hueOf(theme_, i));
        ImGui::Dummy(ImVec2(size, size));
        ImGui::SameLine();
        ImGui::TextUnformatted(names[i]);
        ImGui::SameLine(0, size * 1.5f);
    }
    ImGui::TextDisabled("%.1f%% in common", overlap(bytes_.sharesA, bytes_.sharesB) * 100);
    ImGui::SetItemTooltip("100%% when both hold the same bytes in any order, 0%% when they have no byte value in common");

    const double most = std::max(*std::max_element(bytes_.sharesA.begin(), bytes_.sharesA.end()),
                                 *std::max_element(bytes_.sharesB.begin(), bytes_.sharesB.end()));
    char top[16];
    std::snprintf(top, sizeof top, "%.1f%%", most * 100);
    const auto [area, hovered] = drawPlotFrame(theme_, "shares", "How often each byte value appears", top, "00", "FF",
                                               ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing() * 3);
    // Mỗi giá trị một bậc, để nhìn ra đúng byte nào.
    const float step = area.GetWidth() / 256.0f;
    for (int i = 0; i < 2; ++i) {
        std::vector<ImVec2> path;
        for (std::size_t byte = 0; byte < 256; ++byte) {
            const float x = area.Min.x + step * static_cast<float>(byte);
            const float y = area.Max.y - static_cast<float>((*shares[i])[byte] / most) * (area.GetHeight() - 4.0f * scale_);
            path.push_back(ImVec2(x, y));
            path.push_back(ImVec2(x + step, y));
        }
        draw->AddPolyline(path.data(), static_cast<int>(path.size()), hueOf(theme_, i), 2.0f * scale_);
    }
    if (hovered) {
        const int byte = std::clamp(static_cast<int>((ImGui::GetMousePos().x - area.Min.x) / step), 0, 255);
        const float x = area.Min.x + step * (static_cast<float>(byte) + 0.5f);
        draw->AddLine(ImVec2(x, area.Min.y), ImVec2(x, area.Max.y), withAlpha(theme_.titleText, 90));
        const auto at = static_cast<std::size_t>(byte);
        char name[8] = "";
        if (byte >= 0x20 && byte < 0x7F)
            std::snprintf(name, sizeof name, "  '%c'", byte);
        ImGui::SetTooltip("Byte %02X%s\n%s: %.2f%%\n%s: %.2f%%",
                          static_cast<unsigned>(byte), name, nameA, bytes_.sharesA[at] * 100, nameB, bytes_.sharesB[at] * 100);
    }
    ImGui::TextDisabled("Encrypted data is nearly flat. The same peaks in other places suggest each byte was replaced by another");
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
                draw->AddRectFilled(offset(left, static_cast<float>(i) * dot, 0), offset(left, static_cast<float>(next) * dot, dot), colorOf(shade));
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
        ImGui::GetWindowDrawList()->AddRectFilled(corner, offset(corner, size, size), color, 3.0f * scale_);
        ImGui::GetWindowDrawList()->AddRect(corner, offset(corner, size, size), withAlpha(theme_.previewText, 90), 3.0f * scale_);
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

// Mỗi khối là một ô, khối giống nhau cùng màu. Dữ liệu mã hóa bằng ECB để lộ các vùng lặp lại.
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
        ImGui::GetWindowDrawList()->AddRectFilled(corner, offset(corner, size, size), color, 3.0f * scale_);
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

// Các phần tử của khóa, chứng chỉ, chữ ký dạng DER hoặc PEM.
void Editor::drawStructurePage(const Bytes& data)
{
    if (const std::pair now(data.data(), data.size()); bytes_.structured != now) {
        bytes_.structured = now;
        const std::optional<Bytes> decoded = decodePem(data);
        bytes_.treeInPem = decoded.has_value();
        bytes_.tree = readDer(decoded ? *decoded : data);
    }
    const DerTree& tree = bytes_.tree;
    if (tree.items.empty()) {
        ImGui::TextDisabled("This is not DER or PEM, the formats of keys, certificates and signatures");
        return;
    }
    ImGui::TextDisabled("%zu elements%s", tree.items.size(), bytes_.treeInPem ? ", offsets are inside the decoded PEM" : "");
    if (!tree.error.empty()) {
        ImGui::SameLine();
        ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(theme_.error), "%s", tree.error.c_str());
    }

    if (!ImGui::BeginTable("elements", 4, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersOuter | ImGuiTableFlags_Resizable))
        return;
    const float letter = ImGui::CalcTextSize("0").x;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Offset", ImGuiTableColumnFlags_WidthFixed, letter * 9);
    ImGui::TableSetupColumn("Bytes", ImGuiTableColumnFlags_WidthFixed, letter * 9);
    ImGui::TableSetupColumn("Element", ImGuiTableColumnFlags_WidthFixed, letter * 40);
    ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableHeadersRow();
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(tree.items.size()));
    while (clipper.Step())
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
            const DerItem& item = tree.items[static_cast<std::size_t>(i)];
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::PushID(i);
            if (ImGui::Selectable("##row", false, ImGuiSelectableFlags_SpanAllColumns) && !bytes_.treeInPem) {
                // Chọn phần nội dung; phần tử rỗng thì chọn cả phần đầu.
                jumpTo(item.size > 0 ? item.begin + item.header : item.begin, item.size > 0 ? item.size : item.header);
                bytes_.page = BytesPage::Bytes;
            }
            if (!bytes_.treeInPem)
                ImGui::SetItemTooltip("Click to see these bytes");
            ImGui::PopID();
            ImGui::SameLine(0, 0);
            ImGui::TextDisabled("%zu", item.begin);
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%zu", item.size);
            ImGui::TableNextColumn();
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + letter * 2 * static_cast<float>(item.depth));
            ImGui::TextUnformatted(item.type.c_str());
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(ellipsizeEnd(item.value, ImGui::GetFontSize(), ImGui::GetContentRegionAvail().x).c_str());
        }
    ImGui::EndTable();
}
