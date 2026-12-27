#pragma once

#include <string>

#include "core/node.h"
#include "editor/theme.h"

// Các phần nhỏ dùng chung trong panel thuộc tính.

// Lưới hex và ô text không thấp hơn mức này; nhiều quá thì panel cuộn.
inline constexpr float minFieldHeight = 60.0f;

// Tiêu đề nhỏ của một nhóm trong panel.
void sectionLabel(const char* text);

// Hàng có mũi tên để đóng mở, tên, và ghi chú sát mép phải nếu có. Trả về true khi được click.
// wide: rộng hết panel; không thì chỉ có mũi tên, để đặt thứ khác bên cạnh.
bool foldRow(const Theme& theme, const std::string& name, const char* note, ImU32 noteColor, bool open, bool wide, float scale);

// Input đã nối nhận được gì, ví dụ "connected, 16 bytes".
std::string linkedText(const InputPort& input, const Bytes& value);

// Tên port bên trái, kiểu dữ liệu hoặc ghi chú bên phải, theo màu của port.
void portLabel(const Theme& theme, const std::string& name, ValueType valueType, const char* note, float scale);

// Ô sửa tên port; để trống thì trở về tên mặc định. Chỉ có ghi chú, không có kiểu dữ liệu.
// Trả về true khi label đổi.
bool editableLabel(const Theme& theme, const std::string& name, ValueType type, const char* note, float scale,
                   std::string& label);

// Giá trị của một port Bool hoặc Number, trên một dòng.
void shortLine(const Theme& theme, ValueType type, const Bytes& value);

// Text chỉ để đọc. Dữ liệu có thể rất dài mà ô text phải xử lý lại toàn bộ ở mỗi frame, nên chỉ lấy phần đầu và
// ghi chú bằng một dòng, bớt vào height.
std::string longText(const Bytes& value, float& height);
