#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "core/value.h"

// Một phần tử DER. Các phần tử con đứng ngay sau, có depth lớn hơn.
struct DerItem {
    std::size_t begin = 0;
    std::size_t header = 0;  // số byte của tag và độ dài
    std::size_t size = 0;    // số byte nội dung có trong dữ liệu
    int depth = 0;
    std::string type;
    std::string value;  // rỗng nếu chỉ là khung chứa phần tử con
};

struct DerTree {
    std::vector<DerItem> items;
    std::string error;  // chỗ đọc không tiếp được; các phần tử phía trước vẫn dùng được
};

inline constexpr std::size_t maxDerItems = 20'000;
DerTree readDer(const Bytes& data);

// Dữ liệu bên trong khối PEM đầu tiên.
std::optional<Bytes> decodePem(const Bytes& text);
