#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include "core/value.h"

// State: mảng hoặc ma trận các phần tử cùng cỡ. Trên dây, giá trị State là vài byte ghi hình dạng rồi tới dữ liệu.

inline constexpr int maxStateSide = 256;        // số hàng, số cột
inline constexpr int maxStateElements = 4096;

struct StateShape {
    bool matrix = true;
    int rows = 4;  // mảng một chiều thì là độ dài
    int cols = 4;  // mảng một chiều thì là 1
    int bits = 8;  // của một phần tử: 1, 4, 8, 16, 32 hoặc 64
    bool little = false;     // little endian; phần tử dưới 1 byte thì phần tử đầu ở các bit thấp
    bool byColumns = false;  // đầy cột 0 rồi mới tới cột 1

    int size() const { return rows * cols; }
    std::size_t bytes() const { return static_cast<std::size_t>(size() * bits / 8); }
    int digits() const { return (bits + 3) / 4; }  // số chữ số hex của một phần tử
    // Ma trận hiện theo từng hàng. Ô thứ `cell` khi đọc như vậy là phần tử thứ mấy theo thứ tự byte.
    int elementOf(int cell) const { return byColumns ? cell % cols * rows + cell / cols : cell; }
    std::string text() const;  // "4x4, 8 bit" hoặc "16, 32 bit"

    bool operator==(const StateShape&) const = default;
};

// Thông báo lỗi nếu không dùng được hình dạng này, rỗng = được.
std::string shapeError(const StateShape& shape);

// data phải dài đúng shape.bytes().
Bytes makeState(const StateShape& shape, const Bytes& data);
// Không có nếu value rỗng hoặc không phải State.
std::optional<StateShape> shapeOf(const Bytes& value);
Bytes stateData(const Bytes& value);

// Phần tử thứ `element` theo thứ tự byte.
std::uint64_t stateElement(const StateShape& shape, const Bytes& data, int element);
void setStateElement(const StateShape& shape, Bytes& data, int element, std::uint64_t value);
// Viết bằng hex, đủ số chữ số.
std::string elementText(const StateShape& shape, const Bytes& data, int element);
