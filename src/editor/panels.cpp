#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdio>

#include "core/parse.h"
#include "editor/editor.h"
#include "editor/node_view.h"
#include "editor/widgets.h"
#include "misc/cpp/imgui_stdlib.h"
#include "project/group.h"

namespace {

// Tiêu đề nhỏ của một nhóm trong panel.
void sectionLabel(const char* text)
{
    ImGui::Spacing();
    ImGui::TextDisabled("%s", text);
}

// Nhãn nhỏ sát mép phải của dòng hiện tại. Trả về bề ngang.
float rightTag(const std::string& tag, ImU32 color, float height, float scale)
{
    const ImVec2 size = ImGui::CalcTextSize(tag.c_str());
    const float pad = 7.0f * scale;
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float right = pos.x + ImGui::GetContentRegionAvail().x;
    const float top = pos.y + (height - size.y) * 0.5f;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(ImVec2(right - size.x - pad * 2, top - 2.0f * scale), ImVec2(right, top + size.y + 2.0f * scale),
                        withAlpha(color, 38), size.y);
    draw->AddText(ImVec2(right - size.x - pad, top), color, tag.c_str());
    return size.x + pad * 2;
}

// Tên port bên trái, nhãn kiểu dữ liệu (màu của port) bên phải, kèm ghi chú nếu có.
void portLabel(const Theme& theme, const std::string& name, ValueType valueType, const char* note, float scale)
{
    const char* type = valueType == ValueType::Text     ? "text"
                       : valueType == ValueType::Bool   ? "bool"
                       : valueType == ValueType::Number ? "number"
                       : valueType == ValueType::None   ? "no type"
                                                        : "bytes";
    ImGui::Spacing();
    rightTag(note != nullptr ? std::string(type) + " - " + note : type, theme.portColor(valueType),
             ImGui::GetTextLineHeight(), scale);
    ImGui::TextUnformatted(name.c_str());
}

// Ô sửa tên port; để trống thì trở về tên mặc định. Chỉ có ghi chú, không có kiểu dữ liệu.
// Trả về true khi label đổi.
bool editableLabel(const Theme& theme, const std::string& name, ValueType type, const char* note, float scale,
                   std::string& label)
{
    ImGui::Spacing();
    float width = ImGui::GetContentRegionAvail().x;
    if (note != nullptr)
        width -= rightTag(note, theme.portColor(type), ImGui::GetFrameHeight(), scale) + ImGui::GetStyle().ItemSpacing.x;
    ImGui::SetNextItemWidth(width);
    return ImGui::InputTextWithHint("##label", name.c_str(), &label);
}

// Giá trị của một port Bool hoặc Number, trên một dòng.
void shortLine(const Theme& theme, ValueType type, const Bytes& value)
{
    ImGui::PushStyleColor(ImGuiCol_Text, shortColor(theme, type, value));
    ImGui::TextUnformatted(shortText(type, value).c_str());
    ImGui::PopStyleColor();
}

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

bool fillsPanel(const InputPort& input)
{
    return input.visible && (input.kind == InputKind::Hex || input.kind == InputKind::Text);
}

// Hex và Text có output trùng input nên không cần hiện lại.
bool showsOutput(const Node& node)
{
    return node.body() == BodyKind::Group
           || (!node.outputs().empty() && (node.body() == BodyKind::Preview || node.body() == BodyKind::Path));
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

// Text chỉ để đọc. Dữ liệu có thể rất dài mà ô text phải xử lý lại toàn bộ ở mỗi frame, nên chỉ lấy phần đầu và
// ghi chú bằng một dòng, bớt vào height.
std::string longText(const Bytes& value, float& height)
{
    constexpr std::ptrdiff_t most = 64 * 1024;
    if (value.size() <= static_cast<std::size_t>(most))
        return toUtf8(value);
    ImGui::TextDisabled("First 64 KB of %zu bytes", value.size());
    height -= ImGui::GetTextLineHeightWithSpacing();
    return toUtf8(Bytes(value.begin(), value.begin() + most));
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

void Editor::drawPanelHeader(NodeId id, Node& node)
{
    const int type = typeOf(id);
    const float badge = 36.0f * scale_;
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    drawBadge(ImGui::GetWindowDrawList(), theme_, pos, badge, theme_.accent(type), types_[type].icon);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float textX = pos.x + badge + 10.0f * scale_;
    const bool named = renamable(id) && node.groupRole() != GroupRole::Shell;  // nhóm có mục Name riêng
    if (named) {
        // Tiêu đề cũng là ô nhập tên; chưa đặt tên thì hiện tiêu đề mặc định.
        const std::string purpose = purposeOf(graph_, id);
        const std::string usual = purpose.empty() ? node.label() : node.label() + " \u2192 " + purpose;
        std::string name = node.name();
        const float inset = 4.0f * scale_;
        ImGui::PushFont(nullptr, 17.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(inset, 1.0f * scale_));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_TextDisabled, theme_.titleText);
        ImGui::SetCursorScreenPos(ImVec2(textX - inset, pos.y - 1.0f * scale_));
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::InputTextWithHint("##name", usual.c_str(), &name))
            node.setName(name);
        // Chỉ hiện khung khi dùng tới, để lúc khác nó là một tiêu đề bình thường.
        if (ImGui::IsItemHovered() || ImGui::IsItemActive())
            draw->AddRect(offset(ImGui::GetItemRectMin(), 0, -1.0f * scale_), offset(ImGui::GetItemRectMax(), 0, 1.0f * scale_), theme_.border, 4.0f * scale_);
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(2);
        ImGui::PopFont();
        ImGui::SetItemTooltip("Click to name this node");
        ImGui::SetCursorScreenPos(pos);
    } else {
        draw->AddText(ImGui::GetFont(), 17.0f * scale_, ImVec2(textX, pos.y), theme_.titleText, node.label().c_str());
    }
    const std::string& detail = named && !node.name().empty() ? node.label() : types_[type].description;
    draw->AddText(ImVec2(textX, pos.y + badge - ImGui::GetFontSize()), theme_.previewText,
                  detail.c_str());
    // Thời gian tính, khi đáng kể và còn chỗ.
    if (const std::string time = timeText(node.took()); node.took() >= 1) {
        const float timeX = pos.x + ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(time.c_str()).x;
        if (timeX > textX + ImGui::CalcTextSize(detail.c_str()).x + 10.0f * scale_)
            draw->AddText(ImVec2(timeX, pos.y + badge - ImGui::GetFontSize()), theme_.previewText, time.c_str());
    }
    ImGui::Dummy(ImVec2(0, badge));
    ImGui::Separator();
}

// Panel khi có nhiều node đang được chọn.
void Editor::drawSelectionSummary()
{
    ImGui::TextDisabled("PROPERTIES");
    ImGui::Text("%zu nodes selected", selection_.size());
    ImGui::Separator();
    drawCommonSettings();
    ImGui::TextDisabled("Delete removes them all");
    ImGui::Separator();
    const float size = 20.0f * scale_;
    const std::vector<NodeId> ids(selection_.begin(), selection_.end());
    ImGuiListClipper clipper;  // có thể có hàng nghìn node
    clipper.Begin(static_cast<int>(ids.size()), size + ImGui::GetStyle().ItemSpacing.y);
    while (clipper.Step())
        for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
            const NodeId id = ids[static_cast<std::size_t>(i)];
            const int type = typeOf(id);
            const ImVec2 pos = ImGui::GetCursorScreenPos();
            ImGui::PushID(id);
            if (ImGui::Selectable("##only", false, ImGuiSelectableFlags_None, ImVec2(0, size)))
                selection_ = {id};
            ImGui::PopID();
            drawBadge(ImGui::GetWindowDrawList(), theme_, pos, size, theme_.accent(type), types_[type].icon);
            ImGui::GetWindowDrawList()->AddText(
                ImVec2(pos.x + size + 8.0f * scale_, pos.y + (size - ImGui::GetFontSize()) * 0.5f), theme_.titleText,
                (isNote(id) ? graph_.find(id)->label() : titleOf(id)).c_str());
        }
}

// Các lựa chọn và công tắc mà mọi node đang chọn đều có, đổi một lần cho tất cả.
void Editor::drawCommonSettings()
{
    if (selection_.empty())
        return;
    const auto find = [](const Node& node, const Choice& wanted) {
        const auto& all = node.choices();
        const auto found = std::find_if(all.begin(), all.end(), [&](const Choice& choice) {
            return choice.visible && choice.label == wanted.label && choice.options == wanted.options;
        });
        return found == all.end() ? -1 : static_cast<int>(found - all.begin());
    };
    const std::vector<Choice> choices = graph_.find(*selection_.begin())->choices();
    for (const Choice& choice : choices) {
        if (!choice.visible || std::any_of(selection_.begin(), selection_.end(), [&](NodeId id) {
                return find(*graph_.find(id), choice) < 0;
            }))
            continue;
        const bool same = std::all_of(selection_.begin(), selection_.end(), [&](NodeId id) {
            const Node& node = *graph_.find(id);
            return node.choices()[static_cast<std::size_t>(find(node, choice))].selected == choice.selected;
        });
        ImGui::TextUnformatted(choice.label.c_str());
        ImGui::PushID(choice.label.c_str());
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo("##common", same ? choice.value().c_str() : "Mixed", ImGuiComboFlags_HeightLarge)) {
            for (int option = 0; option < static_cast<int>(choice.options.size()); ++option) {
                if (!ImGui::Selectable(choice.options[static_cast<std::size_t>(option)].c_str(), same && option == choice.selected))
                    continue;
                for (const NodeId id : selection_) {
                    Node& node = *graph_.find(id);
                    if (const int index = find(node, choice); index >= 0)
                        node.setChoice(index, option);
                }
            }
            ImGui::EndCombo();
        }
        ImGui::PopID();
        ImGui::Spacing();
    }
    const auto findToggle = [](const Node& node, const Toggle& wanted) {
        const auto& all = node.toggles();
        const auto found = std::find_if(all.begin(), all.end(), [&](const Toggle& t) { return t.visible && t.label == wanted.label; });
        return found == all.end() ? -1 : static_cast<int>(found - all.begin());
    };
    const std::vector<Toggle> toggles = graph_.find(*selection_.begin())->toggles();
    for (const Toggle& toggle : toggles) {
        const auto count = [&](bool on) {
            return std::count_if(selection_.begin(), selection_.end(), [&](NodeId id) {
                const Node& node = *graph_.find(id);
                const int index = findToggle(node, toggle);
                return index >= 0 && node.toggles()[static_cast<std::size_t>(index)].on == on;
            });
        };
        const auto on = static_cast<std::size_t>(count(true));
        const auto off = static_cast<std::size_t>(count(false));
        if (!toggle.visible || on + off < selection_.size())
            continue;
        bool all = off == 0;
        if (toggleSwitch((toggle.label + (on > 0 && off > 0 ? " (mixed)" : "")).c_str(), &all))
            for (const NodeId id : selection_) {
                Node& node = *graph_.find(id);
                node.setToggle(findToggle(node, toggle), all);
            }
    }
}

// Biểu đồ byte rộng hết panel, trục 00 tới FF ở dưới, chỉ chuột vào cột để xem số đếm.
void Editor::drawChart(NodeId id, int type, const Node& node, float height)
{
    ImGui::Spacing();
    ImGui::TextUnformatted("byte counts");
    if (!node.inputValue(0).empty()) {
        const char* more = "Statistics";
        ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize(more).x);
        if (ImGui::TextLink(more))
            openViewer({ViewerKind::Bytes, id, true, 0}, BytesPage::Statistics);
        ImGui::SetItemTooltip("Entropy along the data and repeating distances");
    }
    const float labels = ImGui::GetTextLineHeightWithSpacing();
    const ImVec2 min = ImGui::GetCursorScreenPos();
    const ImVec2 size(ImGui::GetContentRegionAvail().x,
                      std::max(height - labels * 2 - ImGui::GetStyle().ItemSpacing.y * 2, 60.0f * scale_));
    const ImVec2 max(min.x + size.x, min.y + size.y);
    const float rounding = theme_.rounding * scale_ * 0.5f;
    const int columns = size.x >= 256 * 2 ? 256 : 128;
    const std::vector<std::size_t>& counts = node.byteCounts();
    ImGui::InvisibleButton("##chart", size);
    drawByteChart(ImGui::GetWindowDrawList(), theme_, min, max, counts, columns, theme_.accent(type), rounding);
    if (ImGui::IsItemHovered()) {
        const float inset = std::max(rounding, 2.0f);
        const float at = (ImGui::GetMousePos().x - min.x - inset) / (size.x - inset * 2);
        const int span = 256 / columns;
        const int first = std::clamp(static_cast<int>(at * static_cast<float>(columns)), 0, columns - 1) * span;
        ImGui::BeginTooltip();
        for (int byte = first; byte < first + span; ++byte) {
            const char shown = byte > 0x20 && byte < 0x7F ? static_cast<char>(byte) : ' ';
            ImGui::Text("%02X %c  %zu", byte, shown, counts[byte]);
        }
        ImGui::EndTooltip();
    }
    ImGui::TextDisabled("00");
    ImGui::SameLine(ImGui::GetCursorPosX() + (size.x - ImGui::CalcTextSize("80").x) * 0.5f);
    ImGui::TextDisabled("80");
    ImGui::SameLine(ImGui::GetCursorPosX() + size.x - ImGui::CalcTextSize("FF").x);
    ImGui::TextDisabled("FF");
}

void Editor::drawProperties()
{
    if (selection_.size() != 1) {
        drawSelectionSummary();
        return;
    }
    const NodeId id = *selection_.begin();
    Node& node = *graph_.find(id);
    const int type = typeOf(id);

    ImGui::PushID(id);
    drawPanelHeader(id, node);
    if (node.groupRole() == GroupRole::Inputs || node.groupRole() == GroupRole::Outputs) {
        drawGroupPorts(id, node);
        ImGui::PopID();
        return;
    }
    const NodeView view = viewOf(placedOf(id));
    Node& in = *graph_.find(view.inputId);
    Node& out = *graph_.find(view.outputId);
    if (node.groupRole() == GroupRole::Shell) {
        ImGui::Spacing();
        ImGui::TextUnformatted("Name");
        std::string name = node.name();
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::InputTextWithHint("##name", node.title().c_str(), &name))
            node.setName(name);
    }
    const RepeatPlan plan = node.groupRole() == GroupRole::Shell ? repeatPlan(graph_, projectNodes(), id) : RepeatPlan{};
    if (node.groupRole() == GroupRole::Shell)
        drawRepeat(id, plan, in, out);
    drawChoices(node);
    if (node.comparesInputs()) {
        ImGui::Spacing();
        ImGui::BeginDisabled(node.inputValue(0).empty() && node.inputValue(1).empty());
        if (ImGui::Button("Side by side", ImVec2(-FLT_MIN, 0)))
            openViewer({ViewerKind::Diff, id});
        ImGui::EndDisabled();
    }
    if (node.keepsGuesses()) {
        ImGui::Spacing();
        ImGui::BeginDisabled(node.inputValue(0).empty());
        if (ImGui::Button("Read both texts...", ImVec2(-FLT_MIN, 0)))
            openViewer({ViewerKind::Crib, id});
        ImGui::EndDisabled();
    }
    if (node.body() == BodyKind::Note) {
        ImGui::Spacing();
        ImGui::TextUnformatted("Text");
        std::string text = node.name();
        if (textBox("##note", &text, ImVec2(-FLT_MIN, 200.0f * scale_)))
            node.setName(text);
    }

    const auto shownOutputs = static_cast<int>(
        showsOutput(node) ? std::count_if(out.outputs().begin(), out.outputs().end(),
                                          [](const OutputPort& output) {
                                              return output.visible && !isShort(output.type);
                                          })
                          : 0);
    // Các input hex và text, cùng lưới output, chia đều phần còn trống của panel.
    auto filling = static_cast<int>(std::count_if(in.inputs().begin(), in.inputs().end(), fillsPanel))
                   + shownOutputs + (node.body() == BodyKind::Chart ? 1 : 0);
    // Chừa chỗ cho các ô một dòng chưa vẽ: tên port và ô nhập.
    auto lines = static_cast<int>(std::count_if(in.inputs().begin(), in.inputs().end(), [](const InputPort& input) {
        return input.visible && input.kind == InputKind::Line;
    }));
    const float lineHeight = ImGui::GetStyle().ItemSpacing.y + ImGui::GetTextLineHeightWithSpacing()
                             + ImGui::GetFrameHeightWithSpacing();
    const auto slotHeight = [&] {
        const float used = footerHeight_ + static_cast<float>(lines) * lineHeight;
        return (ImGui::GetContentRegionAvail().y - used) / static_cast<float>(std::max(filling, 1));
    };
    for (int i = 0; i < static_cast<int>(in.inputs().size()); ++i) {
        const InputPort& input = in.inputs()[i];
        if (!input.visible)
            continue;
        const float slot = slotHeight();
        const float top = ImGui::GetCursorPosY();
        const bool rounds = plan.roundsPort == i;
        const char* note = rounds ? "number of rounds" : graph_.linkTo(view.inputId, i) != nullptr ? "connected" : nullptr;
        ImGui::PushID(i);
        if (input.renamable) {
            std::string label = input.label;
            if (editableLabel(theme_, input.name, input.type, note, scale_, label))
                in.setInputLabel(i, label);
        } else {
            portLabel(theme_, input.shownName(), input.type, note, scale_);
        }
        if (rounds)
            shortLine(theme_, ValueType::Number, in.inputValue(i));
        else
            drawInput(view.inputId, in, i, slot - (ImGui::GetCursorPosY() - top));
        ImGui::PopID();
        if (fillsPanel(input))
            --filling;
        if (input.kind == InputKind::Line)
            --lines;
    }
    if (node.body() == BodyKind::Chart) {
        drawChart(id, type, node, slotHeight());
        --filling;
    }
    ImGui::PushID("output");
    for (int i = 0; showsOutput(node) && i < static_cast<int>(out.outputs().size()); ++i) {
        const OutputPort& output = out.outputs()[i];
        if (!output.visible || isShort(output.type))
            continue;
        const float slot = slotHeight();
        const float top = ImGui::GetCursorPosY();
        const char* note = out.outputState(i) == OutputState::Inactive ? "inactive" : nullptr;
        ImGui::PushID(i);
        if (output.renamable) {
            std::string label = output.label;
            if (editableLabel(theme_, output.name, output.type, note, scale_, label))
                out.setOutputLabel(i, label);
        } else {
            portLabel(theme_, output.shownName(), output.type, note, scale_);
            if (output.type == ValueType::Text && !out.outputValue(i).empty()) {
                ImGui::SameLine();
                if (ImGui::TextLink("Inspect"))
                    openViewer({ViewerKind::Bytes, view.outputId, false, i}, BytesPage::Text);
                ImGui::SetItemTooltip("Read all of it in a large window");
            }
        }
        drawNumbers(out, i);
        const float height = slot - (ImGui::GetCursorPosY() - top);
        if (output.type == ValueType::Text) {
            float rest = height;
            std::string text = longText(out.outputValue(i), rest);
            const ImVec2 size(-FLT_MIN, std::max(rest - ImGui::GetStyle().ItemSpacing.y, 80.0f * scale_));
            textBox("##text", &text, size, true);
        } else {
            drawHexGrid(view.outputId, false, i, out.outputValue(i), false, height);
        }
        ImGui::PopID();
        --filling;
    }
    ImGui::PopID();

    const float top = ImGui::GetCursorPosY();
    for (int i = 0; i < static_cast<int>(out.outputs().size()); ++i) {
        const OutputPort& output = out.outputs()[i];
        if (!output.visible || !isShort(output.type))
            continue;
        portLabel(theme_, output.shownName(), output.type, nullptr, scale_);
        shortLine(theme_, output.type, out.outputValue(i));
    }
    drawNodeFooter(id, node);
    footerHeight_ = ImGui::GetCursorPosY() - top;
    ImGui::PopID();
}

void Editor::drawChoices(Node& node)
{
    for (int i = 0; i < static_cast<int>(node.choices().size()); ++i) {
        const Choice& choice = node.choices()[i];
        if (!choice.visible)
            continue;
        ImGui::Spacing();
        ImGui::TextUnformatted(choice.label.c_str());
        ImGui::PushID(i);
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo("##choice", choice.value().c_str(), ImGuiComboFlags_HeightLarge)) {
            for (int option = 0; option < static_cast<int>(choice.options.size()); ++option) {
                const bool selected = option == choice.selected;
                if (ImGui::Selectable(choice.options[option].c_str(), selected))
                    node.setChoice(i, option);
                if (selected)
                    ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        ImGui::PopID();
    }
}

// Danh sách port của nhóm, khi chọn node Inputs hoặc Outputs bên trong nhóm.
void Editor::drawGroupPorts(NodeId id, Node& end)
{
    const bool inputs = end.groupRole() == GroupRole::Inputs;
    sectionLabel(inputs ? "GROUP INPUTS" : "GROUP OUTPUTS");
    std::optional<int> removed;
    for (int i = 0; i < static_cast<int>(end.inputs().size()); ++i) {
        const InputPort& port = end.inputs()[i];
        if (!port.visible)
            continue;
        ImGui::PushID(i);
        const float height = ImGui::GetFrameHeight();
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        std::string label = port.label;
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - height - spacing);
        if (ImGui::InputTextWithHint("##label", port.name.c_str(), &label))
            end.setInputLabel(i, label);
        ImGui::SameLine();
        if (ImGui::Button("##remove", ImVec2(height, height)))
            removed = i;
        ImGui::SetItemTooltip("Remove port");
        const ImVec2 min = ImGui::GetItemRectMin();
        const ImVec2 c(min.x + height * 0.5f, min.y + height * 0.5f);
        const float h = 4.0f * scale_;
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->AddLine(ImVec2(c.x - h, c.y - h), ImVec2(c.x + h, c.y + h), theme_.labelText, 1.5f * scale_);
        draw->AddLine(ImVec2(c.x - h, c.y + h), ImVec2(c.x + h, c.y - h), theme_.labelText, 1.5f * scale_);
        portLabel(theme_, port.type == ValueType::None ? "Connect it to get a type" : "Type", port.type, nullptr, scale_);
        ImGui::Spacing();
        ImGui::PopID();
    }
    if (removed)
        removePort(end, *removed);
    ImGui::Spacing();
    if (ImGui::Button("Add port", ImVec2(-FLT_MIN, 32.0f * scale_)) && !addPort(end))
        notify("A group has at most " + std::to_string(end.inputs().size()) + (inputs ? " inputs" : " outputs"), true);
    drawNodeFooter(id, end);
}

// Các thuộc tính số của một output, chia đều bề ngang trên một hàng.
void Editor::drawNumbers(Node& node, int output)
{
    const auto count = std::count_if(node.numbers().begin(), node.numbers().end(),
                                     [&](const Number& number) { return number.output == output; });
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float step = (ImGui::GetContentRegionAvail().x + spacing) / static_cast<float>(std::max<std::ptrdiff_t>(count, 1));
    const float left = ImGui::GetCursorPosX();
    // Vẽ hàng tên rồi tới hàng ô nhập, để các ô thẳng hàng.
    for (const bool names : {true, false}) {
        int column = 0;
        for (int i = 0; i < static_cast<int>(node.numbers().size()); ++i) {
            const Number& number = node.numbers()[i];
            if (number.output != output)
                continue;
            if (column > 0)
                ImGui::SameLine(left + step * static_cast<float>(column));
            ++column;
            if (names) {
                ImGui::TextDisabled("%s", number.label.c_str());
                continue;
            }
            char text[19] = "";  // tối đa 18 ký tự nên luôn vừa int64
            if (number.value)
                std::snprintf(text, sizeof text, "%lld", static_cast<long long>(*number.value));
            const auto digitsOnly = [](ImGuiInputTextCallbackData* data) {
                return (data->EventChar >= '0' && data->EventChar <= '9') || data->EventChar == '-' ? 0 : 1;
            };
            ImGui::PushID(i);
            ImGui::SetNextItemWidth(step - spacing);
            if (ImGui::InputTextWithHint("##number", number.hint.c_str(), text, sizeof text,
                                         ImGuiInputTextFlags_CallbackCharFilter, digitsOnly)) {
                const NumberInput input = parseNumber(toBytes(text));
                if (input.empty || input.value)  // đang gõ dở như "-" thì giữ số cũ
                    node.setNumber(i, input.value);
            }
            ImGui::PopID();
        }
    }
}

// height: chiều cao dành cho input hex và text, tính cả khoảng cách phía dưới.
void Editor::drawInput(NodeId id, Node& node, int i, float height)
{
    const InputPort& input = node.inputs()[i];
    const bool linked = graph_.linkTo(id, i) != nullptr;
    const float spacing = ImGui::GetStyle().ItemSpacing.y;

    switch (input.kind) {
    case InputKind::Data:
        if (input.type == ValueType::None)
            ImGui::TextDisabled("Connect this port inside the group first");
        else if (input.nextRound)
            ImGui::TextDisabled("Kept for the next round");
        else if (isShort(input.type))
            shortLine(theme_, input.type, node.inputValue(i));
        else
            ImGui::TextDisabled("%s", byteCount(node.inputValue(i).size()).c_str());
        break;
    case InputKind::Hex:
        drawHexGrid(id, true, i, linked ? node.inputValue(i) : input.local, !linked, height);
        break;
    case InputKind::Text: {
        // Chỉ đọc (không disable) khi đã nối, để vẫn cuộn được.
        std::string text = linked ? longText(node.inputValue(i), height) : toUtf8(input.local);
        if (linked)
            ImGui::PushStyleColor(ImGuiCol_Text, theme_.labelText);
        const ImVec2 box(-FLT_MIN, std::max(height - spacing, 80.0f * scale_));
        if (textBox("##text", &text, box, linked) && !linked)
            node.setLocal(i, toBytes(text));
        if (linked)
            ImGui::PopStyleColor();
        break;
    }
    case InputKind::Line: {
        ImGui::BeginDisabled(linked);
        std::string text = toUtf8(linked ? node.inputValue(i) : input.local);
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::InputText("##line", &text) && !linked)
            node.setLocal(i, toBytes(text));
        ImGui::EndDisabled();
        break;
    }
    case InputKind::OpenPath:
    case InputKind::SavePath: {
        ImGui::BeginDisabled(linked);
        std::string path = toUtf8(linked ? node.inputValue(i) : input.local);
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##path", "No file selected", &path);
        // Chỉ áp dụng khi nhập xong, không đọc/ghi file theo từng phím. Lệnh lưu cũng tính là nhập xong.
        if ((ImGui::IsItemDeactivatedAfterEdit() || (command_ && ImGui::IsItemActive())) && !linked)
            node.setLocal(i, toBytes(path));
        if (ImGui::Button("Browse...", ImVec2(-FLT_MIN, 0)))
            openDialog(id, i);
        ImGui::EndDisabled();
        break;
    }
    }
}

// Công tắc, nút hành động và thông báo của node.
// Cách lặp của nhóm.
void Editor::drawRepeat(NodeId id, const RepeatPlan& plan, const Node& in, Node& out)
{
    drawChoices(out);
    if (!plan.on)
        return;
    const bool splits = out.choices()[0].selected > 1;
    // Chọn một port; none là tên của lựa chọn không dùng port nào, nullptr = không có lựa chọn đó.
    const auto portCombo = [&](RepeatNumber number, int current, const char* none, const auto& ports, const auto& usable) {
        bool any = current >= 0;
        for (int i = 0; i < maxGroupPorts; ++i)
            any = any || usable(i);
        if (!any)
            return;
        const char* label = out.numbers()[number].label.c_str();
        ImGui::TextDisabled("%s", label);
        ImGui::PushID(label);
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo("##port", current >= 0 ? ports[current].shownName().c_str() : none)) {
            if (none != nullptr && ImGui::Selectable(none, current < 0))
                out.setNumber(number, std::nullopt);
            for (int i = 0; i < maxGroupPorts; ++i) {
                if (!usable(i))
                    continue;
                ImGui::PushID(i);
                if (ImGui::Selectable(ports[i].shownName().c_str(), i == current))
                    out.setNumber(number, i);
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        ImGui::PopID();
    };
    if (plan.blockSize > 0)
        drawNumbers(out, -2);
    else if (!splits && plan.roundsPort < 0)
        drawNumbers(out, -1);
    if (splits)
        portCombo(Split, plan.splitPort, nullptr, in.inputs(), [&](int i) { return canSplit(in, i); });
    else
        portCombo(RoundsFrom, plan.roundsPort, "This panel", in.inputs(), [&](int i) { return canCount(in, i); });
    portCombo(StopWhen, plan.stopPort, "Never", out.outputs(), [&](int i) { return canStop(out, i); });
    for (int i = 0; i < static_cast<int>(out.toggles().size()); ++i) {
        bool on = out.toggles()[i].on;
        if (out.toggles()[i].visible && toggleSwitch(out.toggles()[i].label.c_str(), &on))
            out.setToggle(i, on);
    }
    if (plan.table) {
        ImGui::BeginDisabled(static_cast<GroupEndNode&>(out).result() == nullptr);
        if (ImGui::Button("Open table", ImVec2(-FLT_MIN, 0)))
            openViewer({ViewerKind::Rounds, id});
        ImGui::EndDisabled();
    }
    if (splits || plan.join || plan.varies)
        return;
    ImGui::PushStyleColor(ImGuiCol_Text, theme_.previewText);
    ImGui::TextWrapped("Every round does the same work. Add a Previous Round or Round Number node inside the group, "
                       "or join all rounds.");
    ImGui::PopStyleColor();
}

// Hành động của node ảnh hưởng tới đâu, để phân biệt hai node cùng loại: tên file hoặc port nó nối tới.
std::string Editor::actionTarget(NodeId id) const
{
    const Node& node = *graph_.nodes().at(id);
    for (int i = 0; i < static_cast<int>(node.inputs().size()); ++i)
        if (node.inputs()[i].kind == InputKind::SavePath) {
            const std::string path = toUtf8(node.inputValue(i));
            return path.empty() ? "no file" : path.substr(path.find_last_of('/') + 1);
        }
    for (const Link& link : graph_.links())
        if (link.from == id)
            return "to " + graph_.nodes().at(link.to)->inputs()[link.toPort].shownName();
    return "not connected";
}

// Nhóm có nhiều node cần bấm: mỗi node một hàng với nút riêng, ngoài nút chạy tất cả.
void Editor::drawGroupActions(NodeId group)
{
    const std::vector<NodeId> actions = inFlowOrder(graph_, actionsIn(graph_, placed_, group));
    if (actions.size() < 2)
        return;
    sectionLabel("ACTIONS");
    const float width = 90.0f * scale_;
    for (const NodeId id : actions) {
        const Node& node = *graph_.find(id);
        ImGui::PushID(id);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(ellipsizeStart(titleOf(id), ImGui::GetFontSize(), ImGui::GetContentRegionAvail().x - width).c_str());
        ImGui::SameLine(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - width);
        ImGui::BeginDisabled(!node.canAct());
        if (ImGui::Button(node.actionLabel(), ImVec2(width, 0)))
            runAction(id);
        ImGui::EndDisabled();
        const std::string note = !node.error().empty() ? node.error() : node.status();
        ImGui::PushStyleColor(ImGuiCol_Text, node.error().empty() ? theme_.previewText : theme_.errorText);
        ImGui::TextWrapped("%s", (actionTarget(id) + (note.empty() ? "" : " - " + note)).c_str());
        ImGui::PopStyleColor();
        ImGui::PopID();
    }
}

void Editor::drawNodeFooter(NodeId id, Node& node)
{
    if (std::any_of(node.toggles().begin(), node.toggles().end(), [](const Toggle& t) { return t.visible; }))
        sectionLabel("OPTIONS");
    for (int i = 0; i < static_cast<int>(node.toggles().size()); ++i) {
        if (!node.toggles()[i].visible)
            continue;
        bool on = node.toggles()[i].on;
        if (toggleSwitch(node.toggles()[i].label.c_str(), &on))
            node.setToggle(i, on);
    }

    if (node.groupRole() == GroupRole::Shell)
        drawGroupActions(id);
    const NodeView view = viewOf(placedOf(id));
    if (!view.action.empty()) {
        const ImU32 accent = theme_.accent(typeOf(id));
        ImGui::BeginDisabled(!view.canAct);
        ImGui::PushStyleColor(ImGuiCol_Button, accent);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, withAlpha(accent, 220));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, withAlpha(accent, 180));
        ImGui::PushStyleColor(ImGuiCol_Text, theme_.canvasBg);
        if (ImGui::Button(view.action.c_str(), ImVec2(-FLT_MIN, 32.0f * scale_)))
            runAction(id);
        ImGui::PopStyleColor(4);
        ImGui::EndDisabled();
    }

    if (view.failed) {
        const float pad = 10.0f * scale_;
        const ImVec2 min = ImGui::GetCursorScreenPos();
        const float width = ImGui::GetContentRegionAvail().x;
        const char* text = view.message.c_str();
        const ImVec2 size = ImGui::CalcTextSize(text, nullptr, false, width - pad * 2);
        const ImVec2 max(min.x + width, min.y + size.y + pad * 2);
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(min, max, theme_.errorBg, ImGui::GetStyle().FrameRounding);
        draw->AddRect(min, max, theme_.error, ImGui::GetStyle().FrameRounding, scale_);
        draw->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(min.x + pad, min.y + pad), theme_.errorText,
                      text, nullptr, width - pad * 2);
        ImGui::Dummy(ImVec2(width, max.y - min.y));
    } else if (!view.message.empty()) {
        ImGui::TextDisabled("%s", view.message.c_str());
    }
    if (!dialogMessage_.empty())
        ImGui::TextWrapped("%s", dialogMessage_.c_str());
}

// Số byte và lưới hex. height tính cả dòng số byte và khoảng cách phía dưới.
// input chỉ dùng khi editable.
void Editor::drawHexGrid(NodeId id, bool input, int port, const Bytes& data, bool editable, float height)
{
    const bool focused = editable && hex_.node == id && hex_.input == port;
    ImGui::TextDisabled("%s", byteCount(data.size()).c_str());
    if (!data.empty()) {
        const char* label = "Inspect";
        ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize(label).x);
        if (ImGui::TextLink(label))
            openViewer({ViewerKind::Bytes, id, input, port});
        ImGui::SetItemTooltip("Search, jump and read values in a large window");
    }
    const float gridHeight =
        std::max(height - ImGui::GetTextLineHeightWithSpacing() - ImGui::GetStyle().ItemSpacing.y, 80.0f * scale_);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * scale_, 8.0f * scale_));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme_.nodeBg);
    ImGui::BeginChild("hex", ImVec2(0, gridHeight), ImGuiChildFlags_Borders);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    const float cellHeight = theme_.hexCellHeight * scale_;
    const float offsetWidth = 44.0f * scale_;
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float rowWidth = avail.x;
    // Panel đủ rộng cho các ô cỡ thường thì gấp đôi số cột.
    int columns = hexColumns;
    while (columns < 32 && rowWidth - offsetWidth >= static_cast<float>(columns * 2) * theme_.hexCellWidth * scale_)
        columns *= 2;
    const auto perRow = static_cast<std::size_t>(columns);
    const float cellWidth = (rowWidth - offsetWidth) / static_cast<float>(columns);
    // Dữ liệu ngắn thì thêm hàng trống cho lưới lấp đầy panel.
    const int rows = std::max(static_cast<int>(data.size() / perRow) + 1, static_cast<int>(avail.y / cellHeight));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));

    if (focused && hex_.follow) {
        const float top = static_cast<float>(hex_.cursor.index / perRow) * cellHeight;
        const float visible = ImGui::GetWindowHeight() - 16.0f * scale_;
        if (top < ImGui::GetScrollY())
            ImGui::SetScrollY(top);
        else if (top + cellHeight > ImGui::GetScrollY() + visible)
            ImGui::SetScrollY(top + cellHeight - visible);
        hex_.follow = false;
    }

    // Kéo chuột để chọn; ra ngoài mép trên hoặc dưới thì cuộn theo.
    if (focused && hex_.selecting) {
        const ImVec2 start = ImGui::GetCursorScreenPos();
        const ImVec2 mouse = ImGui::GetMousePos();
        const int row = std::clamp(static_cast<int>(std::floor((mouse.y - start.y) / cellHeight)), 0, rows - 1);
        const int column = std::clamp(static_cast<int>((mouse.x - start.x - offsetWidth) / cellWidth), 0, columns - 1);
        const std::size_t cell = std::min(static_cast<std::size_t>(row) * perRow + static_cast<std::size_t>(column), data.size());
        if (cell != hex_.cursor.index) {
            moveHex(data.size(), hex_.cursor, cell, true);
            hex_.follow = true;
        }
        hex_.selecting = ImGui::IsMouseDown(ImGuiMouseButton_Left);
    }

    ImGuiListClipper clipper;  // chỉ vẽ các hàng đang nhìn thấy
    clipper.Begin(rows, cellHeight);
    while (clipper.Step()) {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            const ImVec2 pos = ImGui::GetCursorScreenPos();
            const ImVec2 grid(pos.x + offsetWidth, pos.y);
            const auto first = static_cast<std::size_t>(row) * perRow;

            ImGui::PushID(row);
            ImGui::InvisibleButton("row", ImVec2(rowWidth, cellHeight));
            if (editable && ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                if (const auto cell = hexCellAt(theme_, ImGui::GetMousePos(), grid, cellWidth, scale_, first, 1, columns)) {
                    clickHex(id, port, *cell, false, columns);
                    hex_.selecting = true;
                }
            }
            ImGui::PopID();

            ImDrawList* draw = ImGui::GetWindowDrawList();
            char offset[24];
            std::snprintf(offset, sizeof offset, "%04zX", first);
            draw->AddText(ImGui::GetFont(), theme_.textSize * scale_, ImVec2(pos.x, pos.y + 2.0f * scale_),
                          theme_.previewText, offset);
            drawHexRows(draw, theme_, grid, cellWidth, scale_, data, first, 1, focused ? &hex_.cursor : nullptr,
                        editable, columns);
        }
    }

    ImGui::PopStyleVar();
    ImGui::EndChild();
}
