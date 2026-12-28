#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core/value.h"

// S-box n bit: bảng 2^n phần tử, mỗi phần tử n bit, n từ 3 tới 8.
using Sbox = std::vector<std::uint8_t>;

// Mỗi byte một phần tử. Riêng 8 byte mà có giá trị trên 7 thì là 16 phần tử 4 bit viết liền nhau.
// Trả về thông báo lỗi, rỗng = đọc được.
std::string readSbox(const Bytes& data, Sbox& table);
int sboxBits(const Sbox& table);

// Trả về thông báo lỗi nếu có hai chỗ cho cùng một giá trị.
std::string invertSbox(const Sbox& table, Sbox& inverse);

// Các chỉ số thường dùng để đánh giá S-box.
struct SboxFacts {
    bool invertible = false;
    int uniformity = 0;    // số lần nhiều nhất mà một hiệu vào cho ra cùng một hiệu ra
    int nonlinearity = 0;  // khoảng cách ngắn nhất từ một tổ hợp bit ra tới hàm affine
    int degree = 0;        // bậc đại số cao nhất trong các bit ra
    int linearity = 0;     // |LAT| lớn nhất, bỏ ô (0, 0)
    int differentialBranch = 0;  // số bit khác 0 ít nhất của hiệu vào cộng hiệu ra, với cặp có thể xảy ra
    int linearBranch = 0;        // như trên, với mặt nạ vào và mặt nạ ra có tương quan
    int fixedPoints = 0;         // số x mà S(x) = x
};
SboxFacts studySbox(const Sbox& table);

// Bảng [a * size + b]. DDT: số x mà S(x) ^ S(x ^ a) = b. LAT: số x mà a·x = b·S(x), trừ đi size / 2.
std::vector<int> differenceTable(const Sbox& table);
std::vector<int> linearTable(const Sbox& table);

Bytes aesSbox();
