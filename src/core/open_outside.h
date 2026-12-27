#pragma once

#include <filesystem>
#include <string>

// Mở file bằng lệnh này, ví dụ "code" hoặc "gnome-text-editor --new-window"; rỗng thì dùng app mặc định của máy.
// Không chờ chương trình đó đóng. Trả về lỗi, rỗng = đã mở.
std::string openOutside(const std::string& command, const std::filesystem::path& file);
