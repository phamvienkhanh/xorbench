#include "nodes/nodes.h"

#include <charconv>
#include <cstdint>

// Số nguyên <-> byte. Trên dây, số là chữ số thập phân nên chứa đủ cả u64 lẫn i64.

namespace {

constexpr int sizes[] = {1, 2, 4, 8};

enum NumberChoice { Order, Size, Sign };

std::vector<Choice> numberChoices()
{
    return {{"Byte order", {"Little-endian", "Big-endian"}},
            {"Size", {"1 byte", "2 bytes", "4 bytes", "8 bytes"}, 2},
            {"Sign", {"Unsigned", "Signed"}}};
}

struct Format {
    int size;
    bool bigEndian;
    bool isSigned;

    // Ví dụ "U32 LE".
    std::string name() const
    {
        const std::string base = (isSigned ? "I" : "U") + std::to_string(size * 8);
        return size == 1 ? base : base + (bigEndian ? " BE" : " LE");
    }
    std::uint64_t signBit() const { return std::uint64_t{1} << (size * 8 - 1); }
    std::uint64_t mask() const { return signBit() | (signBit() - 1); }
};

Format formatOf(const Node& node)
{
    return {sizes[node.choices()[Size].selected], node.choices()[Order].selected == 1,
            node.choices()[Sign].selected == 1};
}

}  // namespace

NumberToBytesNode::NumberToBytesNode()
    : Node("Number to Bytes", BodyKind::Preview, {{"number", ValueType::Number, InputKind::Line}},
           {{"bytes", ValueType::Bytes}}, {}, numberChoices())
{
}

std::string NumberToBytesNode::label() const
{
    return "Number to " + formatOf(*this).name();
}

std::string NumberToBytesNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    std::string text = toString(inputValue(0));
    text.erase(0, text.find_first_not_of(" \t"));
    text.erase(text.find_last_not_of(" \t") + 1);
    if (text.empty()) {
        setStatus("Enter a number");
        return {};
    }
    const Format format = formatOf(*this);
    return writeNumber(text, static_cast<std::size_t>(format.size), format.bigEndian, format.isSigned, out[0]);
}

std::string writeNumber(const std::string& text, std::size_t size, bool bigEndian, bool isSigned, Bytes& bytes)
{
    const Format format{static_cast<int>(size), bigEndian, isSigned};
    const std::string tooBig = text + " does not fit in " + format.name();
    const bool negative = text[0] == '-';
    std::uint64_t magnitude = 0;
    const char* end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data() + (negative ? 1 : 0), end, magnitude);
    if (parsed.ptr != end || parsed.ec == std::errc::invalid_argument)
        return "Number must be a whole number";
    if (parsed.ec == std::errc::result_out_of_range)
        return tooBig;

    const std::uint64_t limit = !format.isSigned ? (negative ? 0 : format.mask())
                                : negative       ? format.signBit()
                                                 : format.signBit() - 1;
    if (magnitude > limit)
        return tooBig;
    const std::uint64_t value = negative ? 0 - magnitude : magnitude;
    bytes.resize(size);
    for (int i = 0; i < format.size; ++i)
        bytes[static_cast<std::size_t>(format.bigEndian ? format.size - 1 - i : i)] =
            static_cast<std::uint8_t>(value >> (i * 8));
    return {};
}

BytesToNumberNode::BytesToNumberNode()
    : Node("Bytes to Number", BodyKind::Preview, {{"bytes", ValueType::Bytes, InputKind::Hex}},
           {{"number", ValueType::Number}}, {}, numberChoices())
{
}

std::string BytesToNumberNode::label() const
{
    return formatOf(*this).name() + " to Number";
}

std::string BytesToNumberNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    const Bytes& bytes = inputValue(0);
    const Format format = formatOf(*this);
    if (bytes.empty() && !connected[0]) {
        setStatus("Enter " + std::to_string(format.size) + (format.size == 1 ? " byte" : " bytes"));
        return {};
    }
    if (bytes.size() != static_cast<std::size_t>(format.size))
        return format.name() + " needs " + std::to_string(format.size) + (format.size == 1 ? " byte" : " bytes")
               + ", have " + std::to_string(bytes.size());
    out[0] = toBytes(readNumber(bytes, format.bigEndian, format.isSigned));
    return {};
}

std::string readNumber(const Bytes& bytes, bool bigEndian, bool isSigned)
{
    std::uint64_t value = 0;
    for (std::size_t i = 0; i < bytes.size(); ++i)
        value = value << 8 | bytes[bigEndian ? i : bytes.size() - 1 - i];
    const Format format{static_cast<int>(bytes.size()), bigEndian, isSigned};
    if (isSigned && (value & format.signBit()) != 0)
        return "-" + std::to_string((~value & format.mask()) + 1);
    return std::to_string(value);
}
