#include "editor/widgets.h"

#include <algorithm>
#include <cfloat>
#include <cstdio>

#include "core/inspect.h"
#include "core/marks.h"
#include "imgui_internal.h"
#include "misc/cpp/imgui_stdlib.h"

namespace {

float textWidth(const std::string& text, float fontSize)
{
    return ImGui::GetFont()->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text.c_str()).x;
}

// Độ dài (byte) của ký tự UTF-8 đầu tiên.
std::size_t firstCharSize(const std::string& text)
{
    std::size_t n = 1;
    while (n < text.size() && (static_cast<unsigned char>(text[n]) & 0xC0) == 0x80)
        ++n;
    return n;
}

void popChar(std::string& text)
{
    while (!text.empty()) {
        const auto c = static_cast<unsigned char>(text.back());
        text.pop_back();
        if ((c & 0xC0) != 0x80)
            return;
    }
}

}  // namespace

void drawHexRows(ImDrawList* draw, const Theme& theme, ImVec2 origin, float cellWidth, float scale, const Bytes& data,
                 std::size_t first, int rows, const HexCursor* cursor, bool enabled, int columns)
{
    const float cellHeight = theme.hexCellHeight * scale;
    const float fontSize = theme.textSize * scale;
    ImFont* font = ImGui::GetFont();
    const auto chosen = cursor != nullptr ? hexRange(data.size(), *cursor) : std::pair<std::size_t, std::size_t>{};

    for (int i = 0; i < rows * columns; ++i) {
        const std::size_t index = first + static_cast<std::size_t>(i);
        const ImVec2 min(origin.x + static_cast<float>(i % columns) * cellWidth,
                         origin.y + static_cast<float>(i / columns) * cellHeight);
        const ImVec2 max(min.x + cellWidth - scale, min.y + cellHeight - scale);
        draw->AddRectFilled(min, max, theme.previewBg, 3.0f * scale);

        const bool active = cursor != nullptr && cursor->index == index;
        if (cursor != nullptr && cursor->anchor && index >= chosen.first && index < chosen.second)
            draw->AddRectFilled(min, max, withAlpha(theme.borderSelected, 110), 3.0f * scale);
        if (active)
            draw->AddRect(min, max, theme.borderSelected, 3.0f * scale, scale);

        char text[12] = "";
        if (active && cursor->nibble >= 0)
            std::snprintf(text, sizeof text, "%X_", static_cast<unsigned>(cursor->nibble));
        else if (index < data.size())
            std::snprintf(text, sizeof text, "%02X", static_cast<unsigned>(data[index]));
        if (text[0] == '\0')
            continue;
        const ImVec2 size = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text);
        draw->AddText(font, fontSize,
                      ImVec2((min.x + max.x - size.x) * 0.5f, (min.y + max.y - size.y) * 0.5f),
                      enabled ? theme.titleText : theme.previewText, text);
    }
}

std::optional<std::size_t> hexCellAt(const Theme& theme, ImVec2 mouse, ImVec2 origin, float cellWidth,
                                     float scale, std::size_t first, int rows, int columns)
{
    const float x = (mouse.x - origin.x) / cellWidth;
    const float y = (mouse.y - origin.y) / (theme.hexCellHeight * scale);
    if (x < 0 || y < 0 || x >= static_cast<float>(columns) || y >= static_cast<float>(rows))
        return std::nullopt;
    return first + static_cast<std::size_t>(static_cast<int>(y) * columns + static_cast<int>(x));
}

float stateCellWidth(const Theme& theme, const StateShape& shape)
{
    return theme.hexCellWidth * (0.28f + 0.36f * static_cast<float>(shape.digits()));
}

StateGrid stateGrid(const Theme& theme, const StateShape& shape, float width, float scale, bool labels)
{
    const float least = stateCellWidth(theme, shape) * scale;
    const float label = labels ? 34.0f * scale : 0.0f;
    const float room = std::max(width - label, least);
    int columns = shape.cols;
    if (!shape.matrix) {
        columns = 1;
        while (columns < 64 && columns < shape.size() && least * static_cast<float>(columns * 2) <= room)
            columns *= 2;
    }
    return {columns, (shape.size() + columns - 1) / columns, std::clamp(room / static_cast<float>(columns), least, least * 1.8f), label};
}

void drawStateRows(ImDrawList* draw, const Theme& theme, const StateShape& shape, const Bytes& data, const StateGrid& grid, ImVec2 origin,
                   int first, int rows, const HexCursor* cursor, bool enabled, float scale)
{
    const float cellHeight = theme.hexCellHeight * scale;
    const float fontSize = theme.textSize * scale;
    ImFont* font = ImGui::GetFont();
    for (int row = first; row < std::min(first + rows, grid.rows); ++row) {
        const float y = origin.y + static_cast<float>(row - first) * cellHeight;
        if (grid.labelWidth > 0)
            draw->AddText(font, fontSize, ImVec2(origin.x, y + 2.0f * scale), theme.previewText,
                          std::to_string(shape.matrix ? row : row * grid.columns).c_str());
        for (int column = 0; column < grid.columns; ++column) {
            const int cell = row * grid.columns + column;
            if (cell >= shape.size())
                break;
            const ImVec2 min(origin.x + grid.labelWidth + static_cast<float>(column) * grid.cellWidth, y);
            const ImVec2 max(min.x + grid.cellWidth - scale, y + cellHeight - scale);
            draw->AddRectFilled(min, max, theme.previewBg, 3.0f * scale);
            const std::string text = elementText(shape, data, shape.elementOf(cell));
            const ImVec2 size = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text.c_str());
            const ImVec2 at((min.x + max.x - size.x) * 0.5f, (min.y + max.y - size.y) * 0.5f);
            draw->AddText(font, fontSize, at, enabled ? theme.titleText : theme.previewText, text.c_str());
            if (cursor == nullptr || cursor->index != static_cast<std::size_t>(cell))
                continue;
            draw->AddRect(min, max, theme.borderSelected, 3.0f * scale, scale);
            // Gạch dưới chữ số sẽ gõ tiếp.
            const auto typed = static_cast<std::size_t>(std::max(cursor->nibble, 0));
            const float left = at.x + font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text.substr(0, typed).c_str()).x;
            const float right = at.x + font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text.substr(0, typed + 1).c_str()).x;
            draw->AddLine(ImVec2(left, max.y - 2.0f * scale), ImVec2(right, max.y - 2.0f * scale), theme.borderSelected, scale);
        }
    }
}

std::optional<std::size_t> stateCellAt(const Theme& theme, const StateShape& shape, const StateGrid& grid, ImVec2 origin, int first, int rows,
                                       ImVec2 mouse, float scale)
{
    const float x = (mouse.x - origin.x - grid.labelWidth) / grid.cellWidth;
    const float y = (mouse.y - origin.y) / (theme.hexCellHeight * scale);
    if (x < 0 || y < 0 || x >= static_cast<float>(grid.columns) || y >= static_cast<float>(rows))
        return std::nullopt;
    const int cell = (first + static_cast<int>(y)) * grid.columns + static_cast<int>(x);
    return cell < shape.size() ? std::optional(static_cast<std::size_t>(cell)) : std::nullopt;
}

std::string ellipsizeStart(const std::string& text, float fontSize, float width)
{
    if (text.size() <= 512 && textWidth(text, fontSize) <= width)
        return text;
    // Chuỗi từ dữ liệu bất kỳ có thể rất dài: chỉ phần cuối mới có cơ hội được hiện.
    std::string rest = text.size() > 512 ? text.substr(text.size() - 512) : text;
    while (!rest.empty() && textWidth("..." + rest, fontSize) > width)
        rest.erase(0, firstCharSize(rest));
    return "..." + rest;
}

std::vector<std::string> wrapLines(const std::string& text, float fontSize, float width, int maxLines)
{
    std::vector<std::string> lines;
    const char* p = text.data();
    const char* end = p + text.size();
    ImFont* font = ImGui::GetFont();

    while (p < end && static_cast<int>(lines.size()) < maxLines) {
        const char* newline = std::find(p, end, '\n');
        const char* cut = font->CalcWordWrapPosition(fontSize, p, newline, width);
        lines.emplace_back(p, cut);
        p = cut;
        if (p == newline && p < end)
            ++p;
        else
            while (p < end && *p == ' ')
                ++p;
    }

    if (p < end && !lines.empty()) {
        std::string& last = lines.back();
        while (!last.empty() && textWidth(last + "...", fontSize) > width)
            popChar(last);
        last += "...";
    }
    return lines;
}

bool containsIgnoreCase(const std::string& text, const std::string& part)
{
    const auto same = [](char a, char b) {
        return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
    };
    return part.empty() || std::search(text.begin(), text.end(), part.begin(), part.end(), same) != text.end();
}

void drawArrow(ImDrawList* draw, ImVec2 c, bool open, ImU32 color, float scale)
{
    const float s = 4.0f * scale;
    if (open)
        draw->AddTriangleFilled(ImVec2(c.x - s, c.y - s * 0.6f), ImVec2(c.x + s, c.y - s * 0.6f), ImVec2(c.x, c.y + s * 0.8f), color);
    else
        draw->AddTriangleFilled(ImVec2(c.x - s * 0.6f, c.y - s), ImVec2(c.x + s * 0.8f, c.y), ImVec2(c.x - s * 0.6f, c.y + s), color);
}

std::string shortText(ValueType type, const Bytes& value)
{
    if (value.empty())
        return "no result";
    return type == ValueType::Bool ? boolText(value) : toString(value);
}

ImU32 shortColor(const Theme& theme, ValueType type, const Bytes& value)
{
    if (value.empty())
        return theme.previewText;
    if (type != ValueType::Bool)
        return theme.titleText;
    return value[0] != 0 ? theme.valueTrue : theme.valueFalse;
}

ImU32 markColor(const Theme& theme, int color)
{
    const ImU32 colors[markColors] = {theme.portText, theme.portNumber, theme.valueTrue, theme.portBool, theme.valueFalse, theme.labelText};
    return colors[color];
}

std::string lineText(const Bytes& data, ValueType type)
{
    if (isShort(type))
        return shortText(type, data);
    if (type == ValueType::State)
        return shapeOf(data) ? lineText(stateData(data), ValueType::Bytes) : "no result";
    if (data.empty())
        return "0 bytes";
    const Bytes start(data.begin(), data.begin() + static_cast<std::ptrdiff_t>(std::min<std::size_t>(data.size(), 48)));
    std::string text = type == ValueType::Text ? toUtf8(start) : hexText(start, " ");
    std::replace_if(text.begin(), text.end(), [](char c) { return c == '\n' || c == '\r' || c == '\t'; }, ' ');
    return text;
}

void drawByteChart(ImDrawList* draw, const Theme& theme, ImVec2 min, ImVec2 max, const std::vector<std::size_t>& counts,
                   int columns, ImU32 color, float rounding)
{
    draw->AddRectFilled(min, max, theme.previewBg, rounding);
    std::vector<std::size_t> sums(columns);
    for (int i = 0; i < 256; ++i)
        sums[i * columns / 256] += counts[i];
    const std::size_t top = *std::max_element(sums.begin(), sums.end());
    const float inset = std::max(rounding, 2.0f);
    const float width = (max.x - min.x - inset * 2) / static_cast<float>(columns);
    for (int i = 0; i < columns; ++i) {
        if (sums[i] == 0)
            continue;
        // Cột có dữ liệu cao ít nhất 1 pixel, để không lẫn với cột trống.
        const float height = std::max(static_cast<float>(sums[i]) / static_cast<float>(top) * (max.y - min.y - inset * 2), 1.0f);
        const float x = min.x + inset + width * static_cast<float>(i);
        draw->AddRectFilled(ImVec2(x, max.y - inset - height), ImVec2(x + std::max(width * 0.85f, 1.0f), max.y - inset), color);
    }
}

void drawBadge(ImDrawList* draw, const Theme& theme, ImVec2 pos, float size, ImU32 color, NodeIcon icon)
{
    const ImU32 ink = theme.canvasBg;
    const float line = std::max(size * 0.075f, 1.0f);
    // Tọa độ trong ô: 0..1 theo mỗi chiều.
    const auto at = [&](float x, float y) { return ImVec2(pos.x + x * size, pos.y + y * size); };
    const auto stroke = [&](ImVec2 a, ImVec2 b) { draw->AddLine(a, b, ink, line); };

    draw->AddRectFilled(pos, at(1, 1), color, size * 0.28f);

    switch (icon) {
    case NodeIcon::ReadFile:
    case NodeIcon::WriteFile: {
        // Trang giấy gấp góc, mũi tên đi ra (đọc) hoặc đi vào (ghi).
        const ImVec2 page[] = {at(0.18f, 0.16f), at(0.44f, 0.16f), at(0.62f, 0.34f), at(0.62f, 0.84f), at(0.18f, 0.84f)};
        draw->AddPolyline(page, 5, ink, line, ImDrawFlags_Closed);
        const ImVec2 fold[] = {at(0.44f, 0.16f), at(0.44f, 0.34f), at(0.62f, 0.34f)};
        draw->AddPolyline(fold, 3, ink, line);

        const float tail = icon == NodeIcon::ReadFile ? 0.36f : 0.88f;
        const float head = icon == NodeIcon::ReadFile ? 0.88f : 0.36f;
        const float back = icon == NodeIcon::ReadFile ? -0.13f : 0.13f;
        draw->AddRectFilled(at(0.54f, 0.50f), at(0.70f, 0.70f), color);  // cắt viền giấy cho mũi tên đi qua
        stroke(at(tail, 0.60f), at(head, 0.60f));
        const ImVec2 arrow[] = {at(head + back, 0.47f), at(head, 0.60f), at(head + back, 0.73f)};
        draw->AddPolyline(arrow, 3, ink, line);
        break;
    }
    case NodeIcon::Xor:
        draw->AddCircle(at(0.5f, 0.5f), size * 0.31f, ink, 0, line);
        stroke(at(0.5f, 0.19f), at(0.5f, 0.81f));
        stroke(at(0.19f, 0.5f), at(0.81f, 0.5f));
        break;
    case NodeIcon::Hex:
        // Lưới byte: ô đậm và nhạt xen kẽ.
        for (int i = 0; i < 9; ++i) {
            const float x = 0.17f + static_cast<float>(i % 3) * 0.235f;
            const float y = 0.17f + static_cast<float>(i / 3) * 0.235f;
            const bool strong = i == 0 || i == 2 || i == 4 || i == 5 || i == 6;
            draw->AddRectFilled(at(x, y), at(x + 0.185f, y + 0.185f), strong ? ink : withAlpha(ink, 100), size * 0.04f);
        }
        break;
    case NodeIcon::Random: {
        // Mặt xúc xắc năm chấm.
        draw->AddRect(at(0.18f, 0.18f), at(0.82f, 0.82f), ink, size * 0.14f, line);
        const ImVec2 dots[] = {at(0.35f, 0.35f), at(0.65f, 0.35f), at(0.5f, 0.5f), at(0.35f, 0.65f), at(0.65f, 0.65f)};
        for (const ImVec2 dot : dots)
            draw->AddCircleFilled(dot, size * 0.055f, ink);
        break;
    }
    case NodeIcon::Hash:
        // Dấu #
        stroke(at(0.42f, 0.18f), at(0.34f, 0.82f));
        stroke(at(0.66f, 0.18f), at(0.58f, 0.82f));
        stroke(at(0.22f, 0.38f), at(0.80f, 0.38f));
        stroke(at(0.20f, 0.62f), at(0.78f, 0.62f));
        break;
    case NodeIcon::Encrypt:
    case NodeIcon::Decrypt: {
        // Ổ khóa: đóng khi mã hóa, mở khi giải mã.
        const bool closed = icon == NodeIcon::Encrypt;
        draw->PathArcTo(at(0.5f, 0.36f), size * 0.17f, 3.14159f, 2 * 3.14159f);
        if (closed)
            draw->PathLineTo(at(0.67f, 0.48f));
        draw->PathStroke(ink, line);
        stroke(at(0.33f, 0.36f), at(0.33f, 0.48f));
        draw->AddRectFilled(at(0.22f, 0.47f), at(0.78f, 0.83f), ink, size * 0.07f);
        draw->AddCircleFilled(at(0.5f, 0.65f), size * 0.065f, color);
        break;
    }
    case NodeIcon::Keygen:
        // Chìa khóa dựng đứng với dấu cộng.
        draw->AddCircle(at(0.36f, 0.32f), size * 0.15f, ink, 0, line);
        stroke(at(0.36f, 0.47f), at(0.36f, 0.86f));
        stroke(at(0.36f, 0.70f), at(0.50f, 0.70f));
        stroke(at(0.36f, 0.84f), at(0.50f, 0.84f));
        stroke(at(0.74f, 0.18f), at(0.74f, 0.46f));
        stroke(at(0.60f, 0.32f), at(0.88f, 0.32f));
        break;
    case NodeIcon::Sign: {
        // Bút ký trên một dòng kẻ.
        const ImVec2 pen[] = {at(0.28f, 0.70f), at(0.32f, 0.54f), at(0.68f, 0.18f), at(0.80f, 0.30f), at(0.44f, 0.66f)};
        draw->AddPolyline(pen, 5, ink, line, ImDrawFlags_Closed);
        stroke(at(0.20f, 0.84f), at(0.80f, 0.84f));
        break;
    }
    case NodeIcon::Verify: {
        // Dấu kiểm trong khiên.
        const ImVec2 shield[] = {at(0.5f, 0.14f), at(0.80f, 0.25f), at(0.77f, 0.58f), at(0.5f, 0.87f), at(0.23f, 0.58f),
                                 at(0.20f, 0.25f)};
        draw->AddPolyline(shield, 6, ink, line, ImDrawFlags_Closed);
        const ImVec2 tick[] = {at(0.36f, 0.48f), at(0.47f, 0.59f), at(0.65f, 0.37f)};
        draw->AddPolyline(tick, 3, ink, line * 1.2f);
        break;
    }
    case NodeIcon::KeyExchange:
        // Hai vòng lồng nhau: phần chung là khóa chung.
        draw->AddCircle(at(0.38f, 0.5f), size * 0.22f, ink, 0, line);
        draw->AddCircle(at(0.62f, 0.5f), size * 0.22f, ink, 0, line);
        draw->AddCircleFilled(at(0.5f, 0.5f), size * 0.06f, ink);
        break;
    case NodeIcon::Compare:
        // Dấu bằng có gạch chéo: bằng hay khác.
        draw->AddLine(at(0.20f, 0.40f), at(0.80f, 0.40f), ink, line * 1.3f);
        draw->AddLine(at(0.20f, 0.62f), at(0.80f, 0.62f), ink, line * 1.3f);
        stroke(at(0.64f, 0.20f), at(0.36f, 0.82f));
        break;
    case NodeIcon::Branch:
        // Một đường vào tách thành hai: một nhánh được chọn, một nhánh mờ.
        stroke(at(0.16f, 0.5f), at(0.42f, 0.5f));
        stroke(at(0.42f, 0.5f), at(0.70f, 0.27f));
        draw->AddLine(at(0.42f, 0.5f), at(0.70f, 0.73f), withAlpha(ink, 110), line);
        draw->AddCircleFilled(at(0.76f, 0.24f), size * 0.09f, ink);
        draw->AddCircleFilled(at(0.76f, 0.76f), size * 0.09f, withAlpha(ink, 110));
        break;
    case NodeIcon::Select:
        // Công tắc gạt: hai đầu vào, một đầu được nối ra.
        draw->AddCircleFilled(at(0.24f, 0.27f), size * 0.09f, ink);
        draw->AddCircleFilled(at(0.24f, 0.73f), size * 0.09f, withAlpha(ink, 110));
        stroke(at(0.24f, 0.27f), at(0.62f, 0.5f));
        stroke(at(0.62f, 0.5f), at(0.86f, 0.5f));
        break;
    case NodeIcon::Check: {
        // Danh sách kiểm: dấu kiểm bên cạnh hai dòng.
        const ImVec2 tick[] = {at(0.16f, 0.34f), at(0.27f, 0.46f), at(0.45f, 0.22f)};
        draw->AddPolyline(tick, 3, ink, line * 1.2f);
        stroke(at(0.56f, 0.36f), at(0.84f, 0.36f));
        stroke(at(0.20f, 0.70f), at(0.84f, 0.70f));
        break;
    }
    case NodeIcon::Or: {
        // Cổng OR: lưng cong, đầu nhọn.
        const ImVec2 back = at(0.22f, 0.24f);
        const ImVec2 tip = at(0.78f, 0.5f);
        const ImVec2 foot = at(0.22f, 0.76f);
        draw->PathLineTo(back);
        draw->PathBezierQuadraticCurveTo(at(0.60f, 0.24f), tip);
        draw->PathBezierQuadraticCurveTo(at(0.60f, 0.76f), foot);
        draw->PathBezierQuadraticCurveTo(at(0.40f, 0.5f), back);
        draw->PathStroke(ink, line);
        stroke(at(0.10f, 0.38f), at(0.28f, 0.38f));
        stroke(at(0.10f, 0.62f), at(0.28f, 0.62f));
        stroke(tip, at(0.92f, 0.5f));
        break;
    }
    case NodeIcon::Not: {
        // Cổng NOT: tam giác và vòng tròn nhỏ.
        const ImVec2 triangle[] = {at(0.24f, 0.24f), at(0.66f, 0.5f), at(0.24f, 0.76f)};
        draw->AddPolyline(triangle, 3, ink, line, ImDrawFlags_Closed);
        draw->AddCircle(at(0.74f, 0.5f), size * 0.07f, ink, 0, line);
        stroke(at(0.10f, 0.5f), at(0.24f, 0.5f));
        stroke(at(0.82f, 0.5f), at(0.92f, 0.5f));
        break;
    }
    case NodeIcon::Shift:
        // Hai mũi tên ngược chiều.
        stroke(at(0.16f, 0.34f), at(0.84f, 0.34f));
        stroke(at(0.16f, 0.34f), at(0.30f, 0.20f));
        stroke(at(0.16f, 0.34f), at(0.30f, 0.48f));
        stroke(at(0.16f, 0.68f), at(0.84f, 0.68f));
        stroke(at(0.84f, 0.68f), at(0.70f, 0.54f));
        stroke(at(0.84f, 0.68f), at(0.70f, 0.82f));
        break;
    case NodeIcon::And: {
        // Cổng AND.
        const ImVec2 center = at(0.48f, 0.5f);
        draw->PathLineTo(at(0.28f, 0.24f));
        draw->PathArcTo(center, size * 0.26f, -1.5708f, 1.5708f);
        draw->PathLineTo(at(0.28f, 0.76f));
        draw->PathStroke(ink, line, ImDrawFlags_Closed);
        stroke(at(0.12f, 0.38f), at(0.28f, 0.38f));
        stroke(at(0.12f, 0.62f), at(0.28f, 0.62f));
        stroke(at(0.74f, 0.5f), at(0.90f, 0.5f));
        break;
    }
    case NodeIcon::Concat:
        // Hai khối ghép sát nhau, dấu cộng ở trên.
        draw->AddRectFilled(at(0.16f, 0.50f), at(0.48f, 0.80f), ink, size * 0.05f);
        draw->AddRect(at(0.52f, 0.50f), at(0.84f, 0.80f), ink, size * 0.05f, line);
        stroke(at(0.5f, 0.14f), at(0.5f, 0.40f));
        stroke(at(0.37f, 0.27f), at(0.63f, 0.27f));
        break;
    case NodeIcon::Slice:
        // Một dải dữ liệu, đoạn giữa được cắt ra.
        draw->AddRectFilled(at(0.12f, 0.36f), at(0.30f, 0.64f), withAlpha(ink, 100), size * 0.04f);
        draw->AddRectFilled(at(0.39f, 0.30f), at(0.61f, 0.70f), ink, size * 0.04f);
        draw->AddRectFilled(at(0.70f, 0.36f), at(0.88f, 0.64f), withAlpha(ink, 100), size * 0.04f);
        stroke(at(0.345f, 0.16f), at(0.345f, 0.84f));
        stroke(at(0.655f, 0.16f), at(0.655f, 0.84f));
        break;
    case NodeIcon::Group:
        // Hai node trong một khung.
        draw->AddRect(at(0.14f, 0.18f), at(0.86f, 0.82f), ink, size * 0.10f, line);
        draw->AddRectFilled(at(0.26f, 0.38f), at(0.44f, 0.62f), ink, size * 0.04f);
        draw->AddRectFilled(at(0.56f, 0.38f), at(0.74f, 0.62f), ink, size * 0.04f);
        stroke(at(0.44f, 0.5f), at(0.56f, 0.5f));
        break;
    case NodeIcon::GroupInputs:
    case NodeIcon::GroupOutputs: {
        // Mũi tên đi vào hoặc đi ra khỏi khung.
        const bool in = icon == NodeIcon::GroupInputs;
        const float wall = in ? 0.80f : 0.20f;
        const float lip = in ? 0.56f : 0.44f;
        const ImVec2 frame[] = {at(lip, 0.20f), at(wall, 0.20f), at(wall, 0.80f), at(lip, 0.80f)};
        draw->AddPolyline(frame, 4, ink, line);
        const float head = in ? 0.62f : 0.88f;
        stroke(at(head - 0.48f, 0.5f), at(head, 0.5f));
        const ImVec2 arrow[] = {at(head - 0.14f, 0.36f), at(head, 0.5f), at(head - 0.14f, 0.64f)};
        draw->AddPolyline(arrow, 3, ink, line);
        break;
    }
    case NodeIcon::Unpack:
        // Một khối tách thành ba trường dài ngắn khác nhau.
        draw->AddRectFilled(at(0.14f, 0.22f), at(0.34f, 0.78f), ink, size * 0.05f);
        for (const float y : {0.22f, 0.44f, 0.66f}) {
            const float width = y < 0.3f ? 0.20f : y < 0.5f ? 0.36f : 0.28f;
            draw->AddRect(at(0.48f, y), at(0.48f + width, y + 0.13f), ink, size * 0.03f, line);
        }
        break;
    case NodeIcon::Pack:
        // Ngược với Unpack: ba trường gộp thành một khối.
        for (const float y : {0.22f, 0.44f, 0.66f}) {
            const float width = y < 0.3f ? 0.20f : y < 0.5f ? 0.36f : 0.28f;
            draw->AddRect(at(0.52f - width, y), at(0.52f, y + 0.13f), ink, size * 0.03f, line);
        }
        draw->AddRectFilled(at(0.66f, 0.22f), at(0.86f, 0.78f), ink, size * 0.05f);
        break;
    case NodeIcon::Pad:
    case NodeIcon::Unpad: {
        // Một khối: phần dữ liệu đặc, phần đệm rỗng, dấu cộng hoặc trừ ở trên.
        draw->AddRectFilled(at(0.14f, 0.48f), at(0.54f, 0.82f), ink, size * 0.05f);
        draw->AddRect(at(0.60f, 0.48f), at(0.86f, 0.82f), ink, size * 0.05f, line);
        stroke(at(0.61f, 0.26f), at(0.85f, 0.26f));
        if (icon == NodeIcon::Pad)
            stroke(at(0.73f, 0.14f), at(0.73f, 0.38f));
        break;
    }
    case NodeIcon::Note: {
        // Tờ giấy gấp góc với ba dòng chữ.
        const ImVec2 paper[] = {at(0.20f, 0.14f), at(0.80f, 0.14f), at(0.80f, 0.64f), at(0.58f, 0.86f), at(0.20f, 0.86f)};
        draw->AddPolyline(paper, 5, ink, line, ImDrawFlags_Closed);
        const ImVec2 fold[] = {at(0.58f, 0.86f), at(0.58f, 0.64f), at(0.80f, 0.64f)};
        draw->AddPolyline(fold, 3, ink, line);
        stroke(at(0.32f, 0.32f), at(0.68f, 0.32f));
        stroke(at(0.32f, 0.47f), at(0.68f, 0.47f));
        stroke(at(0.32f, 0.62f), at(0.46f, 0.62f));
        break;
    }
    case NodeIcon::Math:
        // Bốn phép tính.
        stroke(at(0.14f, 0.28f), at(0.42f, 0.28f));
        stroke(at(0.28f, 0.14f), at(0.28f, 0.42f));
        stroke(at(0.60f, 0.28f), at(0.86f, 0.28f));
        stroke(at(0.18f, 0.62f), at(0.38f, 0.82f));
        stroke(at(0.38f, 0.62f), at(0.18f, 0.82f));
        stroke(at(0.60f, 0.72f), at(0.86f, 0.72f));
        draw->AddCircleFilled(at(0.73f, 0.60f), size * 0.045f, ink);
        draw->AddCircleFilled(at(0.73f, 0.84f), size * 0.045f, ink);
        break;
    case NodeIcon::NumberToText:
        // Số 1, mũi tên và chữ T.
        stroke(at(0.10f, 0.36f), at(0.21f, 0.26f));
        stroke(at(0.21f, 0.26f), at(0.21f, 0.74f));
        stroke(at(0.32f, 0.5f), at(0.52f, 0.5f));
        stroke(at(0.44f, 0.41f), at(0.52f, 0.5f));
        stroke(at(0.44f, 0.59f), at(0.52f, 0.5f));
        stroke(at(0.62f, 0.28f), at(0.92f, 0.28f));
        stroke(at(0.77f, 0.28f), at(0.77f, 0.74f));
        break;
    case NodeIcon::PreviousRound:
        // Mũi tên vòng ngược về bên trái.
        stroke(at(0.14f, 0.34f), at(0.62f, 0.34f));
        draw->PathArcTo(at(0.62f, 0.55f), size * 0.21f, -1.571f, 1.571f);
        draw->PathStroke(ink, line);
        stroke(at(0.62f, 0.76f), at(0.34f, 0.76f));
        stroke(at(0.14f, 0.34f), at(0.32f, 0.17f));
        stroke(at(0.14f, 0.34f), at(0.32f, 0.51f));
        break;
    case NodeIcon::RoundNumber:
        // Vòng tròn có mũi tên, ở giữa là dấu đếm.
        draw->PathArcTo(at(0.5f, 0.5f), size * 0.36f, -0.94f, 4.4f);
        draw->PathStroke(ink, line);
        stroke(at(0.71f, 0.21f), at(0.71f, 0.42f));
        stroke(at(0.71f, 0.21f), at(0.92f, 0.21f));
        for (const float x : {0.38f, 0.5f, 0.62f})
            stroke(at(x, 0.40f), at(x, 0.62f));
        break;
    case NodeIcon::FlipBits:
        // Ba bit, bit giữa đổi khác và có mũi tên chỉ vào.
        draw->AddRect(at(0.10f, 0.54f), at(0.32f, 0.82f), ink, 0.0f, line);
        draw->AddRectFilled(at(0.39f, 0.54f), at(0.61f, 0.82f), ink);
        draw->AddRect(at(0.68f, 0.54f), at(0.90f, 0.82f), ink, 0.0f, line);
        stroke(at(0.50f, 0.14f), at(0.50f, 0.42f));
        stroke(at(0.38f, 0.30f), at(0.50f, 0.42f));
        stroke(at(0.62f, 0.30f), at(0.50f, 0.42f));
        break;
    case NodeIcon::State: {
        // Ma trận: hai dấu ngoặc vuông quanh bốn phần tử.
        const ImVec2 left[] = {at(0.34f, 0.18f), at(0.20f, 0.18f), at(0.20f, 0.82f), at(0.34f, 0.82f)};
        const ImVec2 right[] = {at(0.66f, 0.18f), at(0.80f, 0.18f), at(0.80f, 0.82f), at(0.66f, 0.82f)};
        draw->AddPolyline(left, 4, ink, line);
        draw->AddPolyline(right, 4, ink, line);
        for (const ImVec2 dot : {at(0.40f, 0.38f), at(0.60f, 0.38f), at(0.40f, 0.62f), at(0.60f, 0.62f)})
            draw->AddCircleFilled(dot, size * 0.06f, ink);
        break;
    }
    case NodeIcon::Function:
        // Ký hiệu của code: </>.
        stroke(at(0.30f, 0.28f), at(0.10f, 0.50f));
        stroke(at(0.10f, 0.50f), at(0.30f, 0.72f));
        stroke(at(0.70f, 0.28f), at(0.90f, 0.50f));
        stroke(at(0.90f, 0.50f), at(0.70f, 0.72f));
        stroke(at(0.58f, 0.20f), at(0.42f, 0.80f));
        break;
    case NodeIcon::SBox: {
        // Bảng tra: lưới 3x3 có một ô đặc.
        draw->AddRect(at(0.16f, 0.16f), at(0.84f, 0.84f), ink, 0.0f, line);
        for (const float t : {0.387f, 0.613f}) {
            stroke(at(t, 0.16f), at(t, 0.84f));
            stroke(at(0.16f, t), at(0.84f, t));
        }
        draw->AddRectFilled(at(0.387f, 0.387f), at(0.613f, 0.613f), ink);
        break;
    }
    case NodeIcon::Permutation:
        // Ba đường đổi chỗ cho nhau.
        stroke(at(0.14f, 0.22f), at(0.86f, 0.50f));
        stroke(at(0.14f, 0.50f), at(0.86f, 0.78f));
        stroke(at(0.14f, 0.78f), at(0.86f, 0.22f));
        for (const float y : {0.22f, 0.50f, 0.78f}) {
            draw->AddCircleFilled(at(0.14f, y), size * 0.07f, ink);
            draw->AddCircleFilled(at(0.86f, y), size * 0.07f, ink);
        }
        break;
    case NodeIcon::CheckDecryption: {
        // Đi rồi quay về, ở giữa là dấu kiểm.
        stroke(at(0.12f, 0.22f), at(0.86f, 0.22f));
        stroke(at(0.86f, 0.22f), at(0.72f, 0.10f));
        stroke(at(0.88f, 0.80f), at(0.14f, 0.80f));
        stroke(at(0.14f, 0.80f), at(0.28f, 0.92f));
        const ImVec2 tick[] = {at(0.34f, 0.50f), at(0.46f, 0.62f), at(0.68f, 0.38f)};
        draw->AddPolyline(tick, 3, ink, line * 1.2f);
        break;
    }
    case NodeIcon::Diffusion:
        // Một bit lan ra nhiều bit.
        draw->AddCircleFilled(at(0.18f, 0.50f), size * 0.10f, ink);
        for (const float y : {0.16f, 0.39f, 0.61f, 0.84f}) {
            stroke(at(0.18f, 0.50f), at(0.80f, y));
            draw->AddCircleFilled(at(0.82f, y), size * 0.07f, ink);
        }
        break;
    case NodeIcon::Differential:
        // Chữ Δ: một hiệu đi vào.
        stroke(at(0.50f, 0.18f), at(0.16f, 0.82f));
        stroke(at(0.16f, 0.82f), at(0.84f, 0.82f));
        stroke(at(0.84f, 0.82f), at(0.50f, 0.18f));
        break;
    case NodeIcon::Linear:
        // Đường thẳng giữa các điểm lệch về một phía.
        stroke(at(0.14f, 0.80f), at(0.86f, 0.20f));
        for (const auto& [x, y] : {std::pair(0.28f, 0.58f), std::pair(0.50f, 0.42f), std::pair(0.70f, 0.30f), std::pair(0.40f, 0.74f)})
            draw->AddCircleFilled(at(x, y), size * 0.07f, ink);
        break;
    case NodeIcon::LastRound:
        // Chìa khóa: vòng tròn và thân có răng.
        draw->AddCircle(at(0.30f, 0.50f), size * 0.17f, ink, 0, line);
        stroke(at(0.47f, 0.50f), at(0.88f, 0.50f));
        stroke(at(0.74f, 0.50f), at(0.74f, 0.66f));
        stroke(at(0.86f, 0.50f), at(0.86f, 0.66f));
        break;
    case NodeIcon::Integral:
        // Dấu tổng: mọi giá trị cộng lại.
        stroke(at(0.78f, 0.18f), at(0.22f, 0.18f));
        stroke(at(0.22f, 0.18f), at(0.55f, 0.50f));
        stroke(at(0.55f, 0.50f), at(0.22f, 0.82f));
        stroke(at(0.22f, 0.82f), at(0.78f, 0.82f));
        break;
    case NodeIcon::Matrix:
        // Hai ngoặc vuông quanh lưới 2x2.
        stroke(at(0.24f, 0.18f), at(0.16f, 0.18f));
        stroke(at(0.16f, 0.18f), at(0.16f, 0.82f));
        stroke(at(0.16f, 0.82f), at(0.24f, 0.82f));
        stroke(at(0.76f, 0.18f), at(0.84f, 0.18f));
        stroke(at(0.84f, 0.18f), at(0.84f, 0.82f));
        stroke(at(0.84f, 0.82f), at(0.76f, 0.82f));
        for (const float x : {0.37f, 0.63f})
            for (const float y : {0.35f, 0.65f})
                draw->AddCircleFilled(at(x, y), size * 0.07f, ink);
        break;
    case NodeIcon::ActiveSboxes:
        // Lưới 3x3, vài ô tô đặc là S-box hoạt động.
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c) {
                const ImVec2 min = at(0.16f + 0.25f * static_cast<float>(c), 0.16f + 0.25f * static_cast<float>(r));
                const ImVec2 max(min.x + size * 0.18f, min.y + size * 0.18f);
                if ((r + c) % 3 == 0)
                    draw->AddRectFilled(min, max, ink, size * 0.03f);
                else
                    draw->AddRect(min, max, ink, size * 0.03f, 0, line * 0.6f);
            }
        break;
    case NodeIcon::Patch:
        // Miếng băng dán chéo: hai đầu đặc, giữa rỗng.
        draw->AddLine(at(0.18f, 0.82f), at(0.38f, 0.62f), ink, size * 0.34f);
        draw->AddLine(at(0.62f, 0.38f), at(0.82f, 0.18f), ink, size * 0.34f);
        stroke(at(0.28f, 0.50f), at(0.50f, 0.28f));
        stroke(at(0.50f, 0.72f), at(0.72f, 0.50f));
        break;
    case NodeIcon::XorCrack:
        // Kính lúp soi dấu XOR.
        draw->AddCircle(at(0.42f, 0.42f), size * 0.28f, ink, 0, line);
        stroke(at(0.63f, 0.63f), at(0.86f, 0.86f));
        stroke(at(0.42f, 0.28f), at(0.42f, 0.56f));
        stroke(at(0.28f, 0.42f), at(0.56f, 0.42f));
        break;
    case NodeIcon::CribDrag:
        // Một từ trượt dọc theo dòng dữ liệu.
        stroke(at(0.12f, 0.72f), at(0.88f, 0.72f));
        draw->AddRectFilled(at(0.14f, 0.32f), at(0.50f, 0.56f), ink, size * 0.05f);
        stroke(at(0.60f, 0.44f), at(0.86f, 0.44f));
        stroke(at(0.74f, 0.32f), at(0.86f, 0.44f));
        stroke(at(0.74f, 0.56f), at(0.86f, 0.44f));
        break;
    case NodeIcon::Analyze:
        // Biểu đồ cột trên một trục.
        draw->AddRectFilled(at(0.18f, 0.50f), at(0.32f, 0.76f), ink);
        draw->AddRectFilled(at(0.43f, 0.18f), at(0.57f, 0.76f), ink);
        draw->AddRectFilled(at(0.68f, 0.36f), at(0.82f, 0.76f), ink);
        stroke(at(0.12f, 0.85f), at(0.88f, 0.85f));
        break;
    case NodeIcon::Find:
        // Kính lúp.
        draw->AddCircle(at(0.42f, 0.42f), size * 0.24f, ink, 0, line * 1.2f);
        draw->AddLine(at(0.60f, 0.60f), at(0.84f, 0.84f), ink, line * 1.8f);
        break;
    case NodeIcon::Detect: {
        // Dấu hỏi trong khung ngắm.
        for (const float x : {0.16f, 0.84f})
            for (const float y : {0.16f, 0.84f}) {
                const float dx = x < 0.5f ? 0.16f : -0.16f;
                const float dy = y < 0.5f ? 0.16f : -0.16f;
                stroke(at(x, y), at(x + dx, y));
                stroke(at(x, y), at(x, y + dy));
            }
        const ImVec2 hook[] = {at(0.38f, 0.40f), at(0.40f, 0.32f), at(0.50f, 0.28f), at(0.60f, 0.32f),
                               at(0.62f, 0.40f), at(0.58f, 0.47f), at(0.50f, 0.52f), at(0.50f, 0.60f)};
        draw->AddPolyline(hook, 8, ink, line * 1.2f);
        draw->AddCircleFilled(at(0.5f, 0.71f), line * 0.9f, ink);
        break;
    }
    case NodeIcon::Randomness: {
        // Đường nhiễu lên xuống thất thường.
        const ImVec2 noise[] = {at(0.14f, 0.54f), at(0.24f, 0.30f), at(0.33f, 0.66f), at(0.43f, 0.20f), at(0.52f, 0.80f),
                                at(0.62f, 0.38f), at(0.70f, 0.60f), at(0.78f, 0.26f), at(0.86f, 0.50f)};
        draw->AddPolyline(noise, 9, ink, line);
        break;
    }
    case NodeIcon::Strings:
        // Chữ nằm giữa những byte không đọc được.
        for (const float x : {0.16f, 0.40f, 0.64f}) {
            draw->AddRectFilled(at(x, 0.16f), at(x + 0.16f, 0.26f), withAlpha(ink, 110));
            draw->AddRectFilled(at(x, 0.76f), at(x + 0.16f, 0.86f), withAlpha(ink, 110));
        }
        stroke(at(0.16f, 0.42f), at(0.84f, 0.42f));
        stroke(at(0.16f, 0.60f), at(0.62f, 0.60f));
        break;
    case NodeIcon::Length:
        // Thước kẻ.
        draw->AddRect(at(0.10f, 0.32f), at(0.90f, 0.68f), ink, size * 0.05f, line);
        for (const float x : {0.26f, 0.42f, 0.58f, 0.74f})
            stroke(at(x, 0.32f), at(x, x == 0.42f || x == 0.74f ? 0.54f : 0.46f));
        break;
    case NodeIcon::Kdf: {
        // Phễu: một bí mật đi vào, một chìa khóa đi ra.
        const ImVec2 funnel[] = {at(0.16f, 0.16f), at(0.84f, 0.16f), at(0.57f, 0.46f), at(0.43f, 0.46f)};
        draw->AddPolyline(funnel, 4, ink, line, ImDrawFlags_Closed);
        draw->AddCircle(at(0.32f, 0.72f), size * 0.12f, ink, 0, line);
        stroke(at(0.44f, 0.72f), at(0.84f, 0.72f));
        stroke(at(0.68f, 0.72f), at(0.68f, 0.86f));
        stroke(at(0.82f, 0.72f), at(0.82f, 0.86f));
        break;
    }
    case NodeIcon::Encode:
    case NodeIcon::Decode: {
        // Khối byte ở trên, chữ A ở dưới, mũi tên chỉ chiều chuyển.
        for (const float x : {0.14f, 0.32f, 0.50f})
            draw->AddRectFilled(at(x, 0.16f), at(x + 0.13f, 0.38f), ink, size * 0.03f);
        const ImVec2 letter[] = {at(0.16f, 0.86f), at(0.32f, 0.50f), at(0.48f, 0.86f)};
        draw->AddPolyline(letter, 3, ink, line * 1.2f);
        stroke(at(0.23f, 0.74f), at(0.41f, 0.74f));
        const bool down = icon == NodeIcon::Encode;
        const float head = down ? 0.80f : 0.26f;
        const float back = down ? -0.14f : 0.14f;
        stroke(at(0.78f, 0.26f), at(0.78f, 0.80f));
        const ImVec2 arrow[] = {at(0.66f, head + back), at(0.78f, head), at(0.90f, head + back)};
        draw->AddPolyline(arrow, 3, ink, line);
        break;
    }
    case NodeIcon::NumberToBytes:
    case NodeIcon::BytesToNumber: {
        // Số 1 và một khối byte, mũi tên chỉ chiều chuyển.
        const ImVec2 one[] = {at(0.13f, 0.36f), at(0.25f, 0.26f), at(0.25f, 0.74f)};
        draw->AddPolyline(one, 3, ink, line * 1.2f);
        draw->AddRectFilled(at(0.68f, 0.34f), at(0.88f, 0.66f), ink, size * 0.04f);
        const bool right = icon == NodeIcon::NumberToBytes;
        const float head = right ? 0.60f : 0.36f;
        const float back = right ? -0.10f : 0.10f;
        stroke(at(0.36f, 0.5f), at(0.60f, 0.5f));
        const ImVec2 arrow[] = {at(head + back, 0.40f), at(head, 0.5f), at(head + back, 0.60f)};
        draw->AddPolyline(arrow, 3, ink, line);
        break;
    }
    case NodeIcon::Hmac:
        // Chìa khóa: hash có kèm key.
        draw->AddCircle(at(0.32f, 0.5f), size * 0.16f, ink, 0, line);
        stroke(at(0.48f, 0.5f), at(0.86f, 0.5f));
        stroke(at(0.70f, 0.5f), at(0.70f, 0.66f));
        stroke(at(0.84f, 0.5f), at(0.84f, 0.66f));
        break;
    case NodeIcon::Text: {
        const ImVec2 top[] = {at(0.23f, 0.34f), at(0.23f, 0.22f), at(0.77f, 0.22f), at(0.77f, 0.34f)};
        draw->AddPolyline(top, 4, ink, line * 1.3f);
        draw->AddLine(at(0.5f, 0.22f), at(0.5f, 0.79f), ink, line * 1.3f);
        draw->AddLine(at(0.39f, 0.79f), at(0.61f, 0.79f), ink, line * 1.3f);
        break;
    }
    }
}

std::string timeText(double milliseconds)
{
    char text[32];
    if (milliseconds >= 1000)
        std::snprintf(text, sizeof text, "%.1f s", milliseconds / 1000);
    else
        std::snprintf(text, sizeof text, milliseconds < 10 ? "%.1f ms" : "%.0f ms", milliseconds);
    return text;
}

bool toggleSwitch(const char* label, bool* value)
{
    const float height = ImGui::GetFrameHeight();
    const float knob = height * 0.72f;
    const float width = knob * 1.8f;
    const float rowWidth = ImGui::GetContentRegionAvail().x;
    const ImVec2 pos = ImGui::GetCursorScreenPos();

    const bool clicked = ImGui::InvisibleButton(label, ImVec2(rowWidth, height));
    if (clicked)
        *value = !*value;

    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddText(ImVec2(pos.x, pos.y + (height - ImGui::GetFontSize()) * 0.5f), ImGui::GetColorU32(ImGuiCol_Text),
                  label);
    const ImVec2 min(pos.x + rowWidth - width, pos.y + (height - knob) * 0.5f);
    const float radius = knob * 0.5f;
    draw->AddRectFilled(min, ImVec2(min.x + width, min.y + knob),
                        ImGui::GetColorU32(*value ? ImGuiCol_CheckMark : ImGuiCol_Border), radius);
    draw->AddCircleFilled(ImVec2(*value ? min.x + width - radius : min.x + radius, min.y + radius), radius * 0.75f,
                          IM_COL32_WHITE);
    return clicked;
}

bool textBox(const char* label, std::string* text, ImVec2 size, bool readOnly)
{
    // Rời ô rồi thì ImGui vẫn nhớ con trỏ và độ dài cũ. Khi bề rộng ô đổi, nó dùng lại chúng với text hiện tại
    // và đọc quá cuối nếu text đã ngắn đi. Bỏ trạng thái đó khi ô không được nhập.
    const ImGuiID id = ImGui::GetID(label);
    if (ImGuiInputTextState* state = ImGui::GetInputTextState(id); state != nullptr && ImGui::GetActiveID() != id)
        state->ID = 0;
    return ImGui::InputTextMultiline(label, text, size, ImGuiInputTextFlags_WordWrap | (readOnly ? ImGuiInputTextFlags_ReadOnly : 0));
}
