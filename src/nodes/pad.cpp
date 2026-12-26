#include "nodes/nodes.h"

#include <algorithm>

#include "core/parse.h"

// Đệm dữ liệu cho đủ khối, và bỏ phần đệm.

namespace {

enum Scheme { Pkcs7, Iso7816, Zero };

std::vector<Choice> schemeChoice()
{
    return {{"Scheme", {"PKCS#7", "ISO 7816-4", "Zero bytes"}}};
}

InputPort blockInput()
{
    return {"block size", ValueType::Number, InputKind::Line, toBytes("16")};
}

// PKCS#7 ghi số byte đệm vào một byte nên khối tối đa 255. Trả về thông báo lỗi.
std::string readBlock(const Bytes& input, int scheme, std::size_t& block)
{
    const std::int64_t max = scheme == Pkcs7 ? 255 : 65536;
    const NumberInput number = parseNumber(input);
    if (!number.value || *number.value < 1 || *number.value > max)
        return "Block size must be 1 to " + std::to_string(max);
    block = static_cast<std::size_t>(*number.value);
    return {};
}

}  // namespace

PadNode::PadNode()
    : Node("Pad", BodyKind::Preview, {{"data", ValueType::Bytes, InputKind::Hex}, blockInput()},
           {{"padded", ValueType::Bytes}}, {}, schemeChoice())
{
}

std::string PadNode::label() const
{
    return "Pad " + choices()[0].value();
}

std::string PadNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    const Bytes& data = inputValue(0);
    const int scheme = choices()[0].selected;
    std::size_t block = 0;
    if (std::string error = readBlock(inputValue(1), scheme, block); !error.empty())
        return error;
    if (data.empty() && !connected[0]) {
        setStatus("Enter data");
        return {};
    }
    // PKCS#7 và ISO 7816-4 luôn thêm ít nhất một byte, để lúc bỏ đệm biết chắc phải bỏ bao nhiêu.
    std::size_t count = block - data.size() % block;
    if (scheme == Zero && count == block)
        count = 0;
    out[0] = data;
    out[0].insert(out[0].end(), count, scheme == Pkcs7 ? static_cast<std::uint8_t>(count) : std::uint8_t{0});
    if (scheme == Iso7816)
        out[0][data.size()] = 0x80;
    return {};
}

UnpadNode::UnpadNode()
    : Node("Unpad", BodyKind::Preview, {{"padded", ValueType::Bytes, InputKind::Hex}, blockInput()},
           {{"data", ValueType::Bytes}}, {}, schemeChoice())
{
}

std::string UnpadNode::label() const
{
    return "Unpad " + choices()[0].value();
}

std::string UnpadNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    const Bytes& data = inputValue(0);
    const int scheme = choices()[0].selected;
    std::size_t block = 0;
    if (std::string error = readBlock(inputValue(1), scheme, block); !error.empty())
        return error;
    if (data.empty() && !connected[0]) {
        setStatus("Enter data");
        return {};
    }
    if (data.size() % block != 0)
        return "Data must be a multiple of " + std::to_string(block) + " bytes, got " + std::to_string(data.size());
    if (data.empty() && scheme != Zero)
        return "Data is empty";

    const auto zeros = static_cast<std::size_t>(
        std::find_if(data.rbegin(), data.rend(), [](std::uint8_t b) { return b != 0; }) - data.rbegin());
    std::size_t count = 0;
    if (scheme == Pkcs7) {
        count = data.back();
        if (count == 0 || count > block
            || !std::all_of(data.end() - static_cast<std::ptrdiff_t>(count), data.end(),
                            [&](std::uint8_t b) { return b == count; }))
            return "Bad PKCS#7 padding";
    } else if (scheme == Iso7816) {
        count = zeros + 1;
        if (count > block || data[data.size() - count] != 0x80)
            return "Bad ISO 7816-4 padding";
    } else {
        count = std::min(zeros, block - 1);
        setStatus("Zero bytes at the end of the data itself are removed too");
    }
    out[0].assign(data.begin(), data.end() - static_cast<std::ptrdiff_t>(count));
    return {};
}
