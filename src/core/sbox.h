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
};
SboxFacts studySbox(const Sbox& table);

Bytes aesSbox();
