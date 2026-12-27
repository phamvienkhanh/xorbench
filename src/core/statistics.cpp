#include "core/statistics.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace {

constexpr std::size_t points = 512;                         // số điểm của biểu đồ entropy
constexpr std::size_t minWindow = 256;                      // đoạn ngắn hơn thì entropy thấp chỉ vì ít byte
constexpr std::size_t maxLag = 256;
constexpr std::size_t compared = std::size_t{1} << 20;      // số byte đầu dùng để so với các byte phía sau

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
