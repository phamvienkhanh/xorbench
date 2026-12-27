#include "core/inspect.h"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

int digitValue(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

template <class Float, class Integer>
std::string floatText(Integer bits)
{
    Float value;
    std::memcpy(&value, &bits, sizeof value);
    char text[64];
    std::snprintf(text, sizeof text, "%.*g", sizeof(Float) == 4 ? 9 : 17, static_cast<double>(value));
    return text;
}

}  // namespace

std::optional<Bytes> parseHex(const std::string& text)
{
    Bytes bytes;
    int high = -1;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == ',')
            continue;
        if (c == '0' && high < 0 && i + 1 < text.size() && (text[i + 1] == 'x' || text[i + 1] == 'X')) {
            ++i;
            continue;
        }
        const int digit = digitValue(c);
        if (digit < 0)
            return std::nullopt;
        if (high < 0) {
            high = digit;
        } else {
            bytes.push_back(static_cast<std::uint8_t>(high << 4 | digit));
            high = -1;
        }
    }
    if (bytes.empty() || high >= 0)
        return std::nullopt;
    return bytes;
}

std::optional<std::size_t> parseOffset(const std::string& text)
{
    const std::size_t first = text.find_first_not_of(" \t");
    if (first == std::string::npos)
        return std::nullopt;
    const std::string trimmed = text.substr(first, text.find_last_not_of(" \t") + 1 - first);
    const bool hex = trimmed.starts_with("0x") || trimmed.starts_with("0X");
    const char* const begin = trimmed.data() + (hex ? 2 : 0);
    const char* const end = trimmed.data() + trimmed.size();
    std::size_t value = 0;
    const auto parsed = std::from_chars(begin, end, value, hex ? 16 : 10);
    if (parsed.ec != std::errc{} || parsed.ptr != end)
        return std::nullopt;
    return value;
}

std::optional<std::size_t> findNext(const Bytes& data, const Bytes& pattern, std::size_t from)
{
    if (pattern.empty() || data.size() < pattern.size() || from > data.size() - pattern.size())
        return std::nullopt;
    // Các chỗ khớp hay nằm sát nhau, ví dụ dãy byte 0: thử ngay tại chỗ trước.
    if (std::memcmp(data.data() + from, pattern.data(), pattern.size()) == 0)
        return from;
    // memmem không chậm đi khi dữ liệu và mẫu có nhiều đoạn giống nhau.
    const void* found = memmem(data.data() + from, data.size() - from, pattern.data(), pattern.size());
    if (found == nullptr)
        return std::nullopt;
    return static_cast<std::size_t>(static_cast<const std::uint8_t*>(found) - data.data());
}

std::vector<std::size_t> findAll(const Bytes& data, const Bytes& pattern, std::size_t limit)
{
    std::vector<std::size_t> found;
    for (auto at = findNext(data, pattern, 0); at && found.size() < limit; at = findNext(data, pattern, *at + 1))
        found.push_back(*at);
    return found;
}

Differences differences(const Bytes& a, const Bytes& b, std::size_t limit)
{
    Differences result;
    const std::size_t shorter = std::min(a.size(), b.size());
    const std::size_t longer = std::max(a.size(), b.size());
    const auto add = [&](std::size_t begin, std::size_t end) {
        result.bytes += end - begin;
        if (!result.ranges.empty() && result.ranges.back().second == begin)
            result.ranges.back().second = end;
        else if (result.ranges.size() < limit)
            result.ranges.emplace_back(begin, end);
    };
    for (std::size_t i = 0; i < shorter;) {
        // Nhảy nhanh qua phần giống nhau.
        i = static_cast<std::size_t>(std::mismatch(a.begin() + static_cast<std::ptrdiff_t>(i), a.begin() + static_cast<std::ptrdiff_t>(shorter),
                                                   b.begin() + static_cast<std::ptrdiff_t>(i)).first - a.begin());
        const std::size_t begin = i;
        while (i < shorter && a[i] != b[i])
            ++i;
        if (i > begin)
            add(begin, i);
    }
    if (longer > shorter)
        add(shorter, longer);
    return result;
}

std::vector<std::pair<std::string, std::string>> describe(const Bytes& bytes)
{
    std::vector<std::pair<std::string, std::string>> lines;
    const std::size_t size = bytes.size();
    if (size == 0)
        return lines;
    if (size == 1 || size == 2 || size == 4 || size == 8) {
        for (const bool little : {true, false}) {
            std::uint64_t value = 0;
            for (std::size_t i = 0; i < size; ++i)
                value = value << 8 | bytes[little ? size - 1 - i : i];
            const auto shift = 64 - 8 * size;
            const auto withSign = static_cast<std::int64_t>(value << shift) >> shift;
            const std::string order = size == 1 ? "" : little ? " LE" : " BE";
            const std::string bits = std::to_string(size * 8);
            lines.emplace_back("uint" + bits + order, std::to_string(value));
            if (withSign < 0)
                lines.emplace_back("int" + bits + order, std::to_string(withSign));
            if (size == 4)
                lines.emplace_back("float" + order, floatText<float>(static_cast<std::uint32_t>(value)));
            if (size == 8)
                lines.emplace_back("double" + order, floatText<double>(value));
            if (size == 1)
                break;
        }
    }
    if (size <= 4) {
        std::string bits;
        for (std::size_t i = 0; i < size; ++i) {
            if (i > 0)
                bits += ' ';
            for (int bit = 7; bit >= 0; --bit)
                bits += (bytes[i] >> bit & 1) != 0 ? '1' : '0';
        }
        lines.emplace_back("binary", bits);
    }
    if (isUtf8(bytes))
        lines.emplace_back("text", toString(bytes));
    return lines;
}

std::vector<TextRow> textRows(const Bytes& data, std::size_t columns)
{
    const std::size_t size = std::min(data.size(), maxTextBytes);
    std::vector<TextRow> rows;
    std::uint32_t line = 1;
    std::size_t begin = 0;
    std::size_t used = 0;
    const auto add = [&](std::size_t end) {
        const bool goesOn = begin > 0 && data[begin - 1] != '\n';
        rows.push_back({static_cast<std::uint32_t>(begin), static_cast<std::uint32_t>(end - begin), goesOn ? 0 : line});
        used = 0;
    };
    for (std::size_t i = 0; i < size;) {
        if (data[i] == '\n') {
            add(i);
            begin = ++i;
            ++line;
            continue;
        }
        const std::size_t width = data[i] == '\t' ? 4 : 1;
        if (used + width > columns && i > begin) {
            add(i);
            begin = i;
        }
        used += width;
        i += std::max<std::size_t>(charSize(data, i), 1);
    }
    // Xuống dòng ở cuối dữ liệu không tạo thêm một dòng trống.
    if (begin < size)
        add(size);
    return rows;
}

std::string rowText(const Bytes& data, const TextRow& row)
{
    std::string text;
    const std::size_t end = std::min<std::size_t>(std::size_t{row.begin} + row.size, data.size());
    for (std::size_t i = row.begin; i < end;) {
        const std::size_t size = charSize(data, i);
        if (data[i] == '\t')
            text += "    ";
        else if (size == 0 || (data[i] < 0x20 && data[i] != '\r') || data[i] == 0x7F)
            text += "\xEF\xBF\xBD";
        else if (data[i] != '\r')
            text.append(reinterpret_cast<const char*>(&data[i]), size);
        i += std::max<std::size_t>(size, 1);
    }
    return text;
}

double bitsDiffer(const Bytes& a, const Bytes& b, std::size_t limit)
{
    const std::size_t size = std::min(a.size(), limit);
    std::size_t different = 0;
    for (std::size_t i = 0; i < size; ++i)
        different += static_cast<std::size_t>(std::popcount(static_cast<unsigned>(a[i] ^ b[i])));
    return static_cast<double>(different) / static_cast<double>(size * 8);
}

std::array<double, 256> byteShares(const Bytes& data)
{
    std::array<std::size_t, 256> counts{};
    for (const std::uint8_t byte : data)
        ++counts[byte];
    std::array<double, 256> shares{};
    for (std::size_t i = 0; i < shares.size() && !data.empty(); ++i)
        shares[i] = static_cast<double>(counts[i]) / static_cast<double>(data.size());
    return shares;
}

double overlap(const std::array<double, 256>& a, const std::array<double, 256>& b)
{
    double common = 0;
    for (std::size_t i = 0; i < a.size(); ++i)
        common += std::min(a[i], b[i]);
    return common;
}

std::string differentBits(const Bytes& a, const Bytes& b)
{
    std::size_t different = 0;
    for (std::size_t i = 0; i < a.size(); ++i)
        different += static_cast<std::size_t>(std::popcount(static_cast<unsigned>(a[i] ^ b[i])));
    const std::size_t total = a.size() * 8;
    char percent[16];
    std::snprintf(percent, sizeof percent, "%.1f", static_cast<double>(different) * 100 / static_cast<double>(total));
    return std::to_string(different) + " of " + std::to_string(total) + " bits differ (" + percent + "%)";
}

std::string hexText(const Bytes& bytes, const char* separator)
{
    constexpr char digits[] = "0123456789abcdef";
    std::string text;
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        if (i > 0)
            text += separator;
        text += digits[bytes[i] >> 4];
        text += digits[bytes[i] & 15];
    }
    return text;
}

namespace {

std::string base64(const Bytes& bytes)
{
    constexpr char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string text;
    for (std::size_t i = 0; i < bytes.size(); i += 3) {
        const std::size_t left = std::min<std::size_t>(bytes.size() - i, 3);
        std::uint32_t group = 0;
        for (std::size_t k = 0; k < 3; ++k)
            group = group << 8 | (k < left ? bytes[i + k] : 0U);
        for (std::size_t k = 0; k < 4; ++k)
            text += k <= left ? digits[group >> (18 - 6 * k) & 63] : '=';
    }
    return text;
}

std::string cArray(const Bytes& bytes)
{
    std::string text = "unsigned char data[" + std::to_string(bytes.size()) + "] = {";
    for (std::size_t i = 0; i < bytes.size(); ++i)
        text += (i % 12 == 0 ? "\n    0x" : " 0x") + hexText({bytes[i]}) + ",";
    return text + "\n};\n";
}

}  // namespace

std::string copyText(const Bytes& bytes, CopyFormat format)
{
    switch (format) {
    case CopyFormat::Hex: return hexText(bytes);
    case CopyFormat::SpacedHex: return hexText(bytes, " ");
    case CopyFormat::Base64: return base64(bytes);
    case CopyFormat::CArray: return cArray(bytes);
    case CopyFormat::Python: return "bytes.fromhex(\"" + hexText(bytes) + "\")";
    case CopyFormat::Text: return toUtf8(bytes);
    }
    return {};
}
