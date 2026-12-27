#pragma once

#include <filesystem>
#include <string>

// Những đoạn code được phép chạy trên máy này, nhận ra bằng Node::codeKey(). Code viết trong app thì được phép luôn,
// code của project lạ thì phải hỏi. Đây là câu hỏi xác nhận, không phải lớp bảo vệ. Gọi được từ nhiều luồng.

void trustCode(const std::string& key);
bool codeTrusted(const std::string& key);

// Đọc danh sách đã lưu, và từ đây ghi thêm vào file này. File chưa có thì tạo khi cần.
void keepTrusted(const std::filesystem::path& file);
