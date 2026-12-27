#include "nodes/nodes.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>

namespace {

constexpr double least = 0.001;  // dữ liệu ngẫu nhiên thật cũng rớt mỗi phép thử với xác suất này

double normalTail(double z)
{
    return std::erfc(std::abs(z) / std::sqrt(2.0));
}

// Xác suất để tổng bình phương của `freedom` biến chuẩn lớn hơn `sum`. Công thức gần đúng Wilson-Hilferty.
double squaresTail(double sum, double freedom)
{
    const double part = 2 / (9 * freedom);
    return 0.5 * std::erfc((std::cbrt(sum / freedom) - (1 - part)) / std::sqrt(2 * part));
}

struct Test {
    const char* name;
    double chance;
};

std::vector<Test> runTests(const Bytes& data)
{
    const double bits = static_cast<double>(data.size()) * 8;
    std::vector<std::size_t> counts(256);
    std::size_t ones = 0;
    std::size_t changes = 0;
    for (std::size_t i = 0; i < data.size(); ++i) {
        const unsigned byte = data[i];
        ++counts[byte];
        ones += static_cast<std::size_t>(std::popcount(byte));
        changes += static_cast<std::size_t>(std::popcount((byte ^ (byte >> 1)) & 0x7FU));
        if (i > 0)
            changes += (data[i - 1] & 1U) != byte >> 7 ? 1 : 0;
    }
    const double share = static_cast<double>(ones) / bits;
    std::vector<Test> tests;
    // Ba phép thử đầu theo NIST SP 800-22: số bit 1, số lần đổi bit, số bit 1 trong từng đoạn.
    tests.push_back({"Ones and zeros", normalTail((2 * static_cast<double>(ones) - bits) / std::sqrt(bits))});
    const double product = share * (1 - share);
    tests.push_back({"Bit changes", std::abs(share - 0.5) >= 2 / std::sqrt(bits)
                                        ? 0
                                        : std::erfc(std::abs(static_cast<double>(changes) + 1 - 2 * bits * product)
                                                    / (2 * std::sqrt(2 * bits) * product))});
    const std::size_t part = std::max<std::size_t>(16, data.size() / 100 + 1);  // byte mỗi đoạn, dưới 100 đoạn
    const std::size_t parts = data.size() / part;
    double sum = 0;
    for (std::size_t i = 0; i < parts; ++i) {
        std::size_t set = 0;
        for (std::size_t j = i * part; j < (i + 1) * part; ++j)
            set += static_cast<std::size_t>(std::popcount(static_cast<unsigned>(data[j])));
        const double away = static_cast<double>(set) / static_cast<double>(part * 8) - 0.5;
        sum += away * away;
    }
    tests.push_back({"Balance of each part", squaresTail(4 * static_cast<double>(part * 8) * sum, static_cast<double>(parts))});

    // Hai phép thử theo byte cần nhiều dữ liệu hơn.
    if (data.size() < 1280)
        return tests;
    const double expected = static_cast<double>(data.size()) / 256;
    double squares = 0;
    double total = 0;
    for (std::size_t i = 0; i < 256; ++i) {
        const double away = static_cast<double>(counts[i]) - expected;
        squares += away * away / expected;
        total += static_cast<double>(counts[i]) * static_cast<double>(i);
    }
    tests.push_back({"Byte counts", squaresTail(squares, 255)});
    const double mean = total / static_cast<double>(data.size());
    double together = 0;
    double spread = 0;
    for (std::size_t i = 0; i < data.size(); ++i) {
        const double away = data[i] - mean;
        spread += away * away;
        if (i > 0)
            together += away * (data[i - 1] - mean);
    }
    tests.push_back({"Neighbouring bytes", spread == 0 ? 0 : normalTail(together / spread * std::sqrt(static_cast<double>(data.size())))});
    return tests;
}

}  // namespace

RandomnessNode::RandomnessNode()
    : Node("Randomness Test", BodyKind::Preview, {{"data", ValueType::Bytes, InputKind::Hex}},
           {{"looks random", ValueType::Bool}, {"tests", ValueType::Text}})
{
}

std::string RandomnessNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    const Bytes& data = inputValue(0);
    if (data.empty()) {
        setStatus(connected[0] ? "No data" : "Enter data");
        return {};
    }
    if (data.size() < 128)
        return "Needs at least 128 bytes, got " + std::to_string(data.size());
    int failed = 0;
    std::string report;
    const std::vector<Test> tests = runTests(data);
    for (const Test& test : tests) {
        const bool passed = test.chance >= least;
        failed += passed ? 0 : 1;
        char line[96];
        std::snprintf(line, sizeof line, "%s: p = %.4f, %s\n", test.name, test.chance, passed ? "pass" : "fail");
        report += line;
    }
    out[0] = boolBytes(failed == 0);
    out[1] = toBytes(report);
    setStatus(failed == 0 ? "All " + std::to_string(tests.size()) + " tests pass"
                          : std::to_string(failed) + " of " + std::to_string(tests.size()) + " tests fail");
    return {};
}
