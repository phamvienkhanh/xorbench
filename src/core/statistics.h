#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/value.h"

// Số liệu để vẽ biểu đồ của một dữ liệu. Có thể mất cả trăm mili giây với dữ liệu lớn, nên tính ở nền.
struct Statistics {
    std::vector<std::size_t> counts;  // số lần xuất hiện của từng byte

    // Entropy (bit mỗi byte) của từng đoạn dài `window` byte, đoạn sau cách đoạn trước `step` byte.
    std::vector<float> entropy;
    std::size_t window = 0;
    std::size_t step = 0;

    // same[i]: tỉ lệ byte giống hệt byte đứng sau nó i + 1 byte. Cao ở bội số của độ dài khóa XOR hoặc của bản ghi.
    std::vector<float> same;
};

Statistics study(const Bytes& data);

// Khối nào giống khối nào. Khối lẻ ở cuối không tính.
struct BlockMap {
    std::size_t blockSize = 0;
    std::vector<std::uint32_t> groups;  // nhóm của từng khối: 0 = không lặp lại, 1 = nhóm nhiều khối nhất, rồi giảm dần
    struct Group {
        std::size_t first = 0;  // khối đầu tiên của nhóm
        std::size_t count = 0;
    };
    std::vector<Group> repeated;  // repeated[i] là nhóm i + 1
    bool cut = false;             // dữ liệu quá dài, chỉ xem những khối đầu
};

BlockMap mapBlocks(const Bytes& data, std::size_t blockSize);

// Trung bình mỗi byte mang bao nhiêu bit thông tin, từ 0 tới 8.
double entropyOf(const std::vector<std::size_t>& counts, std::size_t total);
