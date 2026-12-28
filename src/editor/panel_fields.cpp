#include <algorithm>
#include <cfloat>
#include <cstdio>

#include "core/parse.h"
#include "core/table_node.h"
#include "editor/editor.h"
#include "editor/panel_fields.h"
#include "editor/widgets.h"
#include "misc/cpp/imgui_stdlib.h"
#include "project/group.h"

// Từng loại ô trong panel thuộc tính: lựa chọn, số, input, lưới hex, cách lặp của nhóm.

namespace {

// Nhãn nhỏ sát mép phải của một dòng. Trả về bề ngang.
float rightTag(const std::string& tag, ImU32 color, ImVec2 pos, float width, float height, float scale)
{
    const ImVec2 size = ImGui::CalcTextSize(tag.c_str());
    const float pad = 7.0f * scale;
    const float right = pos.x + width;
    const float top = pos.y + (height - size.y) * 0.5f;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(ImVec2(right - size.x - pad * 2, top - 2.0f * scale), ImVec2(right, top + size.y + 2.0f * scale),
                        withAlpha(color, 38), size.y);
    draw->AddText(ImVec2(right - size.x - pad, top), color, tag.c_str());
    return size.x + pad * 2;
}

}  // namespace

void sectionLabel(const char* text)
{
    ImGui::Spacing();
    ImGui::TextDisabled("%s", text);
}

void portLabel(const Theme& theme, const std::string& name, ValueType valueType, const char* note, float scale)
{
    const char* type = valueType == ValueType::Text     ? "text"
                       : valueType == ValueType::Bool   ? "bool"
                       : valueType == ValueType::Number ? "number"
                       : valueType == ValueType::State  ? "state"
                       : valueType == ValueType::None   ? "no type"
                                                        : "bytes";
    rightTag(note != nullptr ? note : type, theme.portColor(valueType), ImGui::GetCursorScreenPos(), ImGui::GetContentRegionAvail().x,
             ImGui::GetTextLineHeight(), scale);
    ImGui::TextUnformatted(name.c_str());
}

bool editableLabel(const Theme& theme, const std::string& name, ValueType type, const char* note, float scale,
                   std::string& label)
{
    float width = ImGui::GetContentRegionAvail().x;
    if (note != nullptr)
        width -= rightTag(note, theme.portColor(type), ImGui::GetCursorScreenPos(), width, ImGui::GetFrameHeight(), scale) + ImGui::GetStyle().ItemSpacing.x;
    ImGui::SetNextItemWidth(width);
    return ImGui::InputTextWithHint("##label", name.c_str(), &label);
}

bool foldRow(const Theme& theme, const std::string& name, const char* note, ImU32 noteColor, bool open, bool wide, float scale)
{
    const ImVec2 min = ImGui::GetCursorScreenPos();
    const float height = ImGui::GetFrameHeight();
    const float width = wide ? ImGui::GetContentRegionAvail().x : 14.0f * scale;
    ImGui::PushID("fold");
    const bool clicked = ImGui::InvisibleButton(name.empty() ? "row" : name.c_str(), ImVec2(width, height));
    ImGui::PopID();
    const ImU32 color = ImGui::IsItemHovered() ? theme.titleText : theme.labelText;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    drawArrow(draw, ImVec2(min.x + 6.0f * scale, min.y + height * 0.5f), open, color, scale);
    draw->AddText(ImVec2(min.x + 18.0f * scale, min.y + (height - ImGui::GetFontSize()) * 0.5f), note != nullptr ? theme.titleText : color, name.c_str());
    if (note != nullptr)
        rightTag(note, noteColor, min, width, height, scale);
    return clicked;
}

std::string linkedText(const InputPort& input, const Bytes& value)
{
    if (isShort(input.type))
        return "connected, " + shortText(input.type, value);
    if (input.type == ValueType::State)
        return "connected, " + (shapeOf(value) ? shapeOf(value)->text() : "no result");
    return "connected, " + byteCount(value.size());
}

void shortLine(const Theme& theme, ValueType type, const Bytes& value)
{
    ImGui::PushStyleColor(ImGuiCol_Text, shortColor(theme, type, value));
    ImGui::TextUnformatted(shortText(type, value).c_str());
    ImGui::PopStyleColor();
}

std::string longText(const Bytes& value, float& height)
{
    constexpr std::ptrdiff_t most = 64 * 1024;
    if (value.size() <= static_cast<std::size_t>(most))
        return toUtf8(value);
    ImGui::TextDisabled("First 64 KB of %zu bytes", value.size());
    height -= ImGui::GetTextLineHeightWithSpacing();
    return toUtf8(Bytes(value.begin(), value.begin() + most));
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

// Đặt một bảng quen thuộc vào node.
void Editor::drawPresets(TableNode& node, bool linked)
{
    ImGui::Spacing();
    ImGui::BeginDisabled(linked);
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo("##preset", linked ? "The table comes from a wire" : "Load a known table...")) {
        for (int i = 0; i < static_cast<int>(node.presets().size()); ++i)
            if (ImGui::Selectable(node.presets()[static_cast<std::size_t>(i)].c_str()))
                node.usePreset(i);
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
}

// Tính chất của bảng, tính lại khi node tính lại.
void Editor::drawFacts(NodeId id, const TableNode& node)
{
    if (facts_.first != std::pair(id, node.computed())) {
        facts_ = {{id, node.computed()}, {}};
        for (const TableNode::Fact& fact : node.facts())
            facts_.second.push_back({fact.name, fact.value, fact.help});
    }
    if (facts_.second.empty())
        return;
    sectionLabel("PROPERTIES");
    for (const auto& [name, value, help] : facts_.second) {
        ImGui::TextUnformatted(name.c_str());
        if (ImGui::BeginItemTooltip()) {
            ImGui::PushTextWrapPos(ImGui::GetFontSize() * 24);
            ImGui::TextUnformatted(help.c_str());
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
        }
        ImGui::SameLine();
        const float width = ImGui::CalcTextSize(value.c_str()).x;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(ImGui::GetContentRegionAvail().x - width, 0.0f));
        ImGui::TextUnformatted(value.c_str());
    }
}

// Dấu × của nút xóa.
void Editor::drawCross(ImVec2 min, float size) const
{
    const ImVec2 c(min.x + size * 0.5f, min.y + size * 0.5f);
    const float h = 4.0f * scale_;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddLine(ImVec2(c.x - h, c.y - h), ImVec2(c.x + h, c.y + h), theme_.labelText, 1.5f * scale_);
    draw->AddLine(ImVec2(c.x - h, c.y + h), ImVec2(c.x + h, c.y - h), theme_.labelText, 1.5f * scale_);
}

// Danh sách port của nhóm, khi chọn node Inputs hoặc Outputs bên trong nhóm.
void Editor::drawGroupPorts(Node& end)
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
        drawCross(ImGui::GetItemRectMin(), height);
        ImGui::Spacing();
        portLabel(theme_, port.type == ValueType::None ? "Connect it to get a type" : "Type", port.type, nullptr, scale_);
        ImGui::Spacing();
        ImGui::PopID();
    }
    if (removed)
        removePort(end, *removed);
    ImGui::Spacing();
    if (ImGui::Button("Add port", ImVec2(-FLT_MIN, 32.0f * scale_)) && !addPort(end))
        notify("A group has at most " + std::to_string(end.inputs().size()) + (inputs ? " inputs" : " outputs"), true);
    if (std::any_of(end.toggles().begin(), end.toggles().end(), [](const Toggle& t) { return t.visible; }) && section("SETTINGS", settings_.settingsOpen))
        drawToggles(end);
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
        else if (input.type == ValueType::State)
            ImGui::TextDisabled("%s", !linked ? "Connect a State node" : shapeOf(node.inputValue(i)) ? shapeOf(node.inputValue(i))->text().c_str() : "No result yet");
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
        const ImVec2 box(-FLT_MIN, std::max(height - spacing, minFieldHeight * scale_));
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
    drawToggles(out);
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

// Hình dạng và lưới của một state. editable: đang gõ thẳng vào node State, dữ liệu là input đầu tiên của nó.
void Editor::drawStateGrid(NodeId id, int output, const Bytes& value, bool editable, float height)
{
    const std::optional<StateShape> shape = shapeOf(value);
    if (!shape) {
        ImGui::TextDisabled("No result yet");
        return;
    }
    ImGui::TextDisabled("%s, %s", shape->text().c_str(), byteCount(shape->bytes()).c_str());
    const char* label = "Inspect";
    ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize(label).x);
    if (ImGui::TextLink(label))
        openViewer({ViewerKind::Bytes, id, false, output});
    ImGui::SetItemTooltip("Search, jump and read values in a large window");
    const float gridHeight = std::max(height - ImGui::GetTextLineHeightWithSpacing() - ImGui::GetStyle().ItemSpacing.y, minFieldHeight * scale_);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * scale_, 8.0f * scale_));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, theme_.nodeBg);
    ImGui::BeginChild("state", ImVec2(0, gridHeight), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    const StateGrid grid = stateGrid(theme_, *shape, ImGui::GetContentRegionAvail().x, scale_, true);
    const float cellHeight = theme_.hexCellHeight * scale_;
    const bool focused = editable && hex_.node == id;
    if (focused && hex_.follow) {
        const float top = static_cast<float>(hex_.cursor.index / static_cast<std::size_t>(grid.columns)) * cellHeight;
        const float visible = ImGui::GetWindowHeight() - 16.0f * scale_;
        if (top < ImGui::GetScrollY())
            ImGui::SetScrollY(top);
        else if (top + cellHeight > ImGui::GetScrollY() + visible)
            ImGui::SetScrollY(top + cellHeight - visible);
        hex_.follow = false;
    }
    const Bytes data = stateData(value);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    ImGuiListClipper clipper;
    clipper.Begin(grid.rows, cellHeight);
    while (clipper.Step()) {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const int rows = clipper.DisplayEnd - clipper.DisplayStart;
        if (rows <= 0)
            continue;
        ImGui::PushID(clipper.DisplayStart);
        ImGui::InvisibleButton("rows", ImVec2(grid.labelWidth + grid.cellWidth * static_cast<float>(grid.columns), cellHeight * static_cast<float>(rows)));
        if (editable && ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            if (const auto cell = stateCellAt(theme_, *shape, grid, at, clipper.DisplayStart, rows, ImGui::GetMousePos(), scale_))
                clickHex(id, 0, *cell, false, grid.columns);
        ImGui::PopID();
        drawStateRows(ImGui::GetWindowDrawList(), theme_, *shape, data, grid, at, clipper.DisplayStart, rows, focused ? &hex_.cursor : nullptr,
                      editable, scale_);
    }
    ImGui::PopStyleVar();
    ImGui::EndChild();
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
        std::max(height - ImGui::GetTextLineHeightWithSpacing() - ImGui::GetStyle().ItemSpacing.y, minFieldHeight * scale_);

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
