#pragma once

#include <algorithm>
#include <cstddef>
#include <optional>
#include <utility>

#include "core/value.h"

// Con trỏ trong lưới hex. index == data.size() là ô trống ở cuối (thêm byte mới).
struct HexCursor {
    std::size_t index = 0;
    int nibble = -1;  // ký tự thứ nhất đã gõ (0..15), -1 = chưa gõ
    std::optional<std::size_t> anchor{};  // đầu kia của vùng chọn, gồm cả hai ô; không có = chỉ ô index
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

// Các byte đang chọn: [first, second). Rỗng khi con trỏ ở ô trống cuối.
inline std::pair<std::size_t, std::size_t> hexRange(std::size_t size, const HexCursor& cursor)
{
    const std::size_t other = cursor.anchor.value_or(cursor.index);
    return {std::min({cursor.index, other, size}), std::min(std::max(cursor.index, other) + 1, size)};
}

// Đưa con trỏ tới một ô; extend = kéo dài vùng chọn thay vì bỏ nó.
inline void moveHex(std::size_t size, HexCursor& cursor, std::size_t index, bool extend)
{
    const std::size_t from = cursor.anchor.value_or(cursor.index);
    cursor = {std::min(index, size), -1, extend ? std::optional(from) : std::nullopt};
}

// Xóa các byte đang chọn. Trả về true nếu data đổi.
inline bool eraseHex(Bytes& data, HexCursor& cursor)
{
    const auto [begin, end] = hexRange(data.size(), cursor);
    data.erase(data.begin() + static_cast<std::ptrdiff_t>(begin), data.begin() + static_cast<std::ptrdiff_t>(end));
    cursor = {begin, -1};
    return begin != end;
}

// Dán: thay vùng chọn, hoặc chèn vào trước con trỏ nếu không chọn gì.
inline void insertHex(Bytes& data, HexCursor& cursor, const Bytes& bytes)
{
    if (cursor.anchor)
        eraseHex(data, cursor);
    const std::size_t at = std::min(cursor.index, data.size());
    data.insert(data.begin() + static_cast<std::ptrdiff_t>(at), bytes.begin(), bytes.end());
    cursor = {at + bytes.size(), -1};
}

// Gõ một ký tự. Đang chọn nhiều ô thì gõ đè từ ô đầu. Đủ hai ký tự thì ghi byte và sang ô kế. Trả về true nếu data đổi.
inline bool typeHex(Bytes& data, HexCursor& cursor, unsigned int c)
{
    const int digit = hexDigit(c);
    if (digit < 0)
        return false;
    if (cursor.anchor)
        cursor = {hexRange(data.size(), cursor).first, -1};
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

// Xóa vùng chọn, hoặc bỏ ký tự đang gõ dở; nếu không có thì xóa byte ở ô hiện tại (ô trống cuối: byte cuối)
// và lùi về ô trước. Trả về true nếu data đổi.
inline bool backspaceHex(Bytes& data, HexCursor& cursor)
{
    if (cursor.anchor)
        return eraseHex(data, cursor);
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
