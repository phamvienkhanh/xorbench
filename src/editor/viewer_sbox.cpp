#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "core/table_node.h"
#include "editor/editor.h"
#include "imgui_internal.h"

// Bảng DDT và LAT của node S-box.

namespace {

std::string hexOf(std::size_t value, std::size_t size)
{
    char text[8];
    std::snprintf(text, sizeof text, size > 16 ? "%02zX" : "%zX", value);
    return text;
}

}  // namespace

void Editor::drawSboxTables()
{
    const auto& node = static_cast<const TableNode&>(*graph_.find(viewer_->node));
    Sbox box;
    if (!node.sbox(box)) {
        ImGui::TextDisabled("The table is not a valid S-box");
        return;
    }
    if (sboxShown_.computed != node.computed() || sboxShown_.size != box.size()) {
        sboxShown_ = {node.computed(), box.size(), differenceTable(box), linearTable(box)};
    }
    if (!ImGui::BeginTabBar("tables", ImGuiTabBarFlags_DrawSelectedOverline))
        return;
    if (ImGui::BeginTabItem("Differences")) {
        ImGui::TextWrapped("Row a is an input difference, column b an output difference. Each cell counts the inputs x where S(x) ^ S(x ^ a) = b. "
                           "A large count is a likely step for differential cryptanalysis. Click a cell to copy a and b.");
        drawSboxTable(sboxShown_.ddt, false);
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Linear")) {
        ImGui::TextWrapped("Row a is an input mask, column b an output mask. Each cell counts the inputs x where the bits of x picked by a and the bits "
                           "of S(x) picked by b have the same parity, minus half of the inputs. A cell far from 0 is a strong linear approximation. "
                           "Click a cell to copy a and b.");
        drawSboxTable(sboxShown_.lat, true);
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
}

// Mỗi hàng là a, mỗi cột là b. Ô càng xa 0 càng đậm, bỏ qua ô hiển nhiên a = 0 hoặc b = 0.
void Editor::drawSboxTable(const std::vector<int>& table, bool linear)
{
    const std::size_t size = sboxShown_.size;
    int strongest = 1;
    for (std::size_t a = 1; a < size; ++a)
        for (std::size_t b = 1; b < size; ++b)
            strongest = std::max(strongest, std::abs(table[a * size + b]));

    ImGui::Spacing();
    const float line = ImGui::GetTextLineHeight();
    const ImVec2 room = ImGui::GetContentRegionAvail();
    const float header = size > 16 ? 0.0f : line * 1.6f;
    const float cell = std::clamp(std::min(room.x - header, room.y - header) / static_cast<float>(size), 2.0f, 40.0f * scale_);
    const float side = cell * static_cast<float>(size);
    ImGui::BeginChild(linear ? "lat" : "ddt", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    const ImVec2 origin(corner.x + header, corner.y + header);
    ImGui::InvisibleButton("cells", ImVec2(side + header, side + header));
    const ImVec4 low = ImGui::ColorConvertU32ToFloat4(theme_.previewBg);
    const ImVec4 high = ImGui::ColorConvertU32ToFloat4(theme_.borderSelected);
    const bool numbers = cell >= ImGui::CalcTextSize("-16").x + 4.0f * scale_;
    for (std::size_t a = 0; a < size; ++a)
        for (std::size_t b = 0; b < size; ++b) {
            const int value = table[a * size + b];
            const bool trivial = a == 0 || b == 0;
            const float share = trivial ? 0.0f : static_cast<float>(std::abs(value)) / static_cast<float>(strongest);
            const ImVec2 min(origin.x + static_cast<float>(b) * cell, origin.y + static_cast<float>(a) * cell);
            const ImVec2 max(min.x + cell, min.y + cell);
            draw->AddRectFilled(min, max, ImGui::ColorConvertFloat4ToU32(ImLerp(low, high, share)));
            if (numbers && value != 0) {
                const std::string text = (linear && value > 0 ? "+" : "") + std::to_string(value);
                const ImVec2 at(min.x + (cell - ImGui::CalcTextSize(text.c_str()).x) * 0.5f, min.y + (cell - line) * 0.5f);
                draw->AddText(at, trivial ? withAlpha(theme_.previewText, 110) : theme_.previewText, text.c_str());
            }
        }
    if (header > 0)
        for (std::size_t i = 0; i < size; ++i) {
            const std::string text = hexOf(i, size);
            const float middle = static_cast<float>(i) * cell + (cell - ImGui::CalcTextSize(text.c_str()).x) * 0.5f;
            draw->AddText(ImVec2(origin.x + middle, corner.y), theme_.titleText, text.c_str());
            draw->AddText(ImVec2(corner.x, origin.y + static_cast<float>(i) * cell + (cell - line) * 0.5f), theme_.titleText, text.c_str());
        }
    if (cell >= 6)
        for (std::size_t i = 1; i < size; ++i) {
            const float step = static_cast<float>(i) * cell;
            draw->AddLine(ImVec2(origin.x + step, origin.y), ImVec2(origin.x + step, origin.y + side), withAlpha(theme_.previewText, 40));
            draw->AddLine(ImVec2(origin.x, origin.y + step), ImVec2(origin.x + side, origin.y + step), withAlpha(theme_.previewText, 40));
        }
    const ImVec2 mouse = ImGui::GetMousePos();
    if (ImGui::IsItemHovered() && mouse.x >= origin.x && mouse.y >= origin.y && mouse.x < origin.x + side && mouse.y < origin.y + side) {
        const auto a = std::min(static_cast<std::size_t>((mouse.y - origin.y) / cell), size - 1);
        const auto b = std::min(static_cast<std::size_t>((mouse.x - origin.x) / cell), size - 1);
        const int value = table[a * size + b];
        const std::string pair = hexOf(a, 256) + " " + hexOf(b, 256);
        const int half = static_cast<int>(size) / 2;
        if (linear)
            ImGui::SetTooltip("Input mask a = 0x%02zX, output mask b = 0x%02zX\nHolds for %d of %zu inputs\nBias %+d/%zu, correlation %+.4f", a, b,
                              half + value, size, value, size, 2.0 * value / static_cast<double>(size));
        else
            ImGui::SetTooltip("Input difference a = 0x%02zX, output difference b = 0x%02zX\n%d of %zu inputs, probability %.4f", a, b, value, size,
                              value / static_cast<double>(size));
        if (ImGui::IsItemClicked()) {
            ImGui::SetClipboardText(pair.c_str());
            notify("Copied " + pair, false);
        }
    }
    ImGui::EndChild();
}
