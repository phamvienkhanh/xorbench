#include "nodes/nodes.h"

#include <algorithm>
#include <cstdio>
#include <string_view>

namespace {

enum Format { Base64, Base64Url, Hex };

std::vector<Choice> formatChoice()
{
    return {{"Format", {"Base64", "Base64URL", "Hex"}}};
}

std::string_view alphabet(int format)
{
    return format == Hex      ? "0123456789abcdef"
           : format == Base64 ? "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"
                              : "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
}

// Ký tự hỏng ở vị trí at và chỗ của nó, ví dụ "Bad character '!' at position 5".
std::string badCharacter(const Bytes& text, std::size_t at)
{
    const auto continues = [&](std::size_t i) { return i < text.size() && (text[i] & 0xC0) == 0x80; };
    std::size_t end = at + 1;
    while (continues(end))
        ++end;
    const Bytes character(text.begin() + static_cast<std::ptrdiff_t>(at), text.begin() + static_cast<std::ptrdiff_t>(end));
    std::string shown = "'" + toString(character) + "'";
    if (text[at] < 0x20 || text[at] == 0x7F || toUtf8(character) != toString(character)) {
        char code[8];
        std::snprintf(code, sizeof code, "0x%02X", static_cast<unsigned>(text[at]));
        shown = code;
    }
    std::size_t line = 1;
    std::size_t column = 1;
    for (std::size_t i = 0; i < at; ++i) {
        if (text[i] == '\n') {
            ++line;
            column = 1;
        } else if (!continues(i)) {
            ++column;
        }
    }
    return "Bad character " + shown + " at "
           + (line == 1 ? "position " : "line " + std::to_string(line) + ", column ") + std::to_string(column);
}

}  // namespace

EncodeNode::EncodeNode()
    : Node("Encode", BodyKind::Preview, {{"data", ValueType::Bytes, InputKind::Hex}}, {{"text", ValueType::Text}}, {},
           formatChoice())
{
}

std::string EncodeNode::label() const
{
    return choices()[0].value() + " Encode";
}

std::string EncodeNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    const Bytes& data = inputValue(0);
    const int format = choices()[0].selected;
    const std::string_view letters = alphabet(format);
    out[0].reserve(format == Hex ? data.size() * 2 : (data.size() + 2) / 3 * 4);
    const auto put = [&](unsigned digit) { out[0].push_back(static_cast<std::uint8_t>(letters[digit])); };
    if (format == Hex) {
        for (const std::uint8_t byte : data) {
            put(byte >> 4);
            put(byte & 15);
        }
        return {};
    }
    for (std::size_t i = 0; i < data.size(); i += 3) {
        const std::size_t size = std::min<std::size_t>(3, data.size() - i);
        unsigned bits = 0;
        for (std::size_t k = 0; k < 3; ++k)
            bits = bits << 8 | (k < size ? data[i + k] : 0);
        for (std::size_t k = 0; k < 4; ++k) {
            if (k <= size)
                put(bits >> (18 - 6 * k) & 63);
            else if (format == Base64)
                out[0].push_back('=');
        }
    }
    return {};
}

DecodeNode::DecodeNode()
    : Node("Decode", BodyKind::Preview, {{"text", ValueType::Text, InputKind::Text}}, {{"data", ValueType::Bytes}}, {},
           formatChoice())
{
}

std::string DecodeNode::label() const
{
    return choices()[0].value() + " Decode";
}

std::string DecodeNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    const Bytes& text = inputValue(0);
    const int format = choices()[0].selected;
    const std::string_view letters = alphabet(format);
    int values[256];
    std::fill(std::begin(values), std::end(values), -1);
    for (std::size_t i = 0; i < letters.size(); ++i)
        values[static_cast<std::uint8_t>(letters[i])] = static_cast<int>(i);
    if (format == Hex)
        for (int i = 0; i < 6; ++i)
            values['A' + i] = 10 + i;

    const unsigned width = format == Hex ? 4 : 6;  // số bit của một ký tự
    unsigned bits = 0;
    unsigned have = 0;
    std::size_t digits = 0;
    std::size_t padding = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const std::uint8_t c = text[i];
        if (c == ' ' || c == '\n' || c == '\r' || c == '\t')
            continue;
        if (c == '=' && format != Hex) {
            ++padding;
            continue;
        }
        if (values[c] < 0 || padding > 0)  // sau dấu = không được còn dữ liệu
            return badCharacter(text, i);
        ++digits;
        bits = (bits << width | static_cast<unsigned>(values[c])) & 0xFFFF;
        have += width;
        if (have >= 8) {
            have -= 8;
            out[0].push_back(static_cast<std::uint8_t>(bits >> have));
        }
    }
    if (format == Hex)
        return digits % 2 == 0 ? "" : "Hex needs two digits per byte, have " + std::to_string(digits) + " digits";
    if (digits % 4 == 1)
        return choices()[0].value() + " text is cut short: one character is left over";
    // Thiếu hẳn dấu = thì chấp nhận; có thì phải đủ.
    const std::size_t needed = (4 - digits % 4) % 4;
    if (padding != 0 && padding != needed)
        return "Text needs " + std::to_string(needed) + " '=' at the end, have " + std::to_string(padding);
    return {};
}
