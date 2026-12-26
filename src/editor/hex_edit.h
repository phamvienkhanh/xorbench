#pragma once

#include <cstddef>

#include "core/value.h"

// Con trỏ trong lưới hex. index == data.size() là ô trống ở cuối (thêm byte mới).
struct HexCursor {
    std::size_t index = 0;
    int nibble = -1;  // ký tự thứ nhất đã gõ (0..15), -1 = chưa gõ
};

inline int hexDigit(unsigned int c)
{
    if (c >= '0' && c <= '9')
        return static_cast<int>(c - '0');
    if (c >= 'a' && c <= 'f')
        return static_cast<int>(c - 'a') + 10;
    if (c >= 'A' && c <= 'F')
        return static_cast<int>(c - 'A') + 10;
    return -1;
}

// Gõ một ký tự. Đủ hai ký tự thì ghi byte và sang ô kế. Trả về true nếu data đổi.
inline bool typeHex(Bytes& data, HexCursor& cursor, unsigned int c)
{
    const int digit = hexDigit(c);
    if (digit < 0)
        return false;
    if (cursor.index > data.size())
        cursor.index = data.size();
    if (cursor.nibble < 0) {
        cursor.nibble = digit;
        return false;
    }
    const auto byte = static_cast<std::uint8_t>(cursor.nibble * 16 + digit);
    if (cursor.index == data.size())
        data.push_back(byte);
    else
        data[cursor.index] = byte;
    ++cursor.index;
    cursor.nibble = -1;
    return true;
}

// Bỏ ký tự đang gõ dở; nếu không có thì xóa byte ở ô hiện tại (ô trống cuối: byte cuối)
// và lùi về ô trước. Trả về true nếu data đổi.
inline bool backspaceHex(Bytes& data, HexCursor& cursor)
{
    if (cursor.nibble >= 0) {
        cursor.nibble = -1;
        return false;
    }
    if (data.empty())
        return false;
    if (cursor.index >= data.size()) {
        data.pop_back();
        cursor.index = data.size();
    } else {
        data.erase(data.begin() + static_cast<std::ptrdiff_t>(cursor.index));
        if (cursor.index > 0)
            --cursor.index;
    }
    return true;
}
