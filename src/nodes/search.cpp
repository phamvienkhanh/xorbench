#include "nodes/nodes.h"

#include <algorithm>
#include <optional>

#include "core/inspect.h"
#include "core/parse.h"

namespace {

constexpr std::size_t maxListed = 10'000;  // số dòng tối đa của một danh sách

enum PatternKind { PatternBytes, PatternText, PatternHex };

// Mẫu hex có thể có ?? cho byte bất kỳ.
struct Masked {
    std::vector<std::optional<std::uint8_t>> bytes;
};

std::optional<Masked> parseMasked(const std::string& text)
{
    std::string digits;
    std::copy_if(text.begin(), text.end(), std::back_inserter(digits), [](char c) { return c != ' ' && c != '\t'; });
    if (digits.empty() || digits.size() % 2 != 0)
        return std::nullopt;
    Masked mask;
    for (std::size_t i = 0; i < digits.size(); i += 2) {
        const std::string pair = digits.substr(i, 2);
        const std::optional<Bytes> byte = parseHex(pair);
        if (pair == "??")
            mask.bytes.emplace_back(std::nullopt);
        else if (byte && byte->size() == 1)
            mask.bytes.emplace_back((*byte)[0]);
        else
            return std::nullopt;
    }
    return mask;
}

// Vị trí mọi chỗ khớp, kể cả chồng lên nhau. count là tổng số, danh sách chỉ giữ tối đa maxListed chỗ đầu.
struct Found {
    std::vector<std::size_t> at;
    std::size_t count = 0;
};

template <class Matches>
Found scan(std::size_t size, std::size_t length, Matches matches)
{
    Found found;
    for (std::size_t i = 0; length <= size && i <= size - length; ++i) {
        if (!matches(i))
            continue;
        if (found.count++ < maxListed)
            found.at.push_back(i);
    }
    return found;
}

}  // namespace

FindNode::FindNode()
    : Node("Find Pattern", BodyKind::Preview,
           {{"data", ValueType::Bytes, InputKind::Hex}, {"pattern", ValueType::Bytes, InputKind::Hex}},
           {{"found", ValueType::Bool}, {"count", ValueType::Number}, {"first", ValueType::Number}, {"positions", ValueType::Text}}, {},
           {{"Pattern", {"Bytes", "Text", "Hex with ??"}}})
{
}

void FindNode::choiceChanged()
{
    const int kind = choices()[0].selected;
    setInputType(1, kind == PatternBytes ? ValueType::Bytes : ValueType::Text,
                 kind == PatternBytes ? InputKind::Hex : kind == PatternText ? InputKind::Text : InputKind::Line);
}

std::string FindNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    const Bytes& data = inputValue(0);
    const Bytes& pattern = inputValue(1);
    if (pattern.empty()) {
        for (int i = 0; i < static_cast<int>(outputs().size()); ++i)
            setOutputState(i, OutputState::Waiting);
        setStatus("Enter a pattern");
        return {};
    }
    Found found;
    if (choices()[0].selected == PatternHex) {
        const std::optional<Masked> mask = parseMasked(toString(pattern));
        if (!mask)
            return "Pattern must be hex bytes, with ?? for any byte";
        found = scan(data.size(), mask->bytes.size(), [&](std::size_t at) {
            for (std::size_t i = 0; i < mask->bytes.size(); ++i)
                if (mask->bytes[i] && *mask->bytes[i] != data[at + i])
                    return false;
            return true;
        });
    } else {
        found = scan(data.size(), pattern.size(), [&](std::size_t at) {
            return data[at] == pattern[0]
                   && std::equal(pattern.begin(), pattern.end(), data.begin() + static_cast<std::ptrdiff_t>(at));
        });
    }
    out[0] = boolBytes(found.count > 0);
    out[1] = toBytes(std::to_string(found.count));
    if (found.count == 0) {
        // Không có vị trí nào thì node phía sau không được chạy với vị trí 0.
        setOutputState(2, OutputState::Inactive);
        setStatus("Not found");
        return {};
    }
    out[2] = toBytes(std::to_string(found.at[0]));
    std::string list;
    for (const std::size_t at : found.at)
        list += std::to_string(at) + "\n";
    out[3] = toBytes(list);
    setStatus("Found " + std::to_string(found.count) + (found.count == 1 ? " time" : " times") + ", first at byte "
              + std::to_string(found.at[0])
              + (found.count > maxListed ? "\nOnly the first " + std::to_string(maxListed) + " are listed" : ""));
    return {};
}

namespace {

enum StringsKind { Ascii, Utf8, Utf16 };

// Độ dài của ký tự đọc được bắt đầu ở at, 0 nếu không phải.
std::size_t readableSize(const Bytes& data, std::size_t at, int kind)
{
    const auto plain = [](std::uint8_t c) { return (c >= 0x20 && c < 0x7F) || c == '\t'; };
    if (kind == Utf16)
        return at + 1 < data.size() && plain(data[at]) && data[at + 1] == 0 ? 2 : 0;
    if (plain(data[at]))
        return 1;
    if (kind == Ascii || data[at] < 0xC3)  // U+0080 tới U+00BF là ký tự điều khiển và ký hiệu, hay gặp ở dữ liệu ngẫu nhiên
        return 0;
    const std::size_t size = data[at] < 0xE0 ? 2 : data[at] < 0xF0 ? 3 : 4;
    if (at + size > data.size())
        return 0;
    const auto from = data.begin() + static_cast<std::ptrdiff_t>(at);
    return isUtf8(Bytes(from, from + static_cast<std::ptrdiff_t>(size))) ? size : 0;
}

}  // namespace

StringsNode::StringsNode()
    : Node("Strings", BodyKind::Preview,
           {{"data", ValueType::Bytes, InputKind::Hex}, {"min length", ValueType::Number, InputKind::Line, toBytes("4")}},
           {{"strings", ValueType::Text}, {"count", ValueType::Number}}, {{"Show positions", true}},
           {{"Encoding", {"ASCII", "UTF-8", "UTF-16 LE"}}})
{
}

std::string StringsNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    const NumberInput least = parseNumber(inputValue(1));
    if (!least.value || *least.value < 1 || *least.value > 1000)
        return "min length must be 1 to 1000";
    const Bytes& data = inputValue(0);
    if (data.empty() && !connected[0]) {
        setStatus("Enter data");
        return {};
    }
    const int kind = choices()[0].selected;
    std::size_t count = 0;
    for (std::size_t at = 0; at < data.size();) {
        std::size_t end = at;
        std::int64_t letters = 0;
        while (end < data.size()) {
            const std::size_t size = readableSize(data, end, kind);
            if (size == 0)
                break;
            end += size;
            ++letters;
        }
        if (letters >= *least.value && count++ < maxListed) {
            if (toggles()[0].on) {
                const Bytes position = toBytes(std::to_string(at) + ": ");
                out[0].insert(out[0].end(), position.begin(), position.end());
            }
            for (std::size_t i = at; i < end; i += kind == Utf16 ? 2 : 1)
                out[0].push_back(data[i]);
            out[0].push_back('\n');
        }
        // Chuỗi UTF-16 có thể bắt đầu ở vị trí lẻ.
        at = std::max(end, at + 1);
    }
    out[1] = toBytes(std::to_string(count));
    setStatus(std::to_string(count) + (count == 1 ? " string" : " strings")
              + (count > maxListed ? ", only the first " + std::to_string(maxListed) + " are listed" : ""));
    return {};
}
