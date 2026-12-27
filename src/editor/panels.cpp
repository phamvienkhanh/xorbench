#include <algorithm>
#include <cfloat>
#include <cstdio>

#include "editor/editor.h"
#include "editor/node_view.h"
#include "editor/panel_fields.h"
#include "editor/widgets.h"
#include "misc/cpp/imgui_stdlib.h"
#include "project/group.h"

// Panel thuộc tính bên phải; các ô của nó nằm trong panel_fields.cpp.

namespace {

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

}  // namespace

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

    if (node.codeRun() != nullptr) {
        drawFunction(id, node);
        ImGui::PopID();
        return;
    }

    if (node.body() == BodyKind::State) {
        const bool linked = graph_.linkTo(id, 0) != nullptr;
        drawNumbers(node, -1 - node.choices()[0].selected);  // Array: số phần tử, Matrix: hàng và cột
        portLabel(theme_, node.inputs()[0].shownName(), ValueType::Bytes, linked ? "connected" : nullptr, scale_);
        drawStateGrid(id, 0, node.outputValue(0), !linked, ImGui::GetContentRegionAvail().y - footerHeight_);
        const float top = ImGui::GetCursorPosY();
        drawNodeFooter(id, node);
        footerHeight_ = ImGui::GetCursorPosY() - top;
        ImGui::PopID();
        return;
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
        } else if (output.type == ValueType::State) {
            drawStateGrid(view.outputId, i, out.outputValue(i), false, height);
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
