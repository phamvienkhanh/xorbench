#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "core/value.h"

// Log xác suất của từng byte trong text tiếng Anh.
const std::array<double, 256>& textModel();

// Hai text cùng dài, chỉ biết XOR của chúng: biết một byte của text này thì ra byte cùng chỗ của text kia.

// Những vị trí mà nếu một text có `guess` ở đó thì text kia đọc được, giống tiếng Anh nhất đứng đầu.
struct CribHits {
    std::vector<std::size_t> at;  // tối đa `limit` chỗ
    std::size_t count = 0;        // tổng số
};
CribHits dragCrib(const Bytes& xored, const Bytes& guess, std::size_t limit);

// Các byte đã đoán của text 1. Ngắn hơn dữ liệu cũng được: phần còn lại là chưa biết.
using CribNotes = std::vector<std::optional<std::uint8_t>>;
CribNotes readCribNotes(const Bytes& stored);
Bytes writeCribNotes(const CribNotes& notes);

// Byte ở vị trí `at` của text 1, hoặc của text 2 nếu `second`. Không có nếu chưa đoán.
std::optional<std::uint8_t> cribByte(const Bytes& xored, const CribNotes& notes, std::size_t at, bool second);

// Ghi một byte đã đoán, hoặc xóa nó. at phải nằm trong dữ liệu.
void setCribByte(const Bytes& xored, CribNotes& notes, std::size_t at, bool second, std::optional<std::uint8_t> byte);
