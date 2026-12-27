#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <utility>

#include "editor/editor.h"
#include "editor/node_view.h"
#include "editor/widgets.h"
#include "imgui_internal.h"
#include "misc/cpp/imgui_stdlib.h"
#include "project/group.h"

// Trang Bytes của cửa sổ Inspect: lưới byte, tìm kiếm, đánh dấu và tạo node từ đoạn đang chọn.

namespace {

constexpr int viewerColumns = 16;
constexpr std::size_t maxMatches = 100'000;

}  // namespace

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
    ImGui::SameLine();
    const float right = ImGui::GetContentRegionMax().x;
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), right - 150.0f * scale_));
    ImGui::SetNextItemWidth(std::max(right - ImGui::GetCursorPosX(), 60.0f * scale_));
    if (ImGui::InputTextWithHint("##goto", "Go to 100 or 0x64", &bytes_.go))
        if (const auto wanted = parseOffset(bytes_.go); wanted && *wanted < data.size())
            jumpTo(*wanted, 1);

    // Lưới bên trái, cách hiểu vùng chọn ở bên phải.
    const ImVec2 room = ImGui::GetContentRegionAvail();
    const float side = std::min(250.0f * scale_, room.x * 0.4f);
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
    line("selected", byteCount(count));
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
    const bool overCut = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
    if (ImGui::Button("Change with a Patch node", ImVec2(-FLT_MIN, 0)))
        patchSelection(begin, selected);
    ImGui::EndDisabled();
    if (!viewedOutput() && (overCut || ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)))
        ImGui::SetTooltip("This data was typed into the node. Put it in a Hex or Text node first.");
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
    ImFont* font = ImGui::GetFont();
    // Chỗ hẹp thì chữ nhỏ lại để đủ 16 cột: địa chỉ, 16 ô rộng ít nhất 2.4 chữ, phần chữ.
    const float fullText = theme_.textSize * scale_;
    const float needed = font->CalcTextSizeA(fullText, FLT_MAX, 0.0f, "0").x * (11 + 2 + viewerColumns + 1 + viewerColumns * 2.4f);
    const float text = fullText * std::clamp(area.x / needed, 0.5f, 1.0f);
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
        char address[24];
        std::snprintf(address, sizeof address, "%08zX", other != nullptr ? bytes_.lines.sourceFrom(first, second) : first);
        const float inset = (rowHeight - text) * 0.5f;
        draw->AddText(font, text, ImVec2(origin.x, y + inset), theme_.previewText, address);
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
                draw->AddRectFilled(hex, offset(hex, cell, rowHeight), withAlpha(color, 75));
                draw->AddRectFilled(character, offset(character, letter, rowHeight), withAlpha(color, 75));
                if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(hex, offset(hex, cell, rowHeight)))
                    pointed = mark;
            }
            if (chosen || differs || matched(i)) {
                const ImU32 color = differs  ? withAlpha(theme_.error, chosen ? 190 : 110)
                                    : chosen ? withAlpha(theme_.borderSelected, 110)
                                             : withAlpha(theme_.portText, 70);
                draw->AddRectFilled(hex, offset(hex, cell, rowHeight), color);
                draw->AddRectFilled(character, offset(character, letter, rowHeight), color);
            }
            if (!here) {  // chỉ bên kia có byte này
                const float middle = y + rowHeight * 0.5f;
                draw->AddLine(ImVec2(hex.x, middle), ImVec2(hex.x + cell, middle), withAlpha(theme_.error, 90), scale_);
                continue;
            }
            const std::uint8_t byte = data[*here];
            char value[4];
            std::snprintf(value, sizeof value, "%02X", static_cast<unsigned>(byte));
            draw->AddText(font, text, offset(hex, (cell - letter * 2) * 0.5f, inset),
                          byte == 0 ? theme_.previewText : theme_.titleText, value);
            const bool printable = byte >= 0x20 && byte < 0x7F;
            const char shown[2] = {printable ? static_cast<char>(byte) : '.', '\0'};
            draw->AddText(font, text, offset(character, 0, inset), printable ? theme_.labelText : theme_.previewText, shown);
        }
    }
    if (pointed >= 0 && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        const Mark& mark = (*marks)[static_cast<std::size_t>(pointed)];
        ImGui::SetTooltip("%s, %s", mark.name.c_str(), byteCount(mark.size).c_str());
    }
    if (rows > visible) {
        const ImRect box(ImVec2(origin.x + area.x, origin.y), ImVec2(origin.x + area.x + bar, origin.y + area.y));
        ImGui::ScrollbarEx(box, ImGui::GetID("scroll"), ImGuiAxis_Y, &bytes_.top, visible, rows);
    }
    ImGui::EndChild();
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
        ImGui::GetWindowDrawList()->AddRectFilled(offset(corner, inset, inset), offset(corner, swatch - inset, swatch - inset),
                                                  markColor(theme_, mark.color), 3.0f * scale_);
        ImGui::SameLine(0, spacing);
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - swatch - spacing);
        ImGui::InputText("##name", &mark.name);
        ImGui::SameLine(0, spacing);
        if (ImGui::Button("x", ImVec2(swatch, 0)))
            removed = i;
        const std::string where = std::to_string(mark.begin) + " to " + std::to_string(mark.begin + mark.size - 1) + ", "
                                  + byteCount(mark.size);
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
    addNode(typeNamed(typeName), pos);
    const NodeId id = placed_.back().id;
    placed_.back().group = box.group;
    if (box.group != view_)
        goTo(id);
    viewer_->node = 0;  // cửa sổ tự đóng ở lần vẽ tới
    return id;
}

// Node Patch ghi đè đúng đoạn đang chọn, điền sẵn các byte hiện có để sửa tiếp.
void Editor::patchSelection(std::size_t begin, const Bytes& selected)
{
    constexpr std::size_t mostTyped = 4096;  // dài hơn thì không ai sửa bằng tay
    const PortRef source = *viewedOutput();
    const NodeId id = addBehind(source, "Patch");
    Node& patch = *graph_.find(id);
    patch.setLocal(1, toBytes(std::to_string(begin)));
    if (selected.size() <= mostTyped)
        patch.setLocal(2, selected);
    graph_.connect(source.node, source.port, id, 0);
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
