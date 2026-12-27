#include <algorithm>
#include <cfloat>
#include <string>

#include "editor/editor.h"
#include "editor/node_view.h"
#include "editor/widgets.h"
#include "misc/cpp/imgui_stdlib.h"

// Panel bên trái: các loại node và các nhóm đã lưu.

namespace {

// Hàng tiêu đề của một nhóm node: mũi tên, tên nhóm, số node. Trả về true khi được click.
bool groupHeader(const Theme& theme, const std::string& name, std::size_t count, bool open, float scale)
{
    const ImVec2 min = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    const float height = ImGui::GetFrameHeight();
    ImGui::PushID("group");
    const bool clicked = ImGui::InvisibleButton(name.c_str(), ImVec2(width, height));
    ImGui::PopID();
    const ImU32 color = ImGui::IsItemHovered() ? theme.titleText : theme.labelText;

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 c(min.x + 6.0f * scale, min.y + height * 0.5f);
    const float s = 4.0f * scale;
    if (open)
        draw->AddTriangleFilled(ImVec2(c.x - s, c.y - s * 0.6f), ImVec2(c.x + s, c.y - s * 0.6f),
                                ImVec2(c.x, c.y + s * 0.8f), color);
    else
        draw->AddTriangleFilled(ImVec2(c.x - s * 0.6f, c.y - s), ImVec2(c.x + s * 0.8f, c.y),
                                ImVec2(c.x - s * 0.6f, c.y + s), color);
    const float textY = min.y + (height - ImGui::GetFontSize()) * 0.5f;
    draw->AddText(ImVec2(min.x + 18.0f * scale, textY), color, name.c_str());
    const std::string number = std::to_string(count);
    draw->AddText(ImVec2(min.x + width - ImGui::CalcTextSize(number.c_str()).x, textY), theme.previewText,
                  number.c_str());
    return clicked;
}

// Một thẻ trong thư viện, kéo được vào canvas. index là dữ liệu của lần kéo.
void libraryCard(const Theme& theme, const std::string& name, const std::string& description, ImU32 accent, NodeIcon icon,
                 const char* payload, int index, float scale)
{
    const float height = 46.0f * scale;
    const float pad = 8.0f * scale;
    const float badge = height - pad * 2;
    const float rounding = theme.rounding * scale;

    const ImVec2 min = ImGui::GetCursorScreenPos();
    const ImVec2 max(min.x + ImGui::GetContentRegionAvail().x, min.y + height);
    ImGui::InvisibleButton(name.c_str(), ImVec2(max.x - min.x, height));
    const bool hovered = ImGui::IsItemHovered() || ImGui::IsItemActive();
    if (ImGui::BeginDragDropSource()) {
        ImGui::SetDragDropPayload(payload, &index, sizeof index);
        const float size = ImGui::GetTextLineHeight();
        drawBadge(ImGui::GetWindowDrawList(), theme, ImGui::GetCursorScreenPos(), size, accent, icon);
        ImGui::Dummy(ImVec2(size, size));
        ImGui::SameLine();
        ImGui::TextUnformatted(name.c_str());
        ImGui::EndDragDropSource();
    }

    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(min, max, hovered ? theme.headerBg : theme.nodeBg, rounding);
    draw->AddRect(min, max, hovered ? accent : theme.border, rounding, scale);
    drawBadge(draw, theme, ImVec2(min.x + pad, min.y + pad), badge, accent, icon);
    const float textX = min.x + pad * 2 + badge;
    const float line = ImGui::GetFontSize();
    const float textY = min.y + (height - line * 2 - 3.0f * scale) * 0.5f;
    draw->PushClipRect(min, ImVec2(max.x - pad * 0.5f, max.y), true);
    draw->AddText(ImVec2(textX, textY), theme.titleText, name.c_str());
    draw->AddText(ImVec2(textX, textY + line + 3.0f * scale), theme.previewText,
                  ellipsizeEnd(description, line, max.x - pad - textX).c_str());
    draw->PopClipRect();
}

}  // namespace

void Editor::drawLibrary()
{
    ImGui::TextDisabled("NODES");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##search", "Search nodes", &search_);
    ImGui::Spacing();

    drawSavedGroups();
    bool any = false;
    for (const std::string group : nodeGroups) {
        std::vector<int> members;
        for (int i = 0; i < static_cast<int>(types_.size()); ++i)
            if (types_[i].group == group && finder_.find(i, search_))
                members.push_back(i);
        if (members.empty())
            continue;
        any = true;

        // Đang tìm kiếm thì luôn mở, để kết quả không bị giấu.
        const bool open = !search_.empty() || !collapsedGroups_.contains(group);
        if (groupHeader(theme_, group, members.size(), open, scale_)) {
            if (open)
                collapsedGroups_.insert(group);
            else
                collapsedGroups_.erase(group);
        }
        if (open)
            for (const int type : members)
                drawLibraryCard(type);
    }

    ImGui::Spacing();
    ImGui::TextDisabled("%s", any ? "Drag onto the canvas" : "No matching nodes");
}

// Thẻ của một loại node, kéo được vào canvas.
void Editor::drawLibraryCard(int i)
{
    const NodeType& type = types_[i];
    const std::string option = finder_.find(i, search_)->optionText();
    libraryCard(theme_, type.name, option.empty() ? type.description : option, theme_.accent(i), type.icon, "XB_NODE_TYPE", i, scale_);
    if (!ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal) || !ImGui::BeginTooltip())
        return;
    const auto names = [](const auto& ports) {
        std::string text;
        for (const auto& port : ports)
            if (port.visible)
                text += (text.empty() ? "" : ", ") + port.name;
        return text.empty() ? std::string("none") : text;
    };
    ImGui::TextUnformatted(type.description.c_str());
    ImGui::TextDisabled("Inputs: %s", names(finder_.example(i).inputs()).c_str());
    ImGui::TextDisabled("Outputs: %s", names(finder_.example(i).outputs()).c_str());
    ImGui::EndTooltip();
}

// Các nhóm người dùng đã lưu.
void Editor::drawSavedGroups()
{
    std::vector<int> members;
    for (int i = 0; i < static_cast<int>(savedGroups_.size()); ++i)
        if (containsIgnoreCase(savedGroups_[static_cast<std::size_t>(i)].name, search_))
            members.push_back(i);
    if (members.empty())
        return;
    const std::string title = "My groups";
    const bool open = !search_.empty() || !collapsedGroups_.contains(title);
    if (groupHeader(theme_, title, members.size(), open, scale_)) {
        if (open)
            collapsedGroups_.insert(title);
        else
            collapsedGroups_.erase(title);
    }
    if (!open)
        return;
    const auto shell = static_cast<int>(
        std::find_if(types_.begin(), types_.end(), [](const NodeType& t) { return t.icon == NodeIcon::Group; })
        - types_.begin());
    ImGui::PushID("saved");
    for (const int i : members) {
        const SavedGroup& group = savedGroups_[static_cast<std::size_t>(i)];
        libraryCard(theme_, toUtf8(toBytes(group.name)), "Saved group", theme_.accent(shell), NodeIcon::Group, "XB_GROUP",
                    i, scale_);
        if (ImGui::BeginPopupContextItem()) {
            if (ImGui::MenuItem("Remove from library"))
                question_ = Question{"Remove \"" + group.name + "\" from the library?", "Remove", [this, file = group.file] {
                                         std::error_code ec;
                                         if (!std::filesystem::remove(file, ec))
                                             notify("Cannot remove " + file.string(), true);
                                         savedGroups_ = listGroups(groupsFolder_);
                                     }};
            ImGui::EndPopup();
        }
    }
    ImGui::PopID();
}
