#pragma once

#include <cstddef>
#include <string>
#include <vector>

// Một đoạn byte được người dùng đặt tên và tô màu khi xem dữ liệu.
struct Mark {
    std::size_t begin = 0;
    std::size_t size = 1;
    std::string name{};
    int color = 0;  // thứ tự trong các màu của editor

    bool operator==(const Mark&) const = default;
};
inline constexpr int markColors = 6;

// Đánh dấu nằm trên byte này; chồng nhau thì lấy đánh dấu ngắn nhất. -1 = không có.
int markAt(const std::vector<Mark>& marks, std::size_t byte);

// Layout cho node Unpack để tách dữ liệu dài `total` byte theo các đánh dấu, chỗ trống thành trường riêng.
// Không làm được thì text rỗng và error cho biết lý do.
struct MarkLayout {
    std::string text;
    std::string error;
};
MarkLayout layoutOf(std::vector<Mark> marks, std::size_t total);
