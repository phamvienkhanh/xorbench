#include "core/statistics.h"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <unordered_map>

namespace {

constexpr std::size_t points = 512;                         // số điểm của biểu đồ entropy
constexpr std::size_t minWindow = 256;                      // đoạn ngắn hơn thì entropy thấp chỉ vì ít byte
constexpr std::size_t maxLag = 256;
constexpr std::size_t compared = std::size_t{1} << 20;      // số byte đầu dùng để so với các byte phía sau

constexpr std::size_t maxBlocks = 1'000'000;

}  // namespace

double entropyOf(const std::vector<std::size_t>& counts, std::size_t total)
{
    double bits = 0;
    for (const std::size_t count : counts)
        if (count > 0) {
            const double share = static_cast<double>(count) / static_cast<double>(total);
            bits += share * std::log2(1 / share);
        }
    return bits;
}

BlockMap mapBlocks(const Bytes& data, std::size_t blockSize)
{
    BlockMap map;
    map.blockSize = blockSize;
    const std::size_t blocks = data.size() / blockSize;
    map.cut = blocks > maxBlocks;
    map.groups.resize(std::min(blocks, maxBlocks));

    const std::string_view text(reinterpret_cast<const char*>(data.data()), data.size());
    std::unordered_map<std::string_view, std::uint32_t> known;
    std::vector<BlockMap::Group> all;
    for (std::size_t i = 0; i < map.groups.size(); ++i) {
        const auto [found, added] = known.try_emplace(text.substr(i * blockSize, blockSize), static_cast<std::uint32_t>(all.size()));
        if (added)
            all.push_back({i, 0});
        ++all[found->second].count;
        map.groups[i] = found->second;
    }

    std::vector<std::uint32_t> order;
    for (std::uint32_t i = 0; i < all.size(); ++i)
        if (all[i].count > 1)
            order.push_back(i);
    std::stable_sort(order.begin(), order.end(), [&](std::uint32_t a, std::uint32_t b) { return all[a].count > all[b].count; });
    std::vector<std::uint32_t> renamed(all.size());
    for (const std::uint32_t i : order) {
        map.repeated.push_back(all[i]);
        renamed[i] = static_cast<std::uint32_t>(map.repeated.size());
    }
    for (std::uint32_t& group : map.groups)
        group = renamed[group];
    return map;
}

std::vector<ColumnStats> studyColumns(const Bytes& data, std::size_t width)
{
    const std::size_t size = std::min(data.size(), maxColumnBytes);
    std::vector<ColumnStats> columns(std::min(width, size));
    std::vector<std::size_t> counts(256);
    for (std::size_t i = 0; i < columns.size(); ++i) {
        ColumnStats& column = columns[i];
        std::fill(counts.begin(), counts.end(), 0);
        for (std::size_t at = i; at < size; at += width) {
            ++counts[data[at]];
            ++column.rows;
        }
        const auto most = std::max_element(counts.begin(), counts.end());
        column.common = static_cast<std::uint8_t>(most - counts.begin());
        column.count = *most;
        column.distinct = 256 - static_cast<std::size_t>(std::count(counts.begin(), counts.end(), std::size_t{0}));
        column.entropy = entropyOf(counts, column.rows);
    }
    return columns;
}

Statistics study(const Bytes& data)
{
    Statistics result;
    result.counts.assign(256, 0);
    for (const std::uint8_t byte : data)
        ++result.counts[byte];
    if (data.empty())
        return result;

    result.step = (data.size() + points - 1) / points;
    result.window = std::min(std::max(minWindow, result.step), data.size());
    for (std::size_t at = 0; at + result.window <= data.size(); at += result.step) {
        std::vector<std::size_t> counts(256);
        for (std::size_t i = at; i < at + result.window; ++i)
            ++counts[data[i]];
        result.entropy.push_back(static_cast<float>(entropyOf(counts, result.window)));
    }

    // Khoảng cách quá nửa dữ liệu thì còn ít byte để so, kết quả không đáng tin.
    const std::size_t size = std::min(data.size(), compared);
    for (std::size_t lag = 1; lag <= std::min(maxLag, size / 2); ++lag) {
        std::size_t equal = 0;
        for (std::size_t i = 0; i + lag < size; ++i)
            equal += data[i] == data[i + lag] ? 1 : 0;
        result.same.push_back(static_cast<float>(equal) / static_cast<float>(size - lag));
    }
    return result;
}
