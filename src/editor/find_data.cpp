#include <algorithm>
#include <cfloat>
#include <utility>

#include "editor/editor.h"
#include "editor/node_view.h"
#include "misc/cpp/imgui_stdlib.h"

// Tìm một chuỗi hoặc các byte trong dữ liệu của mọi node. Chọn một dòng thì mở Inspect tại chỗ khớp đầu tiên.
void Editor::drawFindData()
{
    if (std::exchange(openFind_, false))
        ImGui::OpenPopup("find_data");
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float width = std::min(640.0f * scale_, viewport->WorkSize.x * 0.95f);
    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x * 0.5f, viewport->WorkPos.y + viewport->WorkSize.y * 0.16f),
                            ImGuiCond_Always, ImVec2(0.5f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(width, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f * scale_, 10.0f * scale_));
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 10.0f * scale_);
    if (ImGui::BeginPopup("find_data")) {
        const bool appearing = ImGui::IsWindowAppearing();
        if (appearing)
            ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(-FLT_MIN);
        const bool typed = ImGui::InputTextWithHint("##wanted", "Find text or hex in the data of every node", &findText_,
                                                    ImGuiInputTextFlags_AutoSelectAll);
        // Node tính lại (ví dụ việc chạy nền vừa xong) thì tìm lại.
        std::uint64_t now = 0;
        for (const auto& [id, node] : graph_.nodes())
            now = std::max(now, node->computed());
        if (typed || appearing || now != findTime_) {
            found_ = findData(graph_, findText_);
            findTime_ = now;
        }

        const float row = ImGui::GetTextLineHeightWithSpacing();
        ImGui::BeginChild("found", ImVec2(0, row * static_cast<float>(std::clamp<std::size_t>(found_.size(), 1, 14)) + 4.0f * scale_));
        if (found_.empty())
            ImGui::TextDisabled("%s", findText_.empty() ? "" : "No node has this in its data");
        std::optional<std::size_t> chosen;
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(found_.size()), row);
        while (clipper.Step())
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                const DataMatch& match = found_[static_cast<std::size_t>(i)];
                const Node& node = *graph_.nodes().at(match.node);
                const std::string& port = match.input ? node.inputs()[match.port].shownName() : node.outputs()[match.port].shownName();
                const std::string where = std::string(match.asText ? "text" : "bytes") + (match.at.size() == 1 ? " at " : ", " + std::to_string(match.at.size()) + (match.at.size() == maxDataMatches ? "+" : "") + " times, first at ")
                                          + std::to_string(match.at[0]);
                const float room = ImGui::GetContentRegionAvail().x;
                const float right = ImGui::CalcTextSize(where.c_str()).x;
                ImGui::PushID(i);
                if (ImGui::Selectable(ellipsizeEnd(titleOf(match.node) + ", " + port, ImGui::GetFontSize(), room - right - 16.0f * scale_).c_str()))
                    chosen = static_cast<std::size_t>(i);
                ImGui::SameLine(std::max(room - right, 0.0f));
                ImGui::TextDisabled("%s", where.c_str());
                ImGui::PopID();
            }
        ImGui::EndChild();
        if (!chosen && !found_.empty() && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)))
            chosen = 0;
        if (chosen) {
            const DataMatch& match = found_[*chosen];
            openViewer({ViewerKind::Bytes, match.node, match.input, match.port});
            bytes_.search = findText_;
            bytes_.searchKind = match.asText ? 0 : 1;
            jumpTo(match.at[0], match.size);
        }
        if (chosen || ImGui::IsKeyPressed(ImGuiKey_Escape))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    } else {
        found_.clear();
    }
    ImGui::PopStyleVar(2);
}
