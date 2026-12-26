#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <map>
#include <utility>
#include <vector>

#include "editor/editor.h"
#include "editor/widgets.h"
#include "misc/cpp/imgui_stdlib.h"

namespace {

constexpr int nodeHexRows = 3;   // node chỉ hiện một ít byte đầu
constexpr int nodeTextLines = 3;

struct Box {
    ImVec2 min;
    ImVec2 max;

    bool contains(ImVec2 p) const { return p.x >= min.x && p.x < max.x && p.y >= min.y && p.y < max.y; }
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

std::string messageText(const Node& node)
{
    if (!node.error().empty())
        return node.error();
    if (node.inactive())
        return "Inactive branch";
    return node.waiting() ? "Waiting for input" : node.status();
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

NodeLayout layoutNode(const Node& node, const Theme& theme, ImVec2 min, float scale)
{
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
    const float inputBottom = placePorts(node.inputs(), layout.inputY);
    float y = std::max(inputBottom, placePorts(node.outputs(), layout.outputY));

    const auto box = [&](float height) {
        const Box b{ImVec2(min.x + pad, y), ImVec2(min.x + width - pad, y + height)};
        y += height + pad;
        return b;
    };

    switch (node.body()) {
    case BodyKind::Preview:
        if (node.outputs()[0].type != ValueType::Bool) {  // số byte của true/false không có ý nghĩa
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
    }
    if (node.actionLabel() != nullptr)
        layout.action = box(theme.buttonHeight * scale);

    const std::string message = messageText(node);
    if (!message.empty()) {
        const ImVec2 size =
            ImGui::GetFont()->CalcTextSizeA(textSize, FLT_MAX, width - pad * 4, message.c_str());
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

bool portVisible(const Node& node, bool isInput, int index)
{
    return isInput ? node.inputs()[index].visible : node.outputs()[index].visible;
}

// Chỉ số port nằm dưới chuột, -1 nếu không có.
int portAt(const Node& node, const NodeLayout& layout, const Theme& theme, float scale, bool isInput, ImVec2 mouse)
{
    const auto count = static_cast<int>(isInput ? node.inputs().size() : node.outputs().size());
    const float radius = theme.portRadius * scale * 1.8f;
    for (int i = 0; i < count; ++i) {
        if (!portVisible(node, isInput, i))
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

    if (type == ValueType::Bytes) {
        draw->AddCircleFilled(c, r, fill);
        draw->AddCircle(c, r, color, 0, line);
    } else if (type == ValueType::Bool) {
        const float h = r * 1.2f;
        const ImVec2 points[] = {offset(c, 0, -h), offset(c, h, 0), offset(c, 0, h), offset(c, -h, 0)};
        draw->AddConvexPolyFilled(points, 4, fill);
        draw->AddPolyline(points, 4, color, line, ImDrawFlags_Closed);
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

Box settingsButtonBox(ImVec2 canvasMin, ImVec2 size, float scale)
{
    const ImVec2 min(canvasMin.x + size.x - 60.0f * scale, canvasMin.y + 14.0f * scale);
    return {min, offset(min, 32.0f * scale, 32.0f * scale)};
}

void drawSettingsButton(ImDrawList* draw, const Theme& theme, const Box& box, float scale)
{
    const bool hovered = ImGui::IsWindowHovered() && box.contains(ImGui::GetMousePos());
    draw->AddRectFilled(box.min, box.max, hovered ? theme.headerBg : theme.panelBg, theme.rounding * scale);
    draw->AddRect(box.min, box.max, hovered ? theme.borderSelected : theme.border, theme.rounding * scale, scale);
    const ImVec2 c((box.min.x + box.max.x) * 0.5f, (box.min.y + box.max.y) * 0.5f);
    for (int i = 0; i < 8; ++i) {
        const float angle = static_cast<float>(i) * 0.785398f;
        const float x = std::cos(angle) * scale;
        const float y = std::sin(angle) * scale;
        draw->AddLine(offset(c, x * 6.0f, y * 6.0f), offset(c, x * 9.5f, y * 9.5f), theme.titleText, 3.0f * scale);
    }
    draw->AddCircle(c, 5.5f * scale, theme.titleText, 0, 2.5f * scale);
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

void drawBody(ImDrawList* draw, const Theme& theme, const Graph& graph, NodeId id, const Node& node,
              const NodeLayout& layout, const NodeState& state, float scale)
{
    const float pad = theme.padding * scale;
    const float textSize = theme.textSize * scale;
    const float rounding = theme.rounding * scale * 0.5f;
    ImFont* font = ImGui::GetFont();
    const Box& body = layout.body;

    switch (node.body()) {
    case BodyKind::Preview: {
        const ImVec4 clip(body.min.x, body.min.y, body.max.x - pad, body.max.y);
        draw->AddRectFilled(body.min, body.max, theme.previewBg, rounding);
        if (node.outputs()[0].type == ValueType::Bool) {
            const std::string text = boolText(node.outputValue(0));
            const char* shown = text.empty() ? "no result" : text.c_str();
            const float width = font->CalcTextSizeA(textSize, FLT_MAX, 0.0f, shown).x;
            draw->AddText(font, textSize,
                          ImVec2((body.min.x + body.max.x - width) * 0.5f, (body.min.y + body.max.y - textSize) * 0.5f),
                          boolColor(theme, node.outputValue(0)), shown);
            break;
        }
        const int shown = previewOutput(node);
        const std::string count = std::to_string(node.outputValue(shown).size()) + " bytes";
        draw->AddText(font, textSize, ImVec2(body.min.x, layout.countTop), theme.labelText, count.c_str());
        const std::string text = previewText(node.outputValue(shown), node.outputs()[shown].type);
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
    }

    if (node.actionLabel() != nullptr)
        drawButton(draw, theme, layout.action, node.actionLabel(), node.canAct(), scale);

    const std::string message = messageText(node);
    if (!message.empty()) {
        const bool failed = !node.error().empty();
        if (failed)
            draw->AddRectFilled(layout.message.min, layout.message.max, theme.errorBg, rounding);
        draw->AddText(font, textSize, offset(layout.message.min, pad, pad * 0.5f),
                      failed ? theme.errorText : theme.previewText, message.c_str(), nullptr,
                      layout.frame.max.x - layout.frame.min.x - pad * 4);
    }
}

void drawNode(ImDrawList* draw, const Theme& theme, const Graph& graph, NodeId id, const Node& node,
              const NodeLayout& layout, const NodeState& state, float scale)
{
    const ImVec2 min = layout.frame.min;
    const ImVec2 max = layout.frame.max;
    const float pad = theme.padding * scale;
    const float rounding = theme.rounding * scale;
    const float headerHeight = theme.headerHeight * scale;
    const float textSize = theme.textSize * scale;
    const float titleSize = theme.titleSize * scale;
    const bool failed = !node.error().empty();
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

    drawBody(draw, theme, graph, id, node, layout, state, scale);

    // Port và tên port
    for (const bool isInput : {true, false}) {
        const auto count = static_cast<int>(isInput ? node.inputs().size() : node.outputs().size());
        for (int p = 0; p < count; ++p) {
            if (!portVisible(node, isInput, p))
                continue;
            const bool connected = std::any_of(graph.links().begin(), graph.links().end(), [&](const Link& l) {
                return isInput ? l.to == id && l.toPort == p : l.from == id && l.fromPort == p;
            });
            const ImVec2 c = portPos(layout, isInput, p);
            const std::string& name = isInput ? node.inputs()[p].name : node.outputs()[p].name;
            const float width = font->CalcTextSizeA(textSize, FLT_MAX, 0.0f, name.c_str()).x;
            const float inset = theme.portRadius * scale + pad;
            draw->AddText(font, textSize, offset(c, isInput ? inset : -inset - width, -textSize * 0.5f),
                          theme.labelText, name.c_str());
            drawPort(draw, theme, c, isInput ? node.inputs()[p].type : node.outputs()[p].type, connected, scale);
        }
    }

    // Node ở nhánh không được chọn thì mờ đi.
    if (node.inactive())
        draw->AddRectFilled(min, max, withAlpha(theme.canvasBg, 150), rounding);
}

}  // namespace

void Editor::drawCanvas()
{
    // Lấy theo cửa sổ chứ không theo cursor: vị trí cuộn của ImGui không được ảnh hưởng tới canvas.
    const ImVec2 canvasMin = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    const bool wasPanning = panning_;
    if (panning_) {
        const ImVec2 moved = ImGui::GetIO().MouseDelta;
        pan_ = offset(pan_, moved.x / worldScale(), moved.y / worldScale());
        panning_ = ImGui::IsMouseDown(ImGuiMouseButton_Left);
    }
    const ImVec2 mousePos = ImGui::GetMousePos();
    const bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    const Box minimap = minimapBox(theme_, canvasMin, size, scale_);
    const bool overMinimap = !placed_.empty() && minimap.contains(mousePos);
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
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("XB_NODE_TYPE")) {
            const int type = *static_cast<const int*>(payload->Data);
            const ImVec2 mouse = ImGui::GetMousePos();
            addNode(type, ImVec2((mouse.x - origin.x) / worldScale() - theme_.nodeWidth * 0.5f,
                                 (mouse.y - origin.y) / worldScale() - theme_.headerHeight * 0.5f));
        }
        ImGui::EndDragDropTarget();
    }

    const Box panelButton = panelButtonBox(canvasMin, size, false, scale_);
    const Box libraryButton = panelButtonBox(canvasMin, size, true, scale_);
    const Box settingsButton = settingsButtonBox(canvasMin, size, scale_);
    const Box zoomBar = zoomBarBox(theme_, canvasMin, size, scale_);
    const bool clicked = hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    const bool overPanelButton = !selection_.empty() && panelButton.contains(mousePos);
    const bool overZoomBar = zoomBar.contains(mousePos);
    const bool overLibraryButton = libraryButton.contains(mousePos);
    const bool overSettings = settingsButton.contains(mousePos);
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
        else if (overSettings)
            ImGui::OpenPopup("settings");
        else if (overZoomBar) {
            const int part = zoomBarPart(zoomBar, mousePos);
            setZoom(part == 0 ? zoom_ / 1.2f : part == 2 ? zoom_ * 1.2f : 1.0f, ImVec2(size.x * 0.5f, size.y * 0.5f));
        }
        else if (!overMinimap)  // minimap tự xử lý click của nó
            handleCanvasClick(origin);
    }

    // Click phải được xử lý ở frame sau: bỏ focus trước để ô đang nhập trong panel kịp ghi giá trị.
    if (contextClick_) {
        contextClick_ = false;
        handleContextClick(origin);
    } else if (hovered && !overPanelButton && !overLibraryButton && !overSettings && !overMinimap && !overZoomBar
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
    if (wireDrag_ && !ImGui::IsMouseDown(ImGuiMouseButton_Left))
        finishWireDrag(origin);

    drawGrid(draw, theme_, canvasMin, offset(canvasMin, size.x, size.y), origin, worldScale());
    if (placed_.empty())
        draw->AddText(offset(canvasMin, 36.0f * scale_, 28.0f * scale_), theme_.previewText,
                      "Drag a node from the left panel, or right-click here");

    std::map<NodeId, NodeLayout> layouts;
    for (const Placed& p : placed_)
        layouts.emplace(p.id, layoutNode(*graph_.find(p.id), theme_, toScreen(p.pos), worldScale()));

    // Vùng khoanh chọn: mọi node chạm vào vùng đều được chọn.
    Box marquee{};
    if (marquee_) {
        const ImVec2 start = toScreen(*marquee_);
        const ImVec2 mouse = ImGui::GetMousePos();
        marquee = {ImVec2(std::min(start.x, mouse.x), std::min(start.y, mouse.y)),
                   ImVec2(std::max(start.x, mouse.x), std::max(start.y, mouse.y))};
        selection_.clear();
        for (const auto& [id, layout] : layouts)
            if (layout.frame.min.x < marquee.max.x && layout.frame.max.x > marquee.min.x
                && layout.frame.min.y < marquee.max.y && layout.frame.max.y > marquee.min.y)
                selection_.insert(id);
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
            marquee_.reset();
    }

    std::map<std::pair<NodeId, int>, WireEnds> ends;
    for (const Link& link : graph_.links()) {
        const NodeLayout& source = layouts.at(link.from);
        const NodeLayout& dest = layouts.at(link.to);
        const ImVec2 from = portPos(source, false, link.fromPort);
        const ImVec2 to = portPos(dest, true, link.toPort);
        const float lane = static_cast<float>(link.toPort) + static_cast<float>(link.fromPort) * 0.5f;
        ends[{link.to, link.toPort}] = {{from.x, from.y},       {to.x, to.y},         source.frame.min.y,
                                        source.frame.max.y,     dest.frame.min.y,     dest.frame.max.y,
                                        lane};
    }
    drawLinks(ends);

    const std::optional<PortRef> target = wireDrag_ ? wireTarget(origin) : std::nullopt;
    for (const Placed& p : placed_) {
        const Node& node = *graph_.find(p.id);
        const NodeLayout& layout = layouts.at(p.id);
        const NodeState state{
            theme_.accent(p.type),
            types_[p.type].icon,
            selection_.contains(p.id),
            textEdit_ == p.id,
            hex_.node == p.id && graph_.linkTo(p.id, hex_.input) == nullptr ? &hex_.cursor : nullptr,
        };
        drawNode(draw, theme_, graph_, p.id, node, layout, state, worldScale());

        // Port nhận được dây đang kéo sáng dần khi chuột lại gần, sáng nhất khi dây đã hút vào.
        if (wireDrag_) {
            const bool isInput = !wireDrag_->fromInput;
            const auto count = static_cast<int>(isInput ? node.inputs().size() : node.outputs().size());
            for (int i = 0; i < count; ++i) {
                const ImVec2 c = portPos(layout, isInput, i);
                const float near = 1.0f - distance(c, mousePos) / (theme_.glowRadius * std::max(scale_, worldScale()));
                if (near <= 0.0f || !acceptsWire(p.id, i))
                    continue;
                const bool snapped = target && target->node == p.id && target->port == i;
                drawPortGlow(draw, theme_, c, isInput ? node.inputs()[i].type : node.outputs()[i].type,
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
        const ImVec2 anchor = portPos(layouts.at(wireDrag_->node), fromInput, wireDrag_->port);
        const ImVec2 end =
            target ? portPos(layouts.at(target->node), !fromInput, target->port) : mousePos;
        const ValueType type =
            fromInput ? node.inputs()[wireDrag_->port].type : node.outputs()[wireDrag_->port].type;
        // Đầu chưa gắn vào node nào thì coi như một node cao bằng 0.
        const Box held = layouts.at(wireDrag_->node).frame;
        const Box other = target ? layouts.at(target->node).frame : Box{end, end};
        const Box& source = fromInput ? other : held;
        const Box& dest = fromInput ? held : other;
        const ImVec2 from = fromInput ? end : anchor;
        const ImVec2 to = fromInput ? anchor : end;
        const WireEnds wire{{from.x, from.y}, {to.x, to.y}, source.min.y, source.max.y, dest.min.y, dest.max.y};
        drawWire(draw, theme_, wirePath(settings_.wire, wire, worldScale()), theme_.portColor(type), worldScale());
    }

    if (!placed_.empty())
        drawMinimap(canvasMin, size);
    if (!selection_.empty())
        drawPanelButton(draw, theme_, panelButton, false, !propertiesCollapsed_, scale_);
    drawPanelButton(draw, theme_, libraryButton, true, !libraryCollapsed_, scale_);
    drawSettingsButton(draw, theme_, settingsButton, scale_);
    drawZoomBar(draw, theme_, zoomBar, zoom_, scale_);

    if (settings_.showFps) {
        const float fps = ImGui::GetIO().Framerate;
        char text[48];
        std::snprintf(text, sizeof text, "%.0f FPS  %.1f ms", fps, fps > 0 ? 1000.0f / fps : 0.0f);
        const ImVec2 extent = ImGui::CalcTextSize(text);
        const float pad = 7.0f * scale_;
        const ImVec2 min(canvasMin.x + 14.0f * scale_, canvasMin.y + size.y - 14.0f * scale_ - extent.y - pad * 2);
        const ImVec2 max = offset(min, extent.x + pad * 2, extent.y + pad * 2);
        draw->AddRectFilled(min, max, withAlpha(theme_.panelBg, 235), 6.0f * scale_);
        draw->AddRect(min, max, theme_.border, 6.0f * scale_, scale_);
        draw->AddText(offset(min, pad, pad), theme_.labelText, text);
    }
    drawNotice(canvasMin, size);

    // Các menu ở sau cùng, vì có thể thêm, xóa hoặc thay toàn bộ node.
    drawContextMenu();
    drawAddMenu();
    ImGui::SetNextWindowPos(ImVec2(settingsButton.max.x, settingsButton.max.y + 6.0f * scale_), ImGuiCond_Always,
                            ImVec2(1, 0));
    drawSettings();
    drawImportConfirm();
}

// ends: hai đầu dây trên màn hình, theo node và port nhận.
void Editor::drawLinks(const std::map<std::pair<NodeId, int>, WireEnds>& ends)
{
    constexpr double pulseTime = 0.9;  // giây để một chấm đi hết dây khi dữ liệu đổi
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const double now = ImGui::GetTime();
    std::map<std::pair<NodeId, int>, Flow> flows;

    // Đang chọn node thì dây của node sáng lên và nằm trên, các dây khác mờ đi.
    const auto focused = [this](const Link& l) { return selection_.contains(l.from) || selection_.contains(l.to); };
    std::vector<Link> links = graph_.links();
    std::stable_partition(links.begin(), links.end(), [&](const Link& l) { return !focused(l); });

    for (const Link& link : links) {
        const bool glow = focused(link);
        const bool faded = !selection_.empty() && !glow;
        const std::pair key(link.to, link.toPort);
        const std::vector<WirePoint> path = wirePath(settings_.wire, ends.at(key), worldScale());
        const Node& source = *graph_.find(link.from);
        const ImU32 color = theme_.portColor(source.outputs()[link.fromPort].type);
        const bool blocked = source.outputState(link.fromPort) != OutputState::Ready;
        const int alpha = blocked ? (glow ? 130 : faded ? 30 : 70) : faded ? 60 : 255;
        drawWire(draw, theme_, path, withAlpha(color, alpha), worldScale(), glow && !blocked);

        Flow flow{link.from, link.fromPort, source.revision(), now};
        const auto old = flows_.find(key);
        if (old != flows_.end() && old->second.from == flow.from && old->second.fromPort == flow.fromPort
            && old->second.revision == flow.revision)
            flow.start = old->second.start;
        flows.emplace(key, flow);

        if (blocked || source.outputValue(link.fromPort).empty())
            continue;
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

void Editor::drawMinimap(ImVec2 canvasMin, ImVec2 size)
{
    const Box box = minimapBox(theme_, canvasMin, size, scale_);
    const ImVec2 view(size.x / worldScale(), size.y / worldScale());

    // Vùng world cần thể hiện: mọi node và phần canvas đang nhìn thấy.
    std::map<NodeId, ImVec2> sizes;
    ImVec4 world(-pan_.x, -pan_.y, view.x - pan_.x, view.y - pan_.y);
    for (const Placed& p : placed_) {
        const NodeLayout layout = layoutNode(*graph_.find(p.id), theme_, ImVec2(0, 0), worldScale());
        const ImVec2 extent(layout.frame.max.x / worldScale(), layout.frame.max.y / worldScale());
        sizes[p.id] = extent;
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
        const ImVec2 extent = sizes.at(p.id);
        draw->AddRectFilled(toMap(p.pos.x, p.pos.y), toMap(p.pos.x + extent.x, p.pos.y + extent.y),
                            withAlpha(theme_.accent(p.type), selection_.contains(p.id) ? 255 : 150), 2.0f * scale_);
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
        if (!layoutNode(*graph_.find(it->id), theme_, min, worldScale()).frame.contains(mouse))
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
            for (const std::string& group : groups_) {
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
                if (!containsIgnoreCase(types_[i].name, addSearch_))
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

void Editor::drawSettings()
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f * scale_, 14.0f * scale_));
    ImGui::SetNextWindowSize(ImVec2(260.0f * scale_, 0));
    if (ImGui::BeginPopup("settings")) {
        ImGui::TextDisabled("PROJECT");
        const float half = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
        if (ImGui::Button("Import...", ImVec2(half, 0))) {
            openProjectDialog(DialogPurpose::Import);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Export...", ImVec2(half, 0))) {
            openProjectDialog(DialogPurpose::Export);
            ImGui::CloseCurrentPopup();
        }
        ImGui::PushStyleColor(ImGuiCol_Text, theme_.previewText);
        ImGui::TextWrapped("Project files are not encrypted. Keys and data, typed or generated, are saved as is.");
        ImGui::PopStyleColor();

        ImGui::Spacing();
        ImGui::TextDisabled("WIRE STYLE");
        bool changed = false;
        int wire = static_cast<int>(settings_.wire);
        changed |= ImGui::RadioButton("Curved", &wire, static_cast<int>(WireStyle::Curved));
        ImGui::SameLine(half + ImGui::GetStyle().WindowPadding.x);
        changed |= ImGui::RadioButton("Straight", &wire, static_cast<int>(WireStyle::Straight));
        changed |= ImGui::RadioButton("Angled", &wire, static_cast<int>(WireStyle::Angled));
        ImGui::SameLine(half + ImGui::GetStyle().WindowPadding.x);
        changed |= ImGui::RadioButton("Stepped", &wire, static_cast<int>(WireStyle::Stepped));
        settings_.wire = static_cast<WireStyle>(wire);

        ImGui::Spacing();
        ImGui::TextDisabled("DATA FLOW ON WIRES");
        int flow = static_cast<int>(settings_.flow);
        changed |= ImGui::RadioButton("Off", &flow, static_cast<int>(FlowMode::Off));
        changed |= ImGui::RadioButton("When data changes", &flow, static_cast<int>(FlowMode::OnChange));
        changed |= ImGui::RadioButton("Always", &flow, static_cast<int>(FlowMode::Always));
        settings_.flow = static_cast<FlowMode>(flow);

        ImGui::Spacing();
        ImGui::TextDisabled("DISPLAY");
        changed |= toggleSwitch("Show FPS", &settings_.showFps);
        if (changed && !saveSettings(settingsFile_, settings_))
            notify("Cannot save settings to " + settingsFile_.string(), true);
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}

void Editor::drawImportConfirm()
{
    if (!pendingImport_)
        return;
    if (!ImGui::IsPopupOpen("Import project?"))
        ImGui::OpenPopup("Import project?");
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f * scale_, 14.0f * scale_));
    if (ImGui::BeginPopupModal("Import project?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        const bool replaces = !placed_.empty();
        if (replaces)
            ImGui::TextUnformatted("Importing replaces everything on the canvas.\nUndo (Ctrl+Z) brings it back.");
        if (otherWires(*pendingImport_)) {
            constexpr const char* styles[] = {"Curved", "Straight", "Angled", "Stepped"};
            constexpr const char* flows[] = {"off", "when data changes", "always"};
            if (replaces)
                ImGui::Spacing();
            ImGui::TextUnformatted("This project was saved with other wire settings:");
            ImGui::TextDisabled("%s wires, data flow %s", styles[static_cast<int>(pendingImport_->wires->style)],
                                flows[static_cast<int>(pendingImport_->wires->flow)]);
            ImGui::Checkbox("Use these settings", &importWires_);
        }
        ImGui::Spacing();
        const ImVec2 size(140.0f * scale_, 0);
        if (ImGui::Button(replaces ? "Replace" : "Import", size)) {
            applyProject(std::move(*pendingImport_));
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", size)) {
            pendingImport_.reset();
            ImGui::CloseCurrentPopup();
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
            return selection_.contains(l.from) || selection_.contains(l.to);
        });
        if (ImGui::MenuItem("Duplicate"))
            duplicateSelected();
        if (ImGui::MenuItem("Disconnect all", nullptr, false, linked))
            disconnectSelected();
        ImGui::Separator();
        if (ImGui::MenuItem("Delete", "Del"))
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
        if (selection_.contains(p.id))
            p.pos = offset(p.pos, delta.x, delta.y);
}

// Click được xét từ node trên cùng xuống: port, rồi phần thân, rồi khung.
void Editor::handleCanvasClick(ImVec2 origin)
{
    const ImVec2 mouse = ImGui::GetMousePos();
    for (int i = static_cast<int>(placed_.size()) - 1; i >= 0; --i) {
        const Placed placed = placed_[i];
        const NodeId id = placed.id;
        const Node& node = *graph_.find(id);
        const ImVec2 min = offset(origin, placed.pos.x * worldScale(), placed.pos.y * worldScale());
        const NodeLayout layout = layoutNode(node, theme_, min, worldScale());
        const int input = portAt(node, layout, theme_, worldScale(), true, mouse);
        const int output = portAt(node, layout, theme_, worldScale(), false, mouse);
        if (input < 0 && output < 0 && !layout.frame.contains(mouse))
            continue;

        const bool inGroup = selection_.contains(id);
        const std::set<NodeId> group = std::exchange(selection_, {id});
        textEdit_ = 0;
        dialogMessage_.clear();
        std::rotate(placed_.begin() + i, placed_.begin() + i + 1, placed_.end());  // đưa lên trên cùng

        if (input >= 0) {
            // Kéo từ input đã nối = rút dây ra, đầu còn lại vẫn dính ở output.
            if (const Link* link = graph_.linkTo(id, input)) {
                wireDrag_ = WireDrag{link->from, link->fromPort, false};
                graph_.disconnect(id, input);
            } else {
                wireDrag_ = WireDrag{id, input, true};
            }
        } else if (output >= 0) {
            wireDrag_ = WireDrag{id, output, false};
        } else if (node.actionLabel() != nullptr && layout.action.contains(mouse)) {
            runAction(id);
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
            dragNode_ = id;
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
        const Node& node = *graph_.nodes().at(it->id);
        const NodeLayout layout =
            layoutNode(node, theme_, offset(origin, it->pos.x * worldScale(), it->pos.y * worldScale()), worldScale());
        const auto count = static_cast<int>(isInput ? node.inputs().size() : node.outputs().size());
        for (int i = 0; i < count; ++i) {
            const float d = distance(portPos(layout, isInput, i), mouse);
            if (d < best && acceptsWire(it->id, i)) {
                best = d;
                target = PortRef{it->id, i};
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
