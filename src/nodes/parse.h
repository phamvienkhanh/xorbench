#pragma once

#include <charconv>
#include <cstdint>
#include <optional>
#include <string>

#include "core/value.h"

// Số người dùng gõ vào một port text, đã bỏ khoảng trắng ở hai đầu.
struct NumberInput {
    bool empty;
    std::optional<std::int64_t> value;  // không có nếu không phải số nguyên
};

inline NumberInput parseNumber(const Bytes& input)
{
    std::string text = toString(input);
    text.erase(0, text.find_first_not_of(" \t\r\n"));
    text.erase(text.find_last_not_of(" \t\r\n") + 1);
    std::int64_t value = 0;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size())
        return {text.empty(), std::nullopt};
    return {false, value};
}
