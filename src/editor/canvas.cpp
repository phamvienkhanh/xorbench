#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <map>
#include <utility>
#include <vector>

#include "editor/editor.h"
#include "project/group.h"
#include "editor/widgets.h"
#include "misc/cpp/imgui_stdlib.h"

namespace {

constexpr int nodeHexRows = 3;   // node chỉ hiện một ít byte đầu
constexpr int nodeTextLines = 3;

struct Box {
    ImVec2 min;
    ImVec2 max;

    bool contains(ImVec2 p) const { return p.x >= min.x && p.x < max.x && p.y >= min.y && p.y < max.y; }
    bool touches(const Box& b, float margin) const
    {
        return b.min.x < max.x + margin && b.max.x > min.x - margin && b.min.y < max.y + margin && b.max.y > min.y - margin;
    }
};

// Vị trí các phần của một node trên màn hình. Box rỗng = không có phần đó.
struct NodeLayout {
    Box frame{};
    std::vector<float> inputY;  // tâm từng port; port ẩn không chiếm hàng
    std::vector<float> outputY;
    float countTop = 0;  // nhãn số byte, phía trên lưới hex hoặc preview
    Box body{};          // nút đường dẫn, lưới hex, ô text hoặc preview
    Box action{};
    Box message{};       // lỗi, đang chờ hoặc trạng thái
};

ImVec2 offset(ImVec2 p, float x, float y)
{
    return ImVec2(p.x + x, p.y + y);
}

int pathInput(const Node& node)
{
    for (int i = 0; i < static_cast<int>(node.inputs().size()); ++i) {
        const InputKind kind = node.inputs()[i].kind;
        if (kind == InputKind::OpenPath || kind == InputKind::SavePath)
            return i;
    }
    return 0;
}

// Bỏ bớt phần cuối cho vừa bề ngang.
std::string ellipsizeEnd(const std::string& text, float fontSize, float width)
{
    ImFont* font = ImGui::GetFont();
    if (font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text.c_str()).x <= width)
        return text;
    const float dots = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, "...").x;
    const char* cut = nullptr;
    font->CalcTextSizeA(fontSize, width - dots, 0.0f, text.c_str(), nullptr, &cut);
    return std::string(text.c_str(), cut) + "...";
}

// Output để xem trước: cái đầu tiên không nằm ở nhánh bị tắt.
int previewOutput(const Node& node)
{
    for (int i = 0; i < static_cast<int>(node.outputs().size()); ++i)
        if (node.outputState(i) != OutputState::Inactive)
            return i;
    return 0;
}

std::string previewText(const Bytes& data, ValueType type)
{
    if (data.empty())
        return "empty";
    if (type == ValueType::Text) {
        // Dòng đầu, đủ dài cho bề ngang của node.
        const auto limit = data.begin() + static_cast<std::ptrdiff_t>(std::min<std::size_t>(data.size(), 64));
        return toUtf8(Bytes(data.begin(), std::find(data.begin(), limit, '\n')));
    }
    std::string text;
    for (std::size_t i = 0; i < std::min<std::size_t>(data.size(), 6); ++i) {
        char hex[4];
        std::snprintf(hex, sizeof hex, "%02X ", static_cast<unsigned>(data[i]));
        text += hex;
    }
    return data.size() > 6 ? text + "..." : text;
}

// Kích thước ghi chú, tọa độ world. File project có thể chứa số bất kỳ.
ImVec2 noteSize(const Node& note)
{
    const auto size = [&](int i, std::int64_t min) {
        return static_cast<float>(std::clamp<std::int64_t>(note.numbers()[i].value.value_or(0), min, 20000));
    };
    return ImVec2(size(0, 100), size(1, 40));
}

// Với ghi chú, body là dải chữ để cầm kéo và action là góc để đổi kích thước.
NodeLayout layoutNote(const Node& note, const Theme& theme, ImVec2 min, float scale)
{
    const ImVec2 size = noteSize(note);
    const ImVec2 max = offset(min, size.x * scale, size.y * scale);
    const float pad = theme.padding * scale;
    const float text = ImGui::GetFont()->CalcTextSizeA(theme.titleSize * scale, FLT_MAX, size.x * scale - pad * 2,
                                                       note.name().empty() ? "Note" : note.name().c_str()).y;
    const float corner = 16.0f * scale;
    NodeLayout layout;
    layout.frame = {min, max};
    layout.body = {min, ImVec2(max.x, std::min(max.y, min.y + text + pad * 2))};
    layout.action = {ImVec2(max.x - corner, max.y - corner), max};
    return layout;
}

// Chuột có đang ở phần nhận click của node không. Phần còn lại của ghi chú là nền canvas.
bool grabbable(const Node& node, const NodeLayout& layout, ImVec2 mouse)
{
    if (node.body() == BodyKind::Note)
        return layout.body.contains(mouse) || layout.action.contains(mouse);
    return layout.frame.contains(mouse);
}

ImU32 noteColor(const Theme& theme, const Node& note)
{
    const ImU32 colors[] = {theme.portText,   theme.portNumber, theme.valueTrue,
                            theme.valueFalse, theme.portBool,   theme.labelText};
    return colors[note.choices()[0].selected];
}

void drawNote(ImDrawList* draw, const Theme& theme, const Node& note, const NodeLayout& layout, bool selected, float scale)
{
    const ImU32 color = noteColor(theme, note);
    const float rounding = theme.rounding * scale;
    const float pad = theme.padding * scale;
    const Box& frame = layout.frame;
    draw->AddRectFilled(frame.min, frame.max, withAlpha(color, 30), rounding);
    draw->AddRect(frame.min, frame.max, selected ? theme.borderSelected : withAlpha(color, 150), rounding,
                  (selected ? theme.selectedThickness : theme.borderThickness) * scale);
    draw->PushClipRect(frame.min, frame.max, true);
    const bool empty = note.name().empty();
    draw->AddText(ImGui::GetFont(), theme.titleSize * scale, offset(frame.min, pad, pad),
                  empty ? theme.previewText : theme.titleText, empty ? "Note" : note.name().c_str(), nullptr,
                  frame.max.x - frame.min.x - pad * 2);
    for (const float inset : {4.0f, 8.0f, 12.0f})
        draw->AddLine(offset(frame.max, -inset * scale - 2.0f * scale, -3.0f * scale),
                      offset(frame.max, -3.0f * scale, -inset * scale - 2.0f * scale), withAlpha(color, 200), scale);
    draw->PopClipRect();
}

NodeLayout layoutNode(const NodeView& view, const Theme& theme, ImVec2 min, float scale)
{
    const Node& node = view.node;
    if (node.body() == BodyKind::Note)
        return layoutNote(node, theme, min, scale);
    const float pad = theme.padding * scale;
    const float width = theme.nodeWidth * scale;
    const float textSize = theme.textSize * scale;
    const float rowHeight = theme.rowHeight * scale;
    const float portTop = min.y + theme.headerHeight * scale + pad;
    // Đặt tâm các port vào ys, trả về vị trí ngay dưới hàng cuối.
    const auto placePorts = [&](const auto& ports, std::vector<float>& ys) {
        float top = portTop;
        for (const auto& port : ports) {
            ys.push_back(top + rowHeight * 0.5f);
            if (port.visible)
                top += rowHeight;
        }
        return top;
    };
    NodeLayout layout;
    const float inputBottom = placePorts(view.in.inputs(), layout.inputY);
    float y = std::max(inputBottom, placePorts(view.out.outputs(), layout.outputY));

    const auto box = [&](float height) {
        const Box b{ImVec2(min.x + pad, y), ImVec2(min.x + width - pad, y + height)};
        y += height + pad;
        return b;
    };

    switch (node.body()) {
    case BodyKind::Preview:
        if (!isShort(node.outputs()[previewOutput(node)].type)) {  // số byte của true/false không có ý nghĩa
            layout.countTop = y;
            y += textSize + pad * 0.5f;
        }
        layout.body = box(textSize + pad * 1.5f);
        break;
    case BodyKind::Path:
        layout.body = box(theme.buttonHeight * scale);
        break;
    case BodyKind::Hex:
        layout.countTop = y;
        y += textSize + pad * 0.5f;
        layout.body = box(nodeHexRows * theme.hexCellHeight * scale);
        break;
    case BodyKind::Text:
        layout.body = box(nodeTextLines * textSize + pad * 2);
        break;
    case BodyKind::Group:
        layout.body = box(theme.buttonHeight * scale);
        break;
    case BodyKind::Chart:
        layout.body = box(theme.buttonHeight * 2 * scale);
        break;
    case BodyKind::Note:
    case BodyKind::None:
        y += pad;
        break;
    }
    if (!view.action.empty())
        layout.action = box(theme.buttonHeight * scale);

    if (!view.message.empty()) {
        const ImVec2 size =
            ImGui::GetFont()->CalcTextSizeA(textSize, FLT_MAX, width - pad * 4, view.message.c_str());
        layout.message = box(size.y + pad);
    }

    layout.frame = {min, ImVec2(min.x + width, y)};
    return layout;
}

ImVec2 portPos(const NodeLayout& layout, bool isInput, int index)
{
    const float x = isInput ? layout.frame.min.x : layout.frame.max.x;
    return ImVec2(x, isInput ? layout.inputY[index] : layout.outputY[index]);
}

int portCount(const NodeView& view, bool isInput)
{
    return static_cast<int>(isInput ? view.in.inputs().size() : view.out.outputs().size());
}

bool portVisible(const NodeView& view, bool isInput, int index)
{
    return isInput ? view.in.inputs()[index].visible : view.out.outputs()[index].visible;
}

ValueType portType(const NodeView& view, bool isInput, int index)
{
    return isInput ? view.in.inputs()[index].type : view.out.outputs()[index].type;
}

// Chỉ số port nằm dưới chuột, -1 nếu không có.
int portAt(const NodeView& view, const NodeLayout& layout, const Theme& theme, float scale, bool isInput, ImVec2 mouse)
{
    const int count = portCount(view, isInput);
    const float radius = theme.portRadius * scale * 1.8f;
    for (int i = 0; i < count; ++i) {
        if (!portVisible(view, isInput, i))
            continue;
        const ImVec2 c = portPos(layout, isInput, i);
        const float dx = mouse.x - c.x;
        const float dy = mouse.y - c.y;
        if (dx * dx + dy * dy <= radius * radius)
            return i;
    }
    return -1;
}

void drawGrid(ImDrawList* draw, const Theme& theme, ImVec2 min, ImVec2 max, ImVec2 origin, float scale)
{
    draw->AddRectFilled(min, max, theme.canvasBg);
    float step = theme.gridSpacing * scale;
    while (step < 14.0f)  // thu nhỏ thì thưa lưới ra, tránh thành một mảng đặc
        step *= 2;
    // Đường lưới đầu tiên trong vùng nhìn thấy, tính theo gốc world.
    const float startX = origin.x + std::ceil((min.x - origin.x) / step) * step;
    const float startY = origin.y + std::ceil((min.y - origin.y) / step) * step;
    for (float x = startX; x < max.x; x += step)
        draw->AddLine(ImVec2(x, min.y), ImVec2(x, max.y), theme.gridLine);
    for (float y = startY; y < max.y; y += step)
        draw->AddLine(ImVec2(min.x, y), ImVec2(max.x, y), theme.gridLine);
}

void drawWire(ImDrawList* draw, const Theme& theme, const std::vector<WirePoint>& path, ImU32 color, float scale,
              bool glow = false)
{
    std::vector<ImVec2> points;
    for (const WirePoint p : path)
        points.emplace_back(p.x, p.y);
    const float thickness = theme.wireThickness * scale;
    if (glow)
        draw->AddPolyline(points.data(), static_cast<int>(points.size()), withAlpha(color, 60), thickness * 3.5f);
    draw->AddPolyline(points.data(), static_cast<int>(points.size()), color, glow ? thickness * 1.3f : thickness);
}

// Một chấm sáng tại vị trí t (0 = output, 1 = input) trên dây.
void drawFlowDot(ImDrawList* draw, const Theme& theme, const std::vector<WirePoint>& path, float t, ImU32 color,
                 float scale, bool faded)
{
    const WirePoint at = wirePointAt(path, t);
    draw->AddCircleFilled(ImVec2(at.x, at.y), 7.0f * scale, withAlpha(color, faded ? 15 : 70));
    draw->AddCircleFilled(ImVec2(at.x, at.y), 3.0f * scale, withAlpha(theme.titleText, faded ? 60 : 255));
}

// Hình dạng theo kiểu dữ liệu: Bytes = tròn, Text = vuông, Bool = thoi.
// Port đã nối thì tô đặc, chưa nối thì chỉ có viền.
void drawPort(ImDrawList* draw, const Theme& theme, ImVec2 c, ValueType type, bool connected, float scale)
{
    const float r = theme.portRadius * scale;
    const ImU32 color = theme.portColor(type);
    const ImU32 fill = connected ? color : theme.nodeBg;
    const float line = 2.0f * scale;

    if (type == ValueType::Bytes || type == ValueType::None) {
        draw->AddCircleFilled(c, r, fill);
        draw->AddCircle(c, r, color, 0, line);
    } else if (type == ValueType::Bool) {
        const float h = r * 1.2f;
        const ImVec2 points[] = {offset(c, 0, -h), offset(c, h, 0), offset(c, 0, h), offset(c, -h, 0)};
        draw->AddConvexPolyFilled(points, 4, fill);
        draw->AddPolyline(points, 4, color, line, ImDrawFlags_Closed);
    } else if (type == ValueType::Number) {
        const float h = r * 1.15f;
        const ImVec2 points[] = {offset(c, -h * 0.75f, -h), offset(c, h, 0), offset(c, -h * 0.75f, h)};
        draw->AddTriangleFilled(points[0], points[1], points[2], fill);
        draw->AddPolyline(points, 3, color, line, ImDrawFlags_Closed);
    } else {
        const float h = r * 0.9f;
        draw->AddRectFilled(offset(c, -h, -h), offset(c, h, h), fill, 2.0f * scale);
        draw->AddRect(offset(c, -h, -h), offset(c, h, h), color, 2.0f * scale, line);
    }
}

void drawButton(ImDrawList* draw, const Theme& theme, const Box& box, const std::string& label, bool enabled,
                float scale)
{
    const float size = theme.textSize * scale;
    const bool hovered = enabled && ImGui::IsWindowHovered() && box.contains(ImGui::GetMousePos());
    draw->AddRectFilled(box.min, box.max, theme.headerBg, theme.rounding * scale * 0.5f);
    draw->AddRect(box.min, box.max, hovered ? theme.borderSelected : theme.border, theme.rounding * scale * 0.5f,
                  scale);
    const std::string text = ellipsizeStart(label, size, box.max.x - box.min.x - theme.padding * scale * 2);
    const ImVec2 extent = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str());
    draw->AddText(ImGui::GetFont(), size,
                  ImVec2((box.min.x + box.max.x - extent.x) * 0.5f, (box.min.y + box.max.y - extent.y) * 0.5f),
                  enabled ? theme.titleText : theme.previewText, text.c_str());
}

// strength: 0..1
void drawPortGlow(ImDrawList* draw, const Theme& theme, ImVec2 c, ValueType type, float strength, float scale)
{
    const ImU32 color = theme.portColor(type);
    for (int i = 1; i <= 4; ++i)
        draw->AddCircleFilled(c, (theme.portRadius + static_cast<float>(i) * 3.0f) * scale,
                              withAlpha(color, static_cast<int>(strength * 50.0f)));
    draw->AddCircle(c, (theme.portRadius + 4.0f) * scale, withAlpha(color, static_cast<int>(strength * 255.0f)), 0,
                    1.5f * scale);
}

float distance(ImVec2 a, ImVec2 b)
{
    return std::hypot(a.x - b.x, a.y - b.y);
}

Box minimapBox(const Theme& theme, ImVec2 canvasMin, ImVec2 size, float scale)
{
    const float margin = 14.0f * scale;
    const ImVec2 max(canvasMin.x + size.x - margin, canvasMin.y + size.y - margin);
    return {offset(max, -theme.minimapWidth * scale, -theme.minimapHeight * scale), max};
}

// Thanh zoom phía trên minimap: thu nhỏ, phần trăm (click để về 100%), phóng to.
Box zoomBarBox(const Theme& theme, ImVec2 canvasMin, ImVec2 size, float scale)
{
    const Box map = minimapBox(theme, canvasMin, size, scale);
    const ImVec2 max(map.max.x, map.min.y - 8.0f * scale);
    return {offset(max, -112.0f * scale, -26.0f * scale), max};
}

// 0 = thu nhỏ, 1 = phần trăm, 2 = phóng to.
int zoomBarPart(const Box& box, ImVec2 mouse)
{
    const float x = (mouse.x - box.min.x) / (box.max.x - box.min.x);
    return x < 0.25f ? 0 : x < 0.75f ? 1 : 2;
}

void drawZoomBar(ImDrawList* draw, const Theme& theme, const Box& box, float zoom, float scale)
{
    const ImVec2 mouse = ImGui::GetMousePos();
    const int hovered = ImGui::IsWindowHovered() && box.contains(mouse) ? zoomBarPart(box, mouse) : -1;
    draw->AddRectFilled(box.min, box.max, withAlpha(theme.panelBg, 235), 6.0f * scale);
    draw->AddRect(box.min, box.max, theme.border, 6.0f * scale, scale);

    char percent[16];
    std::snprintf(percent, sizeof percent, "%.0f%%", zoom * 100.0f);
    const char* labels[] = {"-", percent, "+"};
    const float centers[] = {0.125f, 0.5f, 0.875f};
    for (int i = 0; i < 3; ++i) {
        const ImVec2 extent = ImGui::CalcTextSize(labels[i]);
        draw->AddText(ImVec2(box.min.x + (box.max.x - box.min.x) * centers[i] - extent.x * 0.5f,
                             (box.min.y + box.max.y - extent.y) * 0.5f),
                      hovered == i ? theme.borderSelected : theme.labelText, labels[i]);
    }
}

// Nút đóng/mở panel, dính vào mép trái hoặc phải canvas.
Box panelButtonBox(ImVec2 canvasMin, ImVec2 size, bool leftSide, float scale)
{
    const ImVec2 min(leftSide ? canvasMin.x : canvasMin.x + size.x - 20.0f * scale, canvasMin.y + 14.0f * scale);
    return {min, offset(min, 20.0f * scale, 44.0f * scale)};
}

void drawPanelButton(ImDrawList* draw, const Theme& theme, const Box& box, bool leftSide, bool open,
                     float scale)
{
    const bool hovered = ImGui::IsWindowHovered() && box.contains(ImGui::GetMousePos());
    const float rounding = theme.rounding * scale;
    const ImDrawFlags corners = leftSide ? ImDrawFlags_RoundCornersRight : ImDrawFlags_RoundCornersLeft;
    draw->AddRectFilled(box.min, box.max, hovered ? theme.headerBg : theme.panelBg, rounding, corners);
    draw->AddRect(box.min, box.max, hovered ? theme.borderSelected : theme.border, rounding, scale, corners);
    // Mũi tên chỉ hướng panel sẽ di chuyển khi bấm.
    const ImVec2 c((box.min.x + box.max.x) * 0.5f, (box.min.y + box.max.y) * 0.5f);
    const float dx = (open != leftSide ? 3.0f : -3.0f) * scale;
    const float dy = 5.0f * scale;
    const ImVec2 points[] = {offset(c, -dx, -dy), offset(c, dx, 0), offset(c, -dx, dy)};
    draw->AddPolyline(points, 3, theme.titleText, 2.0f * scale);
}

struct NodeState {
    ImU32 accent;
    NodeIcon icon;
    bool selected;
    bool editingText;
    const HexCursor* hex;  // nullptr nếu không ô nào của node đang được nhập
};

void drawBody(ImDrawList* draw, const Theme& theme, const Graph& graph, const NodeView& view, const NodeLayout& layout,
              const NodeState& state, float scale)
{
    const NodeId id = view.id;
    const Node& node = view.node;
    const float pad = theme.padding * scale;
    const float textSize = theme.textSize * scale;
    const float rounding = theme.rounding * scale * 0.5f;
    ImFont* font = ImGui::GetFont();
    const Box& body = layout.body;

    switch (node.body()) {
    case BodyKind::Preview: {
        const ImVec4 clip(body.min.x, body.min.y, body.max.x - pad, body.max.y);
        draw->AddRectFilled(body.min, body.max, theme.previewBg, rounding);
        const int shown = previewOutput(node);
        const ValueType type = node.outputs()[shown].type;
        if (isShort(type)) {
            const std::string text = shortText(type, node.outputValue(shown));
            const float width = font->CalcTextSizeA(textSize, FLT_MAX, 0.0f, text.c_str()).x;
            draw->AddText(font, textSize,
                          ImVec2((body.min.x + body.max.x - width) * 0.5f, (body.min.y + body.max.y - textSize) * 0.5f),
                          shortColor(theme, type, node.outputValue(shown)), text.c_str());
            break;
        }
        const std::string count = std::to_string(node.outputValue(shown).size()) + " bytes";
        draw->AddText(font, textSize, ImVec2(body.min.x, layout.countTop), theme.labelText, count.c_str());
        const std::string text = previewText(node.outputValue(shown), type);
        draw->AddText(font, textSize, offset(body.min, pad, (body.max.y - body.min.y - textSize) * 0.5f),
                      theme.previewText, text.c_str(), nullptr, 0.0f, &clip);
        break;
    }
    case BodyKind::Path: {
        const int input = pathInput(node);
        const bool linked = graph.linkTo(id, input) != nullptr;
        const std::string path = toUtf8(linked ? node.inputValue(input) : node.inputs()[input].local);
        drawButton(draw, theme, body, path.empty() ? "Choose file..." : path, !linked, scale);
        break;
    }
    case BodyKind::Hex: {
        const bool linked = graph.linkTo(id, 0) != nullptr;
        const Bytes& data = linked ? node.inputValue(0) : node.inputs()[0].local;
        const std::string count = std::to_string(data.size()) + " bytes";
        draw->AddText(font, textSize, ImVec2(body.min.x, layout.countTop), theme.labelText, count.c_str());
        drawHexRows(draw, theme, body.min, theme.hexCellWidth * scale, scale, data, 0, nodeHexRows, state.hex, !linked);
        break;
    }
    case BodyKind::Text: {
        draw->AddRectFilled(body.min, body.max, theme.previewBg, rounding);
        if (state.editingText)
            break;  // ô nhập thật được vẽ đè lên
        const bool linked = graph.linkTo(id, 0) != nullptr;
        // Chỉ vài dòng đầu được hiện, nên không cần đổi toàn bộ dữ liệu mỗi frame.
        const Bytes& data = linked ? node.inputValue(0) : node.inputs()[0].local;
        const auto shown = static_cast<std::ptrdiff_t>(std::min<std::size_t>(data.size(), 512));
        const std::string text = toUtf8(Bytes(data.begin(), data.begin() + shown));
        if (text.empty()) {
            draw->AddText(font, textSize, offset(body.min, pad, pad), theme.previewText,
                          linked ? "empty" : "Click to type");
            break;
        }
        float y = body.min.y + pad;
        for (const std::string& line : wrapLines(text, textSize, body.max.x - body.min.x - pad * 2, nodeTextLines)) {
            draw->AddText(font, textSize, ImVec2(body.min.x + pad, y), linked ? theme.previewText : theme.titleText,
                          line.c_str());
            y += textSize;
        }
        break;
    }
    case BodyKind::Group:
        drawButton(draw, theme, body, "Open", true, scale);
        break;
    case BodyKind::Chart:
        drawByteChart(draw, theme, body.min, body.max, node.byteCounts(), 64, state.accent, rounding);
        break;
    case BodyKind::Note:
    case BodyKind::None:
        break;
    }

    if (!view.action.empty())
        drawButton(draw, theme, layout.action, view.action, view.canAct, scale);

    if (!view.message.empty()) {
        if (view.failed)
            draw->AddRectFilled(layout.message.min, layout.message.max, theme.errorBg, rounding);
        draw->AddText(font, textSize, offset(layout.message.min, pad, pad * 0.5f),
                      view.failed ? theme.errorText : theme.previewText, view.message.c_str(), nullptr,
                      layout.frame.max.x - layout.frame.min.x - pad * 4);
    }
}

void drawNode(ImDrawList* draw, const Theme& theme, const Graph& graph, const NodeView& view, const NodeLayout& layout,
              const NodeState& state, float scale)
{
    const Node& node = view.node;
    const ImVec2 min = layout.frame.min;
    const ImVec2 max = layout.frame.max;
    const float pad = theme.padding * scale;
    const float rounding = theme.rounding * scale;
    const float headerHeight = theme.headerHeight * scale;
    const float textSize = theme.textSize * scale;
    const float titleSize = theme.titleSize * scale;
    const bool failed = view.failed;
    ImFont* font = ImGui::GetFont();

    for (int i = 3; i >= 1; --i) {
        const float grow = static_cast<float>(i) * 2.0f * scale;
        draw->AddRectFilled(offset(min, -grow, -grow + 3.0f * scale), offset(max, grow, grow + 3.0f * scale),
                            theme.shadow, rounding + grow);
    }

    // Khung và title
    draw->AddRectFilled(min, max, theme.nodeBg, rounding);
    draw->AddRectFilled(min, ImVec2(max.x, min.y + headerHeight), withAlpha(state.accent, 60), rounding,
                        ImDrawFlags_RoundCornersTop);
    draw->AddLine(ImVec2(min.x, min.y + headerHeight), ImVec2(max.x, min.y + headerHeight),
                  withAlpha(state.accent, 160), scale);
    const float badge = 18.0f * scale;
    drawBadge(draw, theme, offset(min, pad, (headerHeight - badge) * 0.5f), badge, state.accent, state.icon);

    const float badgeRadius = 8.0f * scale;
    const ImVec4 titleClip(min.x, min.y, max.x - pad - (failed ? badgeRadius * 2 + pad : 0), min.y + headerHeight);
    // Tên dài (ví dụ "RSA-2048 PKCS1 Encrypt") thì thu nhỏ chữ cho vừa, tới 65% là cùng.
    const std::string title = node.label();
    const float titleX = min.x + pad * 2 + badge;
    const float titleWidth = font->CalcTextSizeA(titleSize, FLT_MAX, 0.0f, title.c_str()).x;
    const float fit = titleSize * std::clamp((titleClip.z - titleX) / titleWidth, 0.65f, 1.0f);
    draw->AddText(font, fit, ImVec2(titleX, min.y + (headerHeight - fit) * 0.5f), theme.titleText, title.c_str(),
                  nullptr, 0.0f, &titleClip);
    if (failed) {
        const ImVec2 c(max.x - pad - badgeRadius, min.y + headerHeight * 0.5f);
        const ImVec2 mark = font->CalcTextSizeA(textSize, FLT_MAX, 0.0f, "!");
        draw->AddCircleFilled(c, badgeRadius, theme.error);
        draw->AddText(font, textSize, offset(c, -mark.x * 0.5f, -mark.y * 0.5f), theme.titleText, "!");
    }

    // Viền
    if (state.selected) {
        const float grow = 3.0f * scale;
        draw->AddRect(offset(min, -grow, -grow), offset(max, grow, grow), theme.glowSelected, rounding + grow, grow);
    }
    const ImU32 border = failed ? theme.error : state.selected ? theme.borderSelected : theme.border;
    const float thickness = (state.selected ? theme.selectedThickness : theme.borderThickness) * scale;
    draw->AddRect(min, max, border, rounding, thickness);

    drawBody(draw, theme, graph, view, layout, state, scale);

    // Port và tên port
    const auto rows = [](const auto& ports) {
        return std::count_if(ports.begin(), ports.end(), [](const auto& port) { return port.visible; });
    };
    for (const bool isInput : {true, false}) {
        const int count = portCount(view, isInput);
        const NodeId owner = isInput ? view.inputId : view.outputId;
        const auto otherRows = isInput ? rows(view.out.outputs()) : rows(view.in.inputs());
        int row = 0;
        for (int p = 0; p < count; ++p) {
            if (!portVisible(view, isInput, p))
                continue;
            const bool connected = std::any_of(graph.links().begin(), graph.links().end(), [&](const Link& l) {
                return isInput ? l.to == owner && l.toPort == p : l.from == owner && l.fromPort == p;
            });
            const ImVec2 c = portPos(layout, isInput, p);
            const float inset = theme.portRadius * scale + pad;
            // Tên người dùng đặt chỉ được dùng nửa bề ngang khi phía bên kia cũng có port ở hàng này.
            const float room = theme.nodeWidth * scale * (row++ < otherRows ? 0.5f : 1.0f) - inset - pad * 0.5f;
            const std::string name = ellipsizeEnd(
                isInput ? view.in.inputs()[p].shownName() : view.out.outputs()[p].shownName(), textSize, room);
            const float width = font->CalcTextSizeA(textSize, FLT_MAX, 0.0f, name.c_str()).x;
            draw->AddText(font, textSize, offset(c, isInput ? inset : -inset - width, -textSize * 0.5f),
                          theme.labelText, name.c_str());
            drawPort(draw, theme, c, portType(view, isInput, p), connected, scale);
        }
    }

    // Node ở nhánh không được chọn thì mờ đi.
    if (view.inactive)
        draw->AddRectFilled(min, max, withAlpha(theme.canvasBg, 150), rounding);
}

}  // namespace

void Editor::drawCanvas()
{
    // Lấy theo cửa sổ chứ không theo cursor: vị trí cuộn của ImGui không được ảnh hưởng tới canvas.
    const ImVec2 canvasMin = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    canvasSize_ = size;
    // Ghi chú luôn nằm dưới các node khác.
    std::stable_partition(placed_.begin(), placed_.end(), [this](const Placed& p) { return isNote(p.id); });
    const bool empty = std::none_of(placed_.begin(), placed_.end(), [this](const Placed& p) { return shown(p); });
    const bool wasPanning = panning_;
    if (panning_) {
        const ImVec2 moved = ImGui::GetIO().MouseDelta;
        pan_ = offset(pan_, moved.x / worldScale(), moved.y / worldScale());
        panning_ = ImGui::IsMouseDown(ImGuiMouseButton_Left);
    }
    const ImVec2 mousePos = ImGui::GetMousePos();
    const bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    const Box minimap = minimapBox(theme_, canvasMin, size, scale_);
    const bool overMinimap = !empty && minimap.contains(mousePos);
    const float wheel = ImGui::GetIO().MouseWheel;
    if (wheel != 0 && hovered && !overMinimap)
        setZoom(zoom_ * std::pow(1.1f, wheel), offset(mousePos, -canvasMin.x, -canvasMin.y));
    const ImVec2 origin = offset(canvasMin, pan_.x * worldScale(), pan_.y * worldScale());
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const auto toScreen = [&](ImVec2 world) { return offset(origin, world.x * worldScale(), world.y * worldScale()); };

    // Nhận node kéo thả từ thư viện.
    ImGui::SetCursorScreenPos(canvasMin);
    ImGui::Dummy(size);
    if (ImGui::BeginDragDropTarget()) {
        const ImVec2 mouse = ImGui::GetMousePos();
        const ImVec2 pos((mouse.x - origin.x) / worldScale() - theme_.nodeWidth * 0.5f,
                         (mouse.y - origin.y) / worldScale() - theme_.headerHeight * 0.5f);
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("XB_NODE_TYPE"))
            addNode(*static_cast<const int*>(payload->Data), pos);
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("XB_GROUP"))
            insertGroup(savedGroups_[static_cast<std::size_t>(*static_cast<const int*>(payload->Data))].file, pos);
        ImGui::EndDragDropTarget();
    }

    const ImVec2 pointer = hovered ? mousePos : offset(canvasMin, size.x * 0.5f, size.y * 0.5f);
    pointer_ = ImVec2((pointer.x - origin.x) / worldScale(), (pointer.y - origin.y) / worldScale());

    const Box panelButton = panelButtonBox(canvasMin, size, false, scale_);
    const Box libraryButton = panelButtonBox(canvasMin, size, true, scale_);
    const Box zoomBar = zoomBarBox(theme_, canvasMin, size, scale_);
    const bool clicked = hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    const bool overPanelButton = !selection_.empty() && panelButton.contains(mousePos);
    const bool overZoomBar = zoomBar.contains(mousePos);
    const bool overLibraryButton = libraryButton.contains(mousePos);
    const bool overPath = overGroupPath(canvasMin, mousePos);
    const bool panReady = hovered && !ImGui::GetIO().WantTextInput && ImGui::IsKeyDown(ImGuiKey_Space);

    if (panReady || wasPanning)
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    if (clicked) {
        if (panReady)
            panning_ = true;
        else if (overPanelButton)
            propertiesCollapsed_ = !propertiesCollapsed_;
        else if (overLibraryButton)
            toggleLibrary();
        else if (overZoomBar) {
            const int part = zoomBarPart(zoomBar, mousePos);
            setZoom(part == 0 ? zoom_ / 1.2f : part == 2 ? zoom_ * 1.2f : 1.0f, ImVec2(size.x * 0.5f, size.y * 0.5f));
        }
        else if (!overMinimap && !overPath)  // minimap và đường dẫn nhóm tự xử lý click của chúng
            handleCanvasClick(origin);
    }

    // Click phải được xử lý ở frame sau: bỏ focus trước để ô đang nhập trong panel kịp ghi giá trị.
    if (contextClick_) {
        contextClick_ = false;
        handleContextClick(origin);
    } else if (hovered && !overPanelButton && !overLibraryButton && !overMinimap && !overZoomBar && !overPath
               && ImGui::IsMouseClicked(ImGuiMouseButton_Right)
               && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        ImGui::SetWindowFocus();
        contextClick_ = true;
    }

    if (dragNode_ != 0) {
        moveSelected(origin);
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            // Click mà không kéo vào một node trong nhóm: chỉ còn chọn node đó.
            const ImVec2 moved = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left);
            if (moved.x == 0 && moved.y == 0)
                selection_ = {dragNode_};
            dragNode_ = 0;
        }
    }
    if (resizeNote_ != 0)
        resizeNote(origin);
    if (wireDrag_ && !ImGui::IsMouseDown(ImGuiMouseButton_Left))
        finishWireDrag(origin);

    drawGrid(draw, theme_, canvasMin, offset(canvasMin, size.x, size.y), origin, worldScale());
    if (empty)
        draw->AddText(offset(canvasMin, 36.0f * scale_, 28.0f * scale_), theme_.previewText,
                      "Drag a node from the left panel, or right-click here");

    std::map<NodeId, NodeView> views;
    std::map<NodeId, NodeLayout> layouts;
    for (const Placed& p : placed_) {
        if (!shown(p))
            continue;
        views.emplace(p.id, viewOf(p));
        layouts.emplace(p.id, layoutNode(views.at(p.id), theme_, toScreen(p.pos), worldScale()));
    }

    // Vùng khoanh chọn: mọi node chạm vào vùng đều được chọn.
    Box marquee{};
    if (marquee_) {
        const ImVec2 start = toScreen(*marquee_);
        const ImVec2 mouse = ImGui::GetMousePos();
        marquee = {ImVec2(std::min(start.x, mouse.x), std::min(start.y, mouse.y)),
                   ImVec2(std::max(start.x, mouse.x), std::max(start.y, mouse.y))};
        selection_.clear();
        for (const auto& [id, layout] : layouts) {
            // Khoanh các node bên trong một ghi chú lớn thì không chọn cả ghi chú.
            const bool whole = marquee.contains(layout.frame.min) && marquee.contains(layout.frame.max);
            if (isNote(id) && !whole)
                continue;
            if (layout.frame.min.x < marquee.max.x && layout.frame.max.x > marquee.min.x
                && layout.frame.min.y < marquee.max.y && layout.frame.max.y > marquee.min.y)
                selection_.insert(id);
        }
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
            marquee_.reset();
    }

    std::map<std::pair<NodeId, int>, WireEnds> ends;
    for (const Link& link : graph_.links()) {
        const auto box = layouts.find(boxOf(graph_, placed_, link.from, false));
        if (box == layouts.end())  // ở nhóm khác
            continue;
        const NodeLayout& source = box->second;
        const NodeLayout& dest = layouts.at(boxOf(graph_, placed_, link.to, true));
        const ImVec2 from = portPos(source, false, link.fromPort);
        const ImVec2 to = portPos(dest, true, link.toPort);
        const float lane = static_cast<float>(link.toPort) + static_cast<float>(link.fromPort) * 0.5f;
        ends[{link.to, link.toPort}] = {{from.x, from.y},       {to.x, to.y},         source.frame.min.y,
                                        source.frame.max.y,     dest.frame.min.y,     dest.frame.max.y,
                                        lane};
    }
    for (const Placed& p : placed_) {
        if (!shown(p) || !isNote(p.id))
            continue;
        const NodeLayout& layout = layouts.at(p.id);
        drawNote(draw, theme_, views.at(p.id).node, layout, selection_.contains(p.id), worldScale());
        if (resizeNote_ == p.id || (hovered && dragNode_ == 0 && layout.action.contains(mousePos)))
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNWSE);
    }
    drawLinks(ends);

    // Phần ngoài màn hình không cần vẽ; lề chừa cho bóng và port.
    const Box screen{canvasMin, offset(canvasMin, size.x, size.y)};
    const std::optional<PortRef> target = wireDrag_ ? wireTarget(origin) : std::nullopt;
    for (const Placed& p : placed_) {
        if (!shown(p) || isNote(p.id))
            continue;
        const NodeView& view = views.at(p.id);
        const Node& node = view.node;
        const NodeLayout& layout = layouts.at(p.id);
        if (!screen.touches(layout.frame, 16.0f * worldScale()) && textEdit_ != p.id)
            continue;
        const NodeState state{
            theme_.accent(p.type),
            types_[p.type].icon,
            selection_.contains(p.id),
            textEdit_ == p.id,
            hex_.node == p.id && graph_.linkTo(p.id, hex_.input) == nullptr ? &hex_.cursor : nullptr,
        };
        drawNode(draw, theme_, graph_, view, layout, state, worldScale());

        // Port nhận được dây đang kéo sáng dần khi chuột lại gần, sáng nhất khi dây đã hút vào.
        if (wireDrag_) {
            const bool isInput = !wireDrag_->fromInput;
            const NodeId owner = isInput ? view.inputId : view.outputId;
            for (int i = 0; i < portCount(view, isInput); ++i) {
                const ImVec2 c = portPos(layout, isInput, i);
                const float near = 1.0f - distance(c, mousePos) / (theme_.glowRadius * std::max(scale_, worldScale()));
                if (near <= 0.0f || !acceptsWire(owner, i))
                    continue;
                const bool snapped = target && target->node == owner && target->port == i;
                drawPortGlow(draw, theme_, c, portType(view, isInput, i),
                             snapped ? 1.0f : near * 0.7f, worldScale());
            }
        }

        if (textEdit_ != p.id)
            continue;
        if (graph_.linkTo(p.id, 0) != nullptr) {
            textEdit_ = 0;
            continue;
        }
        std::string text = toString(node.inputs()[0].local);
        ImGui::SetCursorScreenPos(layout.body.min);
        ImGui::PushID(p.id);
        ImGui::PushFont(nullptr, theme_.textSize * zoom_);
        const ImVec2 framePadding = ImGui::GetStyle().FramePadding;
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(framePadding.x * zoom_, framePadding.y * zoom_));
        if (textFocus_) {
            ImGui::SetKeyboardFocusHere();
            textFocus_ = false;
        }
        const ImVec2 box(layout.body.max.x - layout.body.min.x, layout.body.max.y - layout.body.min.y);
        if (ImGui::InputTextMultiline("##inline", &text, box, ImGuiInputTextFlags_WordWrap))
            graph_.find(p.id)->setLocal(0, toBytes(text));
        if (ImGui::IsItemDeactivated())
            textEdit_ = 0;
        ImGui::PopStyleVar();
        ImGui::PopFont();
        ImGui::PopID();
    }

    if (marquee_) {
        draw->AddRectFilled(marquee.min, marquee.max, withAlpha(theme_.borderSelected, 30));
        draw->AddRect(marquee.min, marquee.max, theme_.borderSelected, 0.0f, scale_);
    }

    // Dây đang kéo, vẽ trên cùng.
    if (wireDrag_) {
        const Node& node = *graph_.find(wireDrag_->node);
        const bool fromInput = wireDrag_->fromInput;
        const NodeLayout& holder = layouts.at(boxOf(graph_, placed_, wireDrag_->node, fromInput));
        const NodeLayout* taker = target ? &layouts.at(boxOf(graph_, placed_, target->node, !fromInput)) : nullptr;
        const ImVec2 anchor = portPos(holder, fromInput, wireDrag_->port);
        const ImVec2 end =
            taker != nullptr ? portPos(*taker, !fromInput, target->port) : mousePos;
        const ValueType type =
            fromInput ? node.inputs()[wireDrag_->port].type : node.outputs()[wireDrag_->port].type;
        // Đầu chưa gắn vào node nào thì coi như một node cao bằng 0.
        const Box held = holder.frame;
        const Box other = taker != nullptr ? taker->frame : Box{end, end};
        const Box& source = fromInput ? other : held;
        const Box& dest = fromInput ? held : other;
        const ImVec2 from = fromInput ? end : anchor;
        const ImVec2 to = fromInput ? anchor : end;
        const WireEnds wire{{from.x, from.y}, {to.x, to.y}, source.min.y, source.max.y, dest.min.y, dest.max.y};
        drawWire(draw, theme_, wirePath(settings_.wire, wire, worldScale()), theme_.portColor(type), worldScale());
    }

    if (!empty)
    {
        std::map<NodeId, ImVec2> sizes;
        for (const auto& [id, layout] : layouts)
            sizes[id] = ImVec2((layout.frame.max.x - layout.frame.min.x) / worldScale(),
                               (layout.frame.max.y - layout.frame.min.y) / worldScale());
        drawMinimap(canvasMin, size, sizes);
    }
    if (!selection_.empty())
        drawPanelButton(draw, theme_, panelButton, false, !propertiesCollapsed_, scale_);
    drawPanelButton(draw, theme_, libraryButton, true, !libraryCollapsed_, scale_);
    drawZoomBar(draw, theme_, zoomBar, zoom_, scale_);

    drawGroupPath(canvasMin);
    drawNotice(canvasMin, size);

    // Các menu ở sau cùng, vì có thể thêm, xóa hoặc thay toàn bộ node.
    drawContextMenu();
    drawAddMenu();
}

// ends: hai đầu dây trên màn hình, theo node và port nhận.
void Editor::drawLinks(const std::map<std::pair<NodeId, int>, WireEnds>& ends)
{
    constexpr double pulseTime = 0.9;  // giây để một chấm đi hết dây khi dữ liệu đổi
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const double now = ImGui::GetTime();
    std::map<std::pair<NodeId, int>, Flow> flows;
    const Box screen{ImGui::GetWindowPos(), offset(ImGui::GetWindowPos(), canvasSize_.x, canvasSize_.y)};
    animating_ = false;

    // Đang chọn node thì dây của node sáng lên và nằm trên, các dây khác mờ đi.
    const auto focused = [this](const Link& l) { return !selection_.empty() && touches(l, selection_); };
    std::vector<Link> links = graph_.links();
    std::erase_if(links, [&](const Link& l) { return !ends.contains({l.to, l.toPort}); });
    std::stable_partition(links.begin(), links.end(), [&](const Link& l) { return !focused(l); });

    // Chỉ chọn ghi chú thì không làm mờ dây.
    const bool focusing = std::any_of(selection_.begin(), selection_.end(), [this](NodeId id) { return !isNote(id); });

    for (const Link& link : links) {
        const bool glow = focused(link);
        const bool faded = focusing && !glow;
        const std::pair key(link.to, link.toPort);
        const Node& source = *graph_.find(link.from);
        const ImU32 color = theme_.portColor(source.outputs()[link.fromPort].type);
        const bool blocked = source.outputState(link.fromPort) != OutputState::Ready;
        const int alpha = blocked ? (glow ? 130 : faded ? 30 : 70) : faded ? 60 : 255;
        Flow flow{link.from, link.fromPort, source.revision(), now};
        const auto old = flows_.find(key);
        if (old != flows_.end() && old->second.from == flow.from && old->second.fromPort == flow.fromPort
            && old->second.revision == flow.revision)
            flow.start = old->second.start;
        flows.emplace(key, flow);

        const std::vector<WirePoint> path = wirePath(settings_.wire, ends.at(key), worldScale());
        Box around{ImVec2(path[0].x, path[0].y), ImVec2(path[0].x, path[0].y)};
        for (const WirePoint point : path)
            around = {ImVec2(std::min(around.min.x, point.x), std::min(around.min.y, point.y)),
                      ImVec2(std::max(around.max.x, point.x), std::max(around.max.y, point.y))};
        if (!screen.touches(around, 10.0f * worldScale()))
            continue;
        drawWire(draw, theme_, path, withAlpha(color, alpha), worldScale(), glow && !blocked);

        if (blocked || source.outputValue(link.fromPort).empty())
            continue;
        animating_ = animating_ || settings_.flow == FlowMode::Always
                     || (settings_.flow == FlowMode::OnChange && now - flow.start < pulseTime * 1.3);
        if (settings_.flow == FlowMode::OnChange) {
            for (int i = 0; i < 3; ++i) {
                const auto t = static_cast<float>((now - flow.start) / pulseTime - i * 0.12);
                if (t > 0.0f && t < 1.0f)
                    drawFlowDot(draw, theme_, path, t, color, worldScale(), faded);
            }
        } else if (settings_.flow == FlowMode::Always) {
            const int count = std::max(static_cast<int>(wireLength(path) / (90.0f * worldScale())), 1);
            const auto phase = static_cast<float>(std::fmod(now, 1.0));
            for (int i = 0; i < count; ++i)
                drawFlowDot(draw, theme_, path, (static_cast<float>(i) + phase) / static_cast<float>(count), color,
                            worldScale(), faded);
        }
    }
    flows_ = std::move(flows);
}

void Editor::drawNotice(ImVec2 canvasMin, ImVec2 size)
{
    if (ImGui::GetTime() >= noticeUntil_)
        return;
    const float pad = 10.0f * scale_;
    const float wrap = std::min(size.x * 0.6f, 520.0f * scale_);
    const ImVec2 extent = ImGui::CalcTextSize(notice_.c_str(), nullptr, false, wrap);
    const ImVec2 min(canvasMin.x + (size.x - extent.x) * 0.5f - pad, canvasMin.y + 14.0f * scale_);
    const ImVec2 max = offset(min, extent.x + pad * 2, extent.y + pad * 2);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(min, max, theme_.nodeBg, theme_.rounding * scale_);
    draw->AddRect(min, max, noticeFailed_ ? theme_.error : theme_.borderSelected, theme_.rounding * scale_, scale_);
    draw->AddText(ImGui::GetFont(), ImGui::GetFontSize(), offset(min, pad, pad),
                  noticeFailed_ ? theme_.errorText : theme_.titleText, notice_.c_str(), nullptr, wrap);
}

// sizes: kích thước world của các node đang hiện.
void Editor::drawMinimap(ImVec2 canvasMin, ImVec2 size, const std::map<NodeId, ImVec2>& sizes)
{
    const Box box = minimapBox(theme_, canvasMin, size, scale_);
    const ImVec2 view(size.x / worldScale(), size.y / worldScale());

    // Vùng world cần thể hiện: mọi node và phần canvas đang nhìn thấy.
    ImVec4 world(-pan_.x, -pan_.y, view.x - pan_.x, view.y - pan_.y);
    for (const Placed& p : placed_) {
        if (!shown(p))
            continue;
        const ImVec2 extent = sizes.at(p.id);
        world = ImVec4(std::min(world.x, p.pos.x), std::min(world.y, p.pos.y),
                       std::max(world.z, p.pos.x + extent.x), std::max(world.w, p.pos.y + extent.y));
    }

    const bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    const ImVec2 mouse = ImGui::GetMousePos();
    if (hovered && box.contains(mouse) && !panning_ && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        minimapDrag_ = world;
    if (minimapDrag_)
        world = *minimapDrag_;

    const float pad = 6.0f * scale_;
    const float ratio = std::min((box.max.x - box.min.x - pad * 2) / (world.z - world.x),
                                 (box.max.y - box.min.y - pad * 2) / (world.w - world.y));
    const ImVec2 base((box.min.x + box.max.x - (world.x + world.z) * ratio) * 0.5f,
                      (box.min.y + box.max.y - (world.y + world.w) * ratio) * 0.5f);
    const auto toMap = [&](float x, float y) { return offset(base, x * ratio, y * ratio); };

    if (minimapDrag_) {
        // Đưa điểm dưới chuột vào giữa canvas.
        pan_ = ImVec2(view.x * 0.5f - (mouse.x - base.x) / ratio, view.y * 0.5f - (mouse.y - base.y) / ratio);
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
            minimapDrag_.reset();
    }

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float rounding = theme_.rounding * scale_;
    draw->AddRectFilled(box.min, box.max, withAlpha(theme_.panelBg, 235), rounding);
    draw->PushClipRect(box.min, box.max, true);
    for (const Placed& p : placed_) {
        if (!shown(p))
            continue;
        const ImVec2 extent = sizes.at(p.id);
        draw->AddRectFilled(toMap(p.pos.x, p.pos.y), toMap(p.pos.x + extent.x, p.pos.y + extent.y),
                            isNote(p.id) ? withAlpha(noteColor(theme_, *graph_.find(p.id)), 60)
                                         : withAlpha(theme_.accent(p.type), selection_.contains(p.id) ? 255 : 150),
                            2.0f * scale_);
    }
    const ImVec2 viewMin = toMap(-pan_.x, -pan_.y);
    const ImVec2 viewMax = toMap(view.x - pan_.x, view.y - pan_.y);
    draw->AddRectFilled(viewMin, viewMax, withAlpha(theme_.titleText, 14));
    draw->AddRect(viewMin, viewMax, theme_.labelText, 2.0f * scale_, scale_);
    draw->PopClipRect();
    draw->AddRect(box.min, box.max, theme_.border, rounding, scale_);
}

// Click phải vào node: chọn node đó (trừ khi nó đã nằm trong nhóm đang chọn) rồi mở menu.
// Click phải vào nền: mở menu thêm node.
void Editor::handleContextClick(ImVec2 origin)
{
    const ImVec2 mouse = ImGui::GetMousePos();
    for (auto it = placed_.rbegin(); it != placed_.rend(); ++it) {
        const ImVec2 min = offset(origin, it->pos.x * worldScale(), it->pos.y * worldScale());
        if (!shown(*it) || !grabbable(*graph_.find(it->id), layoutNode(viewOf(*it), theme_, min, worldScale()), mouse))
            continue;
        if (!selection_.contains(it->id))
            selection_ = {it->id};
        ImGui::OpenPopup("node_menu");
        return;
    }
    addPos_ = ImVec2((mouse.x - origin.x) / worldScale(), (mouse.y - origin.y) / worldScale());
    ImGui::OpenPopup("add_menu");
}

// Một node trong menu thêm node; chọn thì thêm vào canvas.
bool Editor::addMenuItem(int type, const char* shortcut)
{
    const float size = ImGui::GetTextLineHeight() + 4.0f * scale_;
    drawBadge(ImGui::GetWindowDrawList(), theme_, offset(ImGui::GetCursorScreenPos(), 0, -2.0f * scale_), size,
              theme_.accent(type), types_[type].icon);
    ImGui::Dummy(ImVec2(size, ImGui::GetTextLineHeight()));
    ImGui::SameLine();
    const bool chosen = ImGui::MenuItem(types_[type].name.c_str(), shortcut);
    if (chosen)
        addNode(type, addPos_);
    return chosen;
}

void Editor::drawAddMenu()
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * scale_, 8.0f * scale_));
    if (ImGui::BeginPopup("add_menu")) {
        if (ImGui::IsWindowAppearing()) {
            addSearch_.clear();
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::SetNextItemWidth(220.0f * scale_);
        ImGui::InputTextWithHint("##add_search", "Search nodes", &addSearch_);
        const bool enter = ImGui::IsItemDeactivated()
                           && (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter));
        if (ImGui::IsKeyPressed(ImGuiKey_Escape))
            ImGui::CloseCurrentPopup();

        if (addSearch_.empty()) {
            for (const std::string group : nodeGroups) {
                if (!ImGui::BeginMenu(group.c_str()))
                    continue;
                for (int i = 0; i < static_cast<int>(types_.size()); ++i)
                    if (types_[i].group == group)
                        addMenuItem(i, nullptr);
                ImGui::EndMenu();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Undo", "Ctrl+Z", false, history_.canUndo()))
                undo();
            if (ImGui::MenuItem("Redo", "Ctrl+Shift+Z", false, history_.canRedo()))
                redo();
        } else {
            // Đang tìm: danh sách phẳng, Enter thêm kết quả đầu tiên.
            int first = -1;
            bool chosen = false;
            for (int i = 0; i < static_cast<int>(types_.size()); ++i) {
                if (types_[i].group.empty() || !containsIgnoreCase(types_[i].name, addSearch_))
                    continue;
                chosen |= addMenuItem(i, first < 0 ? "Enter" : nullptr);
                if (first < 0)
                    first = i;
            }
            if (first < 0)
                ImGui::TextDisabled("No matching nodes");
            else if (enter && !chosen) {
                addNode(first, addPos_);
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

void Editor::drawContextMenu()
{
    // Canvas có padding bằng 0, menu thì không.
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f * scale_, 8.0f * scale_));
    if (ImGui::BeginPopup("node_menu")) {
        const bool linked = std::any_of(graph_.links().begin(), graph_.links().end(), [this](const Link& l) {
            return touches(l, selection_);
        });
        const bool shell = std::any_of(selection_.begin(), selection_.end(), [this](NodeId id) {
            return graph_.find(id)->groupRole() == GroupRole::Shell;
        });
        const bool removable = canGroup();  // node Inputs và Outputs luôn đi cùng nhóm của nó
        if (shell && selection_.size() == 1) {
            if (ImGui::MenuItem("Open group"))
                openGroup_ = *selection_.begin();
            if (ImGui::MenuItem("Save to library"))
                saveSelectedGroup();
        }
        if (ImGui::MenuItem("Group", "Ctrl+G", false, removable))
            groupSelected();
        if (ImGui::MenuItem("Ungroup", "Ctrl+Shift+G", false, shell))
            ungroupSelected();
        ImGui::Separator();
        if (ImGui::MenuItem("Duplicate", nullptr, false, removable))
            duplicateSelected();
        if (ImGui::MenuItem("Disconnect all", nullptr, false, linked))
            disconnectSelected();
        ImGui::Separator();
        if (ImGui::MenuItem("Delete", "Del", false, removable))
            removeSelected();
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

// Di chuyển cả nhóm đang chọn, giữ nguyên khoảng cách giữa các node.
void Editor::moveSelected(ImVec2 origin)
{
    const ImVec2 mouse = ImGui::GetMousePos();
    ImVec2 delta;
    for (const Placed& p : placed_)
        if (p.id == dragNode_)
            delta = ImVec2((mouse.x - origin.x) / worldScale() - grab_.x - p.pos.x,
                           (mouse.y - origin.y) / worldScale() - grab_.y - p.pos.y);
    for (Placed& p : placed_)
        if (selection_.contains(p.id) || carried_.contains(p.id))
            p.pos = offset(p.pos, delta.x, delta.y);
}

// Kéo các node đang chọn, cầm ở id. Ghi chú kéo theo những gì nằm gọn trong nó.
void Editor::startDrag(NodeId id)
{
    dragNode_ = id;
    carried_.clear();
    const auto frameOf = [this](const Placed& p) { return layoutNode(viewOf(p), theme_, p.pos, 1.0f).frame; };
    for (const Placed& note : placed_) {
        if (!selection_.contains(note.id) || !isNote(note.id))
            continue;
        const Box area = frameOf(note);
        for (const Placed& p : placed_)
            if (shown(p) && area.contains(p.pos) && area.contains(frameOf(p).max))
                carried_.insert(p.id);
    }
}

void Editor::resizeNote(ImVec2 origin)
{
    Node* note = graph_.find(resizeNote_);
    if (note != nullptr) {
        const ImVec2 mouse = ImGui::GetMousePos();
        const ImVec2 pos = placedOf(resizeNote_).pos;
        const float size[] = {(mouse.x - origin.x) / worldScale() + grab_.x - pos.x,
                              (mouse.y - origin.y) / worldScale() + grab_.y - pos.y};
        for (int i = 0; i < 2; ++i)
            note->setNumber(i, std::clamp<std::int64_t>(std::lround(size[i]), i == 0 ? 100 : 40, 20000));
    }
    if (note == nullptr || !ImGui::IsMouseDown(ImGuiMouseButton_Left))
        resizeNote_ = 0;
}

// Click được xét từ node trên cùng xuống: port, rồi phần thân, rồi khung.
void Editor::handleCanvasClick(ImVec2 origin)
{
    const ImVec2 mouse = ImGui::GetMousePos();
    for (int i = static_cast<int>(placed_.size()) - 1; i >= 0; --i) {
        const Placed placed = placed_[i];
        if (!shown(placed))
            continue;
        const NodeId id = placed.id;
        const NodeView view = viewOf(placed);
        const Node& node = view.node;
        const ImVec2 min = offset(origin, placed.pos.x * worldScale(), placed.pos.y * worldScale());
        const NodeLayout layout = layoutNode(view, theme_, min, worldScale());
        const int input = portAt(view, layout, theme_, worldScale(), true, mouse);
        const int output = portAt(view, layout, theme_, worldScale(), false, mouse);
        if (input < 0 && output < 0 && !grabbable(node, layout, mouse))
            continue;

        const bool inGroup = selection_.contains(id);
        const std::set<NodeId> group = std::exchange(selection_, {id});
        textEdit_ = 0;
        dialogMessage_.clear();
        std::rotate(placed_.begin() + i, placed_.begin() + i + 1, placed_.end());  // đưa lên trên cùng

        if (input >= 0) {
            // Kéo từ input đã nối = rút dây ra, đầu còn lại vẫn dính ở output.
            if (const Link* link = graph_.linkTo(view.inputId, input)) {
                wireDrag_ = WireDrag{link->from, link->fromPort, false};
                graph_.disconnect(view.inputId, input);
            } else {
                wireDrag_ = WireDrag{view.inputId, input, true};
            }
        } else if (output >= 0) {
            wireDrag_ = WireDrag{view.outputId, output, false};
        } else if (!view.action.empty() && layout.action.contains(mouse)) {
            if (view.canAct)
                runAction(id);
        } else if (node.body() == BodyKind::Group
                   && (layout.body.contains(mouse) || ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))) {
            openGroup_ = id;
        } else if (node.body() == BodyKind::Note && layout.action.contains(mouse)) {
            resizeNote_ = id;
            grab_ = ImVec2((layout.frame.max.x - mouse.x) / worldScale(), (layout.frame.max.y - mouse.y) / worldScale());
        } else if (node.body() == BodyKind::Path && layout.body.contains(mouse)
                   && graph_.linkTo(id, pathInput(node)) == nullptr) {
            openDialog(id, pathInput(node));
        } else if (node.body() == BodyKind::Text && layout.body.contains(mouse) && graph_.linkTo(id, 0) == nullptr) {
            textEdit_ = id;
            textFocus_ = true;
        } else if (const auto cell = node.body() == BodyKind::Hex && graph_.linkTo(id, 0) == nullptr
                                         ? hexCellAt(theme_, mouse, layout.body.min,
                                                     theme_.hexCellWidth * worldScale(), worldScale(), 0, nodeHexRows)
                                         : std::nullopt) {
            hex_ = {id, 0, {std::min(*cell, node.inputs()[0].local.size()), -1}, true};
        } else {
            if (inGroup)
                selection_ = group;  // kéo một node trong nhóm là kéo cả nhóm
            startDrag(id);
            grab_ = ImVec2((mouse.x - min.x) / worldScale(), (mouse.y - min.y) / worldScale());
        }
        return;
    }
    selection_.clear();
    textEdit_ = 0;
    marquee_ = ImVec2((mouse.x - origin.x) / worldScale(), (mouse.y - origin.y) / worldScale());
}

// Port này có nhận được đầu còn lại của dây đang kéo không.
bool Editor::acceptsWire(NodeId node, int port) const
{
    // Mặt ngoài của nhóm: port chưa nối vào đâu ở bên trong thì chưa có kiểu, chưa nhận dây.
    const Node& taker = *graph_.nodes().at(node);
    if (wireDrag_->fromInput ? taker.groupRole() == GroupRole::Outputs && taker.outputs()[port].type == ValueType::None
                             : taker.groupRole() == GroupRole::Inputs && taker.inputs()[port].type == ValueType::None)
        return false;
    return wireDrag_->fromInput ? graph_.canConnect(node, port, wireDrag_->node, wireDrag_->port)
                                : graph_.canConnect(wireDrag_->node, wireDrag_->port, node, port);
}

// Port hợp lệ gần chuột nhất trong khoảng hút, không tính port bị node khác che.
std::optional<Editor::PortRef> Editor::wireTarget(ImVec2 origin) const
{
    const ImVec2 mouse = ImGui::GetMousePos();
    const bool isInput = !wireDrag_->fromInput;
    // Khi thu nhỏ vẫn giữ khoảng hút như cũ trên màn hình để dễ nối.
    float best = theme_.snapRadius * std::max(scale_, worldScale());
    std::optional<PortRef> target;
    for (auto it = placed_.rbegin(); it != placed_.rend(); ++it) {
        if (!shown(*it))
            continue;
        const NodeView view = viewOf(*it);
        const NodeId owner = isInput ? view.inputId : view.outputId;
        const NodeLayout layout =
            layoutNode(view, theme_, offset(origin, it->pos.x * worldScale(), it->pos.y * worldScale()), worldScale());
        for (int i = 0; i < portCount(view, isInput); ++i) {
            const float d = distance(portPos(layout, isInput, i), mouse);
            if (d < best && acceptsWire(owner, i)) {
                best = d;
                target = PortRef{owner, i};
            }
        }
        if (layout.frame.contains(mouse))
            break;
    }
    return target;
}

void Editor::finishWireDrag(ImVec2 origin)
{
    if (const auto target = wireTarget(origin)) {
        if (wireDrag_->fromInput)
            graph_.connect(target->node, target->port, wireDrag_->node, wireDrag_->port);
        else
            graph_.connect(wireDrag_->node, wireDrag_->port, target->node, target->port);
    }
    wireDrag_.reset();
}

// Đưa mọi node của nhóm đang mở vào tầm nhìn.
void Editor::fitView()
{
    ImVec4 world(FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX);
    for (const Placed& p : placed_) {
        if (!shown(p))
            continue;
        const ImVec2 extent = layoutNode(viewOf(p), theme_, ImVec2(0, 0), 1.0f).frame.max;
        world = ImVec4(std::min(world.x, p.pos.x), std::min(world.y, p.pos.y), std::max(world.z, p.pos.x + extent.x),
                       std::max(world.w, p.pos.y + extent.y));
    }
    if (world.x > world.z)
        return;
    constexpr float margin = 60.0f;
    const ImVec2 room(canvasSize_.x / scale_, canvasSize_.y / scale_);
    zoom_ = std::clamp(std::min(room.x / (world.z - world.x + margin * 2), room.y / (world.w - world.y + margin * 2)),
                       minZoom, 1.0f);
    pan_ = ImVec2((room.x / zoom_ - world.x - world.z) * 0.5f, (room.y / zoom_ - world.y - world.w) * 0.5f);
}

bool Editor::overGroupPath(ImVec2 canvasMin, ImVec2 mouse) const
{
    const ImVec2 min = offset(canvasMin, 14.0f * scale_, 12.0f * scale_);
    return view_ != 0 && Box{min, offset(min, groupPathSize_.x, groupPathSize_.y)}.contains(mouse);
}

// Đường dẫn "Project > nhóm > nhóm" ở góc trên bên trái khi đang mở một nhóm. Click để quay ra.
void Editor::drawGroupPath(ImVec2 canvasMin)
{
    if (view_ == 0)
        return;
    const ImVec2 min = offset(canvasMin, 14.0f * scale_, 12.0f * scale_);
    const ImVec2 pad(12.0f * scale_, 6.0f * scale_);
    const float height = ImGui::GetTextLineHeight() + pad.y * 2;
    const float arrow = 14.0f * scale_;
    std::vector<NodeId> path = groupPath();
    path.insert(path.begin(), 0);
    std::vector<std::string> names;
    float width = 0;
    for (const NodeId id : path) {
        names.push_back(ellipsizeEnd(id == 0 ? projectName() : graph_.find(id)->label(), ImGui::GetFontSize(), 180.0f * scale_));
        width += ImGui::CalcTextSize(names.back().c_str()).x + pad.x * 2 + (id == 0 ? 0.0f : arrow);
    }
    const float pathWidth = width;
    auto& out = static_cast<GroupEndNode&>(*graph_.find(endOf(graph_, placed_, view_, GroupRole::Outputs)));
    const std::int64_t rounds = out.viewable();
    // "loading" khi còn đang chạy tới vòng cần xem.
    const std::string count = out.viewWanted() != out.viewed().round ? "loading" : "of " + std::to_string(rounds);
    const float number = 80.0f * scale_;
    const float countWidth = std::max(ImGui::CalcTextSize("of 1000000").x, ImGui::CalcTextSize("loading").x);
    const float gap = 6.0f * scale_;
    const float label = ImGui::CalcTextSize("Round").x;
    if (rounds > 1)
        width += pad.x * 2 + label + number + countWidth + height * 2 + gap * 4;
    groupPathSize_ = ImVec2(width, height);

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float rounding = theme_.rounding * scale_;
    draw->AddRectFilled(min, offset(min, width, height), theme_.panelBg, rounding);
    draw->AddRect(min, offset(min, width, height), theme_.border, rounding, scale_);
    const bool usable = ImGui::IsWindowHovered() && dragNode_ == 0 && !wireDrag_ && !marquee_;
    float x = min.x;
    for (std::size_t i = 0; i < path.size(); ++i) {
        if (i > 0) {
            const ImVec2 c(x + arrow * 0.5f, min.y + height * 0.5f);
            const float h = 4.0f * scale_;
            const ImVec2 points[] = {offset(c, -h * 0.5f, -h), offset(c, h * 0.5f, 0), offset(c, -h * 0.5f, h)};
            draw->AddPolyline(points, 3, theme_.previewText, 1.5f * scale_);
            x += arrow;
        }
        const float part = ImGui::CalcTextSize(names[i].c_str()).x + pad.x * 2;
        const Box box{ImVec2(x, min.y), ImVec2(x + part, min.y + height)};
        const bool last = i + 1 == path.size();
        const bool hovered = !last && usable && box.contains(ImGui::GetMousePos());
        if (hovered)
            draw->AddRectFilled(box.min, box.max, theme_.headerBg, rounding);
        draw->AddText(ImVec2(x + pad.x, min.y + pad.y), last || hovered ? theme_.titleText : theme_.labelText, names[i].c_str());
        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            openGroup_ = path[i];
        x += part;
    }
    if (rounds < 2)
        return;

    // Chọn vòng để xem dữ liệu bên trong nhóm.
    x = min.x + pathWidth;
    draw->AddLine(ImVec2(x, min.y), ImVec2(x, min.y + height), theme_.border, scale_);
    x += pad.x;
    draw->AddText(ImVec2(x, min.y + pad.y), theme_.labelText, "Round");
    x += label + gap;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(gap, pad.y));
    ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, true);  // giữ nút để đi nhanh
    ImGui::SetCursorScreenPos(ImVec2(x, min.y));
    if (ImGui::ArrowButton("##previous round", ImGuiDir_Left))
        out.view(out.viewWanted() - 1);
    x += height + gap;
    ImGui::SetCursorScreenPos(ImVec2(x, min.y));
    ImGui::SetNextItemWidth(number);
    ImS64 shown = out.viewWanted() + 1;
    if (ImGui::InputScalar("##round", ImGuiDataType_S64, &shown))
        out.view(shown - 1);
    x += number + gap;
    ImGui::SetCursorScreenPos(ImVec2(x, min.y));
    if (ImGui::ArrowButton("##next round", ImGuiDir_Right))
        out.view(out.viewWanted() + 1);
    x += height + gap;
    ImGui::PopItemFlag();
    ImGui::PopStyleVar();
    draw->AddText(ImVec2(x, min.y + pad.y), theme_.labelText, count.c_str());
}
