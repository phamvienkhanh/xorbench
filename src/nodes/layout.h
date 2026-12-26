#pragma once

#include <cstddef>
#include <string>
#include <vector>

// Layout dạng text, mỗi dòng "tên: kích thước". Dùng chung cho Pack và Unpack.

inline constexpr int maxFields = 16;

// Một dòng của layout.
struct LayoutField {
    enum Kind { Fixed, Rest, Integer, Reference };

    std::string name;
    Kind kind = Fixed;
    std::size_t size = 0;  // Fixed và Integer
    bool bigEndian = false;
    bool isSigned = false;
    std::size_t source = 0;  // Reference: vị trí của trường số cho biết kích thước
};

// Trả về thông báo lỗi, rỗng nếu layout hợp lệ.
std::string parseLayout(const std::string& layout, std::vector<LayoutField>& fields);

// Khi layout đổi, trường thứ i của before chuyển tới đâu; -1 nếu đã bị xóa.
// Trường được nhận ra theo tên; trường chỉ đổi tên tại chỗ thì giữ nguyên.
std::vector<int> fieldMoves(const std::vector<std::string>& before, const std::vector<LayoutField>& fields);
