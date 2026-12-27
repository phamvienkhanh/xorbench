#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/value.h"

// Các phép tính để xem dữ liệu, không phụ thuộc giao diện.

// Hex người dùng gõ, có thể có khoảng trắng hoặc 0x ở đầu. Rỗng hoặc lẻ chữ số thì không có.
std::optional<Bytes> parseHex(const std::string& text);

// Vị trí người dùng gõ: thập phân, hoặc hex nếu có 0x ở đầu.
std::optional<std::size_t> parseOffset(const std::string& text);

// Vị trí mọi chỗ khớp, kể cả chồng lên nhau, tối đa `limit` chỗ.
std::vector<std::size_t> findAll(const Bytes& data, const Bytes& pattern, std::size_t limit);

// Các cách hiểu một đoạn byte: số nguyên và số thực LE/BE nếu dài 1, 2, 4, 8 byte, nhị phân nếu ngắn, và text.
std::vector<std::pair<std::string, std::string>> describe(const Bytes& bytes);

std::string hexText(const Bytes& bytes, const char* separator = "");
