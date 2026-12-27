#include "editor/node_view.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>

#include "editor/widgets.h"
#include "project/group.h"

int pathInput(const Node& node)
{
    for (int i = 0; i < static_cast<int>(node.inputs().size()); ++i) {
        const InputKind kind = node.inputs()[i].kind;
        if (kind == InputKind::OpenPath || kind == InputKind::SavePath)
            return i;
    }
    return 0;
}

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

namespace {

constexpr int nodeTextLines = 3;
constexpr int nodeStateRows = 8;
constexpr float widestState = 460.0f;  // node không tự rộng ra quá mức này

// Output để xem trước: cái đầu tiên không nằm ở nhánh bị tắt.
int previewOutput(const Node& node)
{
    for (int i = 0; i < static_cast<int>(node.outputs().size()); ++i)
        if (node.outputState(i) != OutputState::Inactive)
            return i;
    return 0;
}

// wide: node rộng gấp mấy lần bình thường.
std::string previewText(const Bytes& data, ValueType type, float wide)
{
    if (data.empty())
        return "empty";
    if (type == ValueType::Text) {
        // Dòng đầu, đủ dài cho bề ngang của node.
        const auto limit = data.begin() + static_cast<std::ptrdiff_t>(std::min(data.size(), static_cast<std::size_t>(64 * wide)));
        return toUtf8(Bytes(data.begin(), std::find(data.begin(), limit, '\n')));
    }
    std::string text;
    const auto most = static_cast<std::size_t>(7 * wide - 1);
    for (std::size_t i = 0; i < std::min(data.size(), most); ++i) {
        char hex[4];
        std::snprintf(hex, sizeof hex, "%02X ", static_cast<unsigned>(data[i]));
        text += hex;
    }
    return data.size() > most ? text + "..." : text;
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

}  // namespace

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

std::optional<StateBody> stateBody(const Node& node, const Theme& theme, const Box& body, float scale)
{
    const std::optional<StateShape> shape = node.body() == BodyKind::State ? shapeOf(node.outputValue(0)) : std::nullopt;
    if (!shape)
        return std::nullopt;
    const bool wraps = !shape->matrix && static_cast<float>(shape->size()) * stateCellWidth(theme, *shape) * scale > body.max.x - body.min.x;
    const StateGrid grid = stateGrid(theme, *shape, body.max.x - body.min.x, scale, wraps);
    return StateBody{*shape, grid, std::min(grid.rows, nodeStateRows)};
}

NodeLayout layoutNode(const NodeView& view, const Theme& theme, ImVec2 min, float scale)
{
    const Node& node = view.node;
    if (node.body() == BodyKind::Note)
        return layoutNote(node, theme, min, scale);
    const float pad = theme.padding * scale;
    float least = theme.nodeWidth;
    if (const auto shape = node.body() == BodyKind::State ? shapeOf(node.outputValue(0)) : std::nullopt; shape && shape->matrix)
        least = std::clamp(static_cast<float>(shape->cols) * stateCellWidth(theme, *shape) + theme.padding * 2, least, widestState);
    const float width = std::max(least, view.shape.width) * scale;
    const float textSize = theme.textSize * scale;
    const float rowHeight = theme.rowHeight * scale;
    const float kindTop = min.y + theme.headerHeight * scale + pad * 0.6f;
    const float portTop = view.kind.empty() ? min.y + theme.headerHeight * scale + pad : kindTop + textSize + pad * 0.6f;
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
    layout.kindTop = kindTop;
    const float header = theme.headerHeight * scale;
    layout.toggle = {ImVec2(min.x + width - header, min.y), ImVec2(min.x + width, min.y + header)};
    if (view.shape.collapsed) {
        // Mọi dây dồn về giữa hai cạnh của thanh tiêu đề.
        layout.inputY.assign(view.in.inputs().size(), min.y + header * 0.5f);
        layout.outputY.assign(view.out.outputs().size(), min.y + header * 0.5f);
        layout.frame = {min, ImVec2(min.x + width, min.y + header)};
        return layout;
    }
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
    case BodyKind::State: {
        layout.countTop = y;
        y += textSize + pad * 0.5f;
        const auto state = stateBody(node, theme, {ImVec2(min.x + pad, y), ImVec2(min.x + width - pad, y)}, scale);
        layout.body = box(static_cast<float>(state ? state->rows : 1) * theme.hexCellHeight * scale);
        break;
    }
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
    layout.edge = {ImVec2(min.x + width - 5.0f * scale, min.y + header), layout.frame.max};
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

namespace {

bool portVisible(const NodeView& view, bool isInput, int index)
{
    return isInput ? view.in.inputs()[index].visible : view.out.outputs()[index].visible;
}

}  // namespace

ValueType portType(const NodeView& view, bool isInput, int index)
{
    return isInput ? view.in.inputs()[index].type : view.out.outputs()[index].type;
}

int portAt(const NodeView& view, const NodeLayout& layout, const Theme& theme, float scale, bool isInput, ImVec2 mouse)
{
    if (view.shape.collapsed)  // các port trùng chỗ nhau, không biết là port nào
        return -1;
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

namespace {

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
    } else if (type == ValueType::State) {
        draw->AddNgonFilled(c, r * 1.15f, fill, 6);
        draw->AddNgon(c, r * 1.15f, color, 6, line);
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

}  // namespace

void drawPortGlow(ImDrawList* draw, const Theme& theme, ImVec2 c, ValueType type, float strength, float scale)
{
    const ImU32 color = theme.portColor(type);
    for (int i = 1; i <= 4; ++i)
        draw->AddCircleFilled(c, (theme.portRadius + static_cast<float>(i) * 3.0f) * scale,
                              withAlpha(color, static_cast<int>(strength * 50.0f)));
    draw->AddCircle(c, (theme.portRadius + 4.0f) * scale, withAlpha(color, static_cast<int>(strength * 255.0f)), 0,
                    1.5f * scale);
}

namespace {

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
        const bool state = type == ValueType::State;
        const std::optional<StateShape> shape = state ? shapeOf(node.outputValue(shown)) : std::nullopt;
        const std::string count = shape ? shape->text() : state ? "no result" : byteCount(node.outputValue(shown).size());
        draw->AddText(font, textSize, ImVec2(body.min.x, layout.countTop), theme.labelText, count.c_str());
        const std::string text = previewText(state ? stateData(node.outputValue(shown)) : node.outputValue(shown), type, (layout.frame.max.x - layout.frame.min.x) / (theme.nodeWidth * scale));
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
        const std::string count = byteCount(data.size());
        draw->AddText(font, textSize, ImVec2(body.min.x, layout.countTop), theme.labelText, count.c_str());
        drawHexRows(draw, theme, body.min, theme.hexCellWidth * scale, scale, data, 0, nodeHexRows, state.hex, !linked);
        break;
    }
    case BodyKind::State: {
        const auto shown = stateBody(node, theme, body, scale);
        if (!shown)
            break;
        std::string count = byteCount(shown->shape.bytes());
        if (shown->rows < shown->grid.rows)
            count += ", first " + std::to_string(shown->rows) + " rows";
        draw->AddText(font, textSize, ImVec2(body.min.x, layout.countTop), theme.labelText, count.c_str());
        draw->PushClipRect(body.min, body.max, true);  // ma trận rộng thì các cột cuối bị khuất, xem đủ ở panel
        drawStateRows(draw, theme, shown->shape, stateData(node.outputValue(0)), shown->grid, body.min, 0, shown->rows,
                      state.hex, graph.linkTo(id, 0) == nullptr, scale);
        draw->PopClipRect();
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

}  // namespace

void drawNode(ImDrawList* draw, const Theme& theme, const Graph& graph, const NodeView& view, const NodeLayout& layout,
              const NodeState& state, float scale)
{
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
                        view.shape.collapsed ? ImDrawFlags_RoundCornersAll : ImDrawFlags_RoundCornersTop);
    if (!view.shape.collapsed)
        draw->AddLine(ImVec2(min.x, min.y + headerHeight), ImVec2(max.x, min.y + headerHeight),
                  withAlpha(state.accent, 160), scale);
    const float badge = 18.0f * scale;
    drawBadge(draw, theme, offset(min, pad, (headerHeight - badge) * 0.5f), badge, state.accent, state.icon);

    const float badgeRadius = 8.0f * scale;
    const ImVec4 titleClip(min.x, min.y, max.x - pad - (view.shape.collapsed ? headerHeight - pad : 0) - (failed ? badgeRadius * 2 + pad : 0), min.y + headerHeight);
    // Tên dài (ví dụ "RSA-2048 PKCS1 Encrypt") thì thu nhỏ chữ cho vừa, tới 65% là cùng.
    const std::string& title = view.title;
    const std::string purpose = view.purpose.empty() ? "" : " \u2192 " + view.purpose;
    const float titleX = min.x + pad * 2 + badge;
    const auto widthAt = [&](float size) { return font->CalcTextSizeA(size, FLT_MAX, 0.0f, (title + purpose).c_str()).x; };
    // Bề rộng mỗi chữ là số nguyên pixel nên không giảm đều theo cỡ chữ: thử từng cỡ.
    float fit = titleSize;
    while (fit > titleSize * 0.65f && widthAt(fit) > titleClip.z - titleX)
        fit = std::max(fit - 0.5f * scale, titleSize * 0.65f);
    const std::string shownTitle = purpose.empty() ? ellipsizeEnd(title, fit, titleClip.z - titleX) : title;
    draw->AddText(font, fit, ImVec2(titleX, min.y + (headerHeight - fit) * 0.5f), theme.titleText, shownTitle.c_str(),
                  nullptr, 0.0f, &titleClip);
    if (!purpose.empty())
        draw->AddText(font, fit, ImVec2(titleX + font->CalcTextSizeA(fit, FLT_MAX, 0.0f, title.c_str()).x, min.y + (headerHeight - fit) * 0.5f),
                      theme.labelText, purpose.c_str(), nullptr, 0.0f, &titleClip);
    if (failed) {
        const bool arrow = state.hovered || view.shape.collapsed;
        const ImVec2 c(max.x - (arrow ? headerHeight : pad) - badgeRadius, min.y + headerHeight * 0.5f);
        const ImVec2 mark = font->CalcTextSizeA(textSize, FLT_MAX, 0.0f, "!");
        draw->AddCircleFilled(c, badgeRadius, theme.error);
        draw->AddText(font, textSize, offset(c, -mark.x * 0.5f, -mark.y * 0.5f), theme.titleText, "!");
    }

    if (state.hovered || view.shape.collapsed) {
        const ImVec2 c((layout.toggle.min.x + layout.toggle.max.x) * 0.5f, (layout.toggle.min.y + layout.toggle.max.y) * 0.5f);
        const float h = 4.0f * scale;
        const float side = headerHeight * 0.36f;
        draw->AddRectFilled(offset(c, -side, -side), offset(c, side, side), theme.nodeBg, 4.0f * scale);
        const ImVec2 right[] = {offset(c, -h * 0.5f, -h), offset(c, h * 0.5f, 0), offset(c, -h * 0.5f, h)};
        const ImVec2 down[] = {offset(c, -h, -h * 0.5f), offset(c, 0, h * 0.5f), offset(c, h, -h * 0.5f)};
        draw->AddPolyline(view.shape.collapsed ? right : down, 3, theme.titleText, 1.5f * scale);
    }

    // Viền
    if (state.selected) {
        const float grow = 3.0f * scale;
        draw->AddRect(offset(min, -grow, -grow), offset(max, grow, grow), theme.glowSelected, rounding + grow, grow);
    }
    const ImU32 border = failed ? theme.error : state.selected ? theme.borderSelected : theme.border;
    const float thickness = (state.selected ? theme.selectedThickness : theme.borderThickness) * scale;
    draw->AddRect(min, max, border, rounding, thickness);

    if (view.shape.collapsed) {
        for (const bool isInput : {true, false}) {
            const int count = portCount(view, isInput);
            const NodeId owner = isInput ? view.inputId : view.outputId;
            int first = 0;
            while (first < count && !portVisible(view, isInput, first))
                ++first;
            if (first == count)
                continue;
            const bool connected = std::any_of(graph.links().begin(), graph.links().end(),
                                               [&](const Link& l) { return isInput ? l.to == owner : l.from == owner; });
            drawPort(draw, theme, portPos(layout, isInput, first), portType(view, isInput, first), connected, scale);
        }
        if (view.inactive)
            draw->AddRectFilled(min, max, withAlpha(theme.canvasBg, 150), rounding);
        return;
    }
    if (!view.kind.empty())
        draw->AddText(font, textSize, ImVec2(min.x + pad, layout.kindTop), theme.previewText,
                      ellipsizeEnd(view.kind, textSize, max.x - min.x - pad * 2).c_str());
    drawBody(draw, theme, graph, view, layout, state, scale);

    // Port và tên port
    for (const bool isInput : {true, false}) {
        const int count = portCount(view, isInput);
        const NodeId owner = isInput ? view.inputId : view.outputId;
        const auto shownNames = [&](bool inputs) {
            std::vector<std::string> names;
            for (int p = 0; p < portCount(view, inputs); ++p)
                if (portVisible(view, inputs, p))
                    names.push_back(inputs ? view.in.inputs()[p].shownName() : view.out.outputs()[p].shownName());
            return names;
        };
        const std::vector<std::string> names = shownNames(isInput);
        const std::vector<std::string> others = shownNames(!isInput);
        int row = 0;
        for (int p = 0; p < count; ++p) {
            if (!portVisible(view, isInput, p))
                continue;
            const bool connected = std::any_of(graph.links().begin(), graph.links().end(), [&](const Link& l) {
                return isInput ? l.to == owner && l.toPort == p : l.from == owner && l.fromPort == p;
            });
            const ImVec2 c = portPos(layout, isInput, p);
            const float inset = theme.portRadius * scale + pad;
            // Hai tên cùng hàng chia nhau bề ngang: mỗi bên ít nhất một nửa, bên kia ngắn thì được dùng thêm.
            const float all = max.x - min.x;
            float room = all - inset - pad * 0.5f;
            if (static_cast<std::size_t>(row) < others.size()) {
                const float other = font->CalcTextSizeA(textSize, FLT_MAX, 0.0f, others[static_cast<std::size_t>(row)].c_str()).x;
                room = std::max(all * 0.5f - inset - pad * 0.5f, all - inset * 2 - pad - other);
            }
            const std::string name = ellipsizeEnd(names[static_cast<std::size_t>(row++)], textSize, room);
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
