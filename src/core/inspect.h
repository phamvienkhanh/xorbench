#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/value.h"

// Các phép tính để xem dữ liệu, không phụ thuộc giao diện.

// Hex người dùng gõ, có thể có khoảng trắng hoặc 0x ở đầu. Rỗng hoặc lẻ chữ số thì không có.
std::optional<Bytes> parseHex(const std::string& text);

// Vị trí người dùng gõ: thập phân, hoặc hex nếu có 0x ở đầu.
std::optional<std::size_t> parseOffset(const std::string& text);

// Chỗ khớp đầu tiên từ vị trí from trở đi.
std::optional<std::size_t> findNext(const Bytes& data, const Bytes& pattern, std::size_t from);

// Vị trí mọi chỗ khớp, kể cả chồng lên nhau, tối đa `limit` chỗ.
std::vector<std::size_t> findAll(const Bytes& data, const Bytes& pattern, std::size_t limit);

// Những đoạn [first, second) mà hai dữ liệu khác nhau, so theo từng vị trí. Phần dư của bên dài hơn cũng là khác.
struct Differences {
    std::vector<std::pair<std::size_t, std::size_t>> ranges;  // tối đa `limit` đoạn
    std::size_t bytes = 0;  // tổng số byte khác nhau, kể cả ngoài các đoạn trên
};
Differences differences(const Bytes& a, const Bytes& b, std::size_t limit);

// Các cách hiểu một đoạn byte: số nguyên và số thực LE/BE nếu dài 1, 2, 4, 8 byte, nhị phân nếu ngắn, và text.
std::vector<std::pair<std::string, std::string>> describe(const Bytes& bytes);

// Một hàng khi xem dữ liệu dạng text: cắt ở chỗ xuống dòng, và ở mỗi `columns` ký tự nếu dòng dài hơn.
struct TextRow {
    std::uint32_t begin = 0;
    std::uint32_t size = 0;  // không tính ký tự xuống dòng
    std::uint32_t line = 0;  // đếm từ 1; 0 = phần tiếp theo của dòng phía trên
};

// Chỉ xem 4 MB đầu.
inline constexpr std::size_t maxTextBytes = std::size_t{4} << 20;
std::vector<TextRow> textRows(const Bytes& data, std::size_t columns);

// Nội dung một hàng để hiện lên: byte không phải text thành dấu thay thế, tab thành khoảng trắng.
std::string rowText(const Bytes& data, const TextRow& row);

// Hai dữ liệu dài bằng nhau: "62 of 128 bits differ (48.4%)".
std::string differentBits(const Bytes& a, const Bytes& b);

// Tỉ lệ bit khác nhau, từ 0 tới 1, tính trong `limit` byte đầu. Hai bên dài bằng nhau và không rỗng.
double bitsDiffer(const Bytes& a, const Bytes& b, std::size_t limit);

// Mỗi giá trị byte chiếm bao nhiêu phần dữ liệu, từ 0 tới 1. Dữ liệu rỗng thì toàn 0.
std::array<double, 256> byteShares(const Bytes& data);

// Phần chung của hai phân bố: 1 khi tỉ lệ các byte y hệt nhau, 0 khi không có byte nào chung.
double overlap(const std::array<double, 256>& a, const std::array<double, 256>& b);

std::string hexText(const Bytes& bytes, const char* separator = "");

// Các dạng để chép dữ liệu ra ngoài. Dạng cuối chỉ có nghĩa khi dữ liệu là text.
enum class CopyFormat { Hex, SpacedHex, Base64, CArray, Python, Text };
inline constexpr const char* copyFormatNames[] = {"Hex", "Hex with spaces", "Base64", "C array", "Python bytes", "Text"};
std::string copyText(const Bytes& bytes, CopyFormat format);
