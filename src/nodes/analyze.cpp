#include "nodes/nodes.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string_view>
#include <unordered_set>

#include "core/statistics.h"

namespace {

constexpr std::size_t maxBlocks = 1'000'000;  // dữ liệu lớn thì chỉ xem chừng này khối đầu, để app không khựng

std::string fixed(double value, int digits)
{
    char text[32];
    std::snprintf(text, sizeof text, "%.*f", digits, value);
    return text;
}

}  // namespace

AnalyzeNode::AnalyzeNode()
    : Node("Byte Statistics", BodyKind::Chart, {{"data", ValueType::Bytes, InputKind::Hex}},
           {{"entropy", ValueType::Text}, {"repeated blocks", ValueType::Number}}, {},
           {{"Block size", {"8 bytes", "16 bytes", "32 bytes"}, 1}})
{
}

std::string AnalyzeNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    const Bytes& data = inputValue(0);
    counts_.assign(256, 0);
    if (data.empty()) {
        setStatus(connected[0] ? "No data" : "Enter data");
        return {};
    }
    for (const std::uint8_t byte : data)
        ++counts_[byte];
    const double bits = entropyOf(counts_, data.size());
    out[0] = toBytes(fixed(bits, 4));

    // Khối lẻ ở cuối không tính.
    const std::size_t size = std::size_t{8} << choices()[0].selected;
    const std::size_t blocks = data.size() / size;
    const std::size_t seen = std::min(blocks, maxBlocks);
    const std::string_view text(reinterpret_cast<const char*>(data.data()), data.size());
    std::unordered_set<std::string_view> distinct;
    for (std::size_t i = 0; i < seen; ++i)
        distinct.insert(text.substr(i * size, size));
    const std::size_t repeated = seen - distinct.size();
    out[1] = toBytes(std::to_string(repeated));

    // Dữ liệu ngắn không thể đạt 8 bit, nên ghi kèm mức cao nhất có thể.
    std::string status = "Entropy " + fixed(bits, 2) + " of "
                         + fixed(std::log2(static_cast<double>(std::min<std::size_t>(data.size(), 256))), 2)
                         + " bits per byte\n" + std::to_string(repeated) + " of " + std::to_string(seen)
                         + (blocks > seen ? " first" : "") + " blocks repeat";
    setStatus(status);
    return {};
}
