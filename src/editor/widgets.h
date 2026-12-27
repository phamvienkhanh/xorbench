#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "core/registry.h"
#include "core/state.h"
#include "core/value.h"
#include "editor/hex_edit.h"
#include "editor/theme.h"
#include "imgui.h"

// Số byte trên một hàng của lưới hex; lưới trong panel rộng có nhiều hơn.
inline constexpr int hexColumns = 8;

// Vẽ `rows` hàng lưới hex bắt đầu từ byte `first`. Ô không có dữ liệu để trống.
// cellWidth tính bằng pixel màn hình. cursor = nullptr nếu không ô nào đang được nhập.
void drawHexRows(ImDrawList* draw, const Theme& theme, ImVec2 origin, float cellWidth, float scale, const Bytes& data,
                 std::size_t first, int rows, const HexCursor* cursor, bool enabled, int columns = hexColumns);

// Chỉ số byte của ô nằm dưới chuột, nếu có.
std::optional<std::size_t> hexCellAt(const Theme& theme, ImVec2 mouse, ImVec2 origin, float cellWidth,
                                     float scale, std::size_t first, int rows, int columns = hexColumns);

// Lưới các phần tử của state. Ma trận giữ đúng số cột, mảng một chiều tự xuống dòng cho vừa bề ngang.
struct StateGrid {
    int columns;
    int rows;
    float cellWidth;
    float labelWidth;  // cột ghi số hàng, hoặc chỉ số đầu dòng của mảng; 0 = không có
};
// Bề ngang nhỏ nhất của một ô, chưa nhân cỡ.
float stateCellWidth(const Theme& theme, const StateShape& shape);
StateGrid stateGrid(const Theme& theme, const StateShape& shape, float width, float scale, bool labels);
// Vẽ các hàng [first, first + rows). origin là góc trên bên trái, tính cả cột ghi số hàng.
void drawStateRows(ImDrawList* draw, const Theme& theme, const StateShape& shape, const Bytes& data, const StateGrid& grid, ImVec2 origin,
                   int first, int rows, const HexCursor* cursor, bool enabled, float scale);
// Ô nằm dưới chuột, theo thứ tự hiển thị.
std::optional<std::size_t> stateCellAt(const Theme& theme, const StateShape& shape, const StateGrid& grid, ImVec2 origin, int first, int rows,
                                       ImVec2 mouse, float scale);

// Cắt bớt đầu chuỗi (thêm "...") cho vừa chiều rộng; dùng cho đường dẫn.
std::string ellipsizeStart(const std::string& text, float fontSize, float width);

// Ngắt dòng theo chiều rộng, tối đa maxLines dòng; còn thừa thì dòng cuối kết thúc bằng "...".
std::vector<std::string> wrapLines(const std::string& text, float fontSize, float width, int maxLines);

// Tìm không phân biệt hoa thường; dùng cho các ô tìm kiếm node.
bool containsIgnoreCase(const std::string& text, const std::string& part);

// Mũi tên của một mục đóng mở được, tâm ở c.
void drawArrow(ImDrawList* draw, ImVec2 c, bool open, ImU32 color, float scale);

// Màu của một giá trị Bool: đúng, sai hoặc chưa có kết quả.
// Chữ và màu của một giá trị ngắn (true/false hoặc số).
std::string shortText(ValueType type, const Bytes& value);
ImU32 shortColor(const Theme& theme, ValueType type, const Bytes& value);
// Phần đầu của một giá trị bất kỳ, trên một dòng.
std::string lineText(const Bytes& data, ValueType type);
ImU32 markColor(const Theme& theme, int color);

// Biểu đồ cột của 256 giá trị byte, gộp thành `columns` cột (ước của 256).
void drawByteChart(ImDrawList* draw, const Theme& theme, ImVec2 min, ImVec2 max, const std::vector<std::size_t>& counts,
                   int columns, ImU32 color, float rounding);

// Ô vuông màu với biểu tượng của node.
void drawBadge(ImDrawList* draw, const Theme& theme, ImVec2 pos, float size, ImU32 color, NodeIcon icon);

// Một hàng rộng hết panel: nhãn bên trái, công tắc bên phải.
std::string timeText(double milliseconds);  // "0.4 ms", "12 ms", "1.5 s"
bool toggleSwitch(const char* label, bool* value);

// Ô text nhiều dòng, tự xuống hàng. Dùng thay cho ImGui::InputTextMultiline().
bool textBox(const char* label, std::string* text, ImVec2 size, bool readOnly = false);
