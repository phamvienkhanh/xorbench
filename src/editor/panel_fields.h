#pragma once

#include <string>

#include "core/value.h"
#include "editor/theme.h"

// Các phần nhỏ dùng chung trong panel thuộc tính.

// Tiêu đề nhỏ của một nhóm trong panel.
void sectionLabel(const char* text);

// Tên port bên trái, nhãn kiểu dữ liệu (màu của port) bên phải, kèm ghi chú nếu có.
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
