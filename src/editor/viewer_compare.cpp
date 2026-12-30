#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>

#include "editor/editor.h"
#include "editor/node_view.h"
#include "project/group.h"

namespace {

constexpr std::size_t maxCompared = 24;
constexpr std::size_t maxSample = std::size_t{1} << 20;  // chừng này byte đầu là đủ để tính tỉ lệ bit khác nhau

}  // namespace

// Output đầu tiên có dữ liệu dạng bytes hoặc text của mỗi node đang chọn, từ trái sang phải.
std::vector<Editor::PortRef> Editor::comparable() const
{
    std::vector<PortRef> ports;
    for (const Placed& p : placed_) {
        if (!selection_.contains(p.id) || isNote(p.id))
            continue;
        const NodeView view = viewOf(p);
        for (int port = 0; port < portCount(view, false); ++port)
            if (view.out.outputs()[port].visible && !isShort(portType(view, false, port)) && !view.out.outputValue(port).empty()) {
                ports.push_back({p.id, port});
                break;
            }
    }
    std::sort(ports.begin(), ports.end(), [this](const PortRef& a, const PortRef& b) {
        const ImVec2 left = placedOf(a.node).pos;
        const ImVec2 right = placedOf(b.node).pos;
        return std::pair(left.x, left.y) < std::pair(right.x, right.y);
    });
    if (ports.size() > maxCompared)
        ports.resize(maxCompared);
    return ports;
}

void Editor::openCompare()
{
    compared_ = {comparable(), {}, {}};
    if (compared_.ports.size() > 1)
        openViewer({ViewerKind::Compare, compared_.ports[0].node});
}

// Bảng cho biết từng cặp giống nhau tới đâu. Click một ô để xem hai dữ liệu đó cạnh nhau.
void Editor::drawCompare()
{
    const std::size_t count = compared_.ports.size();
    std::vector<SharedBytes> data;
    for (const PortRef& port : compared_.ports)
        data.push_back(graph_.find(viewOf(placedOf(port.node)).outputId)->sharedOutput(port.port));
    if (compared_.data != data) {
        compared_.data = data;
        compared_.bits.assign(count * count, -1.0);
        for (std::size_t a = 0; a < count; ++a)
            for (std::size_t b = a + 1; b < count; ++b)
                if (data[a]->size() == data[b]->size())
                    compared_.bits[a * count + b] = compared_.bits[b * count + a] = *data[a] == *data[b] ? 0 : bitsDiffer(*data[a], *data[b], maxSample);
    }

    ImGui::TextDisabled("How many bits differ between each two outputs. Unrelated data differs in about 50%% of the bits.");
    ImGui::Spacing();
    const float help = ImGui::GetTextLineHeightWithSpacing();
    std::optional<std::pair<std::size_t, std::size_t>> chosen;
    constexpr ImGuiTableFlags flags = ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInner | ImGuiTableFlags_SizingFixedFit;
    if (ImGui::BeginTable("pairs", static_cast<int>(count) + 2, flags, ImVec2(0, ImGui::GetContentRegionAvail().y - help))) {
        ImGui::TableSetupScrollFreeze(1, 1);
        ImGui::TableSetupColumn("Output", 0, 260.0f * scale_);
        ImGui::TableSetupColumn("Length", 0, 90.0f * scale_);
        for (std::size_t i = 0; i < count; ++i)
            ImGui::TableSetupColumn(std::to_string(i + 1).c_str(), 0, 62.0f * scale_);
        ImGui::TableHeadersRow();
        for (std::size_t a = 0; a < count; ++a) {
            const NodeView view = viewOf(placedOf(compared_.ports[a].node));
            const std::string name = titleOf(compared_.ports[a].node);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::Text("%zu  %s", a + 1, name.c_str());
            ImGui::SetItemTooltip("%s, %s", name.c_str(), view.out.outputs()[compared_.ports[a].port].shownName().c_str());
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%s", byteCount(data[a]->size()).c_str());
            for (std::size_t b = 0; b < count; ++b) {
                ImGui::TableNextColumn();
                if (a == b)
                    continue;
                const double bits = compared_.bits[a * count + b];
                char text[16] = "length";
                if (bits == 0)
                    std::snprintf(text, sizeof text, *data[a] == *data[b] ? "same" : "0.0%%");
                else if (bits > 0)
                    std::snprintf(text, sizeof text, "%.1f%%", bits * 100);
                // Càng xa 50% thì càng có liên quan, nên nền càng đậm.
                if (bits >= 0)
                    ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, withAlpha(theme_.borderSelected, static_cast<int>(std::abs(bits - 0.5) * 2 * 130)));
                ImGui::PushID(static_cast<int>(a * count + b));
                if (ImGui::Selectable(text))
                    chosen = {a, b};
                ImGui::PopID();
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s\n%s\n%s\nClick to add a Compare node and see them side by side", name.c_str(),
                                      titleOf(compared_.ports[b].node).c_str(),
                                      bits < 0                                   ? "The lengths differ"
                                      : *data[a] == *data[b]                     ? "Exactly the same"
                                      : data[a]->size() > maxSample ? "Bits counted in the first 1 MB"
                                                                                 : "Bits counted in all of the data");
            }
        }
        ImGui::EndTable();
    }
    ImGui::TextDisabled("Colored cells are more alike, or more opposite, than chance");
    if (chosen)
        comparePorts(compared_.ports[chosen->first], compared_.ports[chosen->second]);
}
