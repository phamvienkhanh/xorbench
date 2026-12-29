#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include "core/group_end.h"
#include "core/sbox.h"

// State tối đa 128 bit, bit i nằm ở word i / 64, bit i % 64.
constexpr int maxTrailBits = 128;
using TrailBits = std::array<std::uint64_t, 2>;

// Một vòng: lớp S-box (cùng một S-box trên mọi phần tử, phần tử k gồm bit k * n tới k * n + n - 1, bit thấp của giá trị ở bit thấp nhất),
// rồi lớp tuyến tính trên GF(2): columns[i] là ảnh của bit đơn vị i.
struct BitRound {
    Sbox box;
    int boxes = 0;
    std::vector<TrailBits> columns;
};

// Ma trận nghịch đảo theo cột. Trả về thông báo lỗi khi không khả nghịch.
std::string invertColumns(const std::vector<TrailBits>& columns, std::vector<TrailBits>& inverse);

// Số S-box hoạt động ít nhất sau 1, 2, ..., rounds vòng, theo từng bit: tìm có cắt nhánh của Matsui (1994).
// Vi sai đi theo DDT khác 0 và M; tuyến tính theo LAT khác 0 và (M^-1)^T. M phải khả nghịch.
// done tăng 1 sau mỗi vòng xong; hủy thì trả về các vòng đã xong.
std::vector<int> fewestActiveBits(const BitRound& round, std::int64_t rounds, bool linear, const RepeatProgress& progress, std::atomic<std::int64_t>& done);
