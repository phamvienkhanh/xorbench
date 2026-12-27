#pragma once

#include <string>

// Một câu nói port dùng làm gì, theo tên của port; nullptr nếu tên đã đủ rõ (data, a, result...).
const char* portHelp(const std::string& name, bool input);
