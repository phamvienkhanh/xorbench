#pragma once

#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

#include "core/inspect.h"
#include "core/value.h"

// Hai dữ liệu xếp cạnh nhau. Một ô ở vị trí `at` ứng với một byte của a và một byte của b,
// hoặc bên nào không có thì để trống.
struct Alignment {
    static constexpr std::size_t gap = static_cast<std::size_t>(-1);

    struct Part {
        std::size_t at;
        std::size_t length;
        std::size_t a;  // byte đầu trong a, hoặc gap
        std::size_t b;
    };
    std::vector<Part> parts{};
    std::size_t length = 0;
    Differences different{};  // tính theo vị trí ô

    // Vị trí trong a (hoặc b) của một ô; không có nếu bên đó để trống.
    std::optional<std::size_t> source(std::size_t at, bool second) const;
    // Byte đầu tiên của a (hoặc b) từ ô này trở đi.
    std::size_t sourceFrom(std::size_t at, bool second) const;
};

// Byte thứ i của a nằm cạnh byte thứ i của b. different có tối đa `limit` đoạn.
Alignment byPosition(const Bytes& a, const Bytes& b, std::size_t limit);

// Chừa chỗ trống ở những nơi một bên bị chèn hoặc mất byte, để phần sau vẫn khớp.
// Không có nếu hai dữ liệu quá khác nhau, khi đó so theo vị trí có nghĩa hơn.
std::optional<Alignment> lineUp(const Bytes& a, const Bytes& b, std::size_t limit);
