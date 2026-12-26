#pragma once

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>

#include "core/value.h"

// Port Number chứa được cả u64 lẫn i64, nên tính toán bằng số 128 bit rồi kiểm tra kết quả.
__extension__ typedef __int128 Wide;

struct WideInput {
    bool empty;
    std::optional<Wide> value;  // không có nếu không phải số nguyên hoặc không vừa 64 bit
};

inline WideInput parseWide(const Bytes& input)
{
    std::string text = toString(input);
    text.erase(0, text.find_first_not_of(" \t\r\n"));
    text.erase(text.find_last_not_of(" \t\r\n") + 1);
    const bool negative = text.starts_with('-');
    const char* const begin = text.data() + (negative ? 1 : 0);
    const char* const end = text.data() + text.size();
    std::uint64_t size = 0;
    const auto parsed = std::from_chars(begin, end, size);
    if (parsed.ec != std::errc{} || parsed.ptr != end)
        return {text.empty(), std::nullopt};
    const Wide value = negative ? -static_cast<Wide>(size) : static_cast<Wide>(size);
    if (value < std::numeric_limits<std::int64_t>::min())
        return {false, std::nullopt};
    return {false, value};
}

inline bool fitsNumber(Wide value)
{
    return value >= std::numeric_limits<std::int64_t>::min() && value <= std::numeric_limits<std::uint64_t>::max();
}

// value phải vừa 64 bit. digits: thêm số 0 ở đầu cho đủ bấy nhiêu chữ số.
inline std::string wideText(Wide value, int base = 10, std::size_t digits = 1)
{
    char text[64];
    const auto size = static_cast<std::uint64_t>(value < 0 ? -value : value);
    const auto end = std::to_chars(text, text + sizeof text, size, base).ptr;
    const auto count = static_cast<std::size_t>(end - text);
    return (value < 0 ? "-" : "") + std::string(std::max(digits, count) - count, '0') + std::string(text, end);
}
