#include "core/png.h"

#include <algorithm>
#include <array>
#include <cstring>

namespace {

// Bit được xếp từ thấp tới cao trong từng byte, theo quy ước của deflate.
class BitWriter {
public:
    explicit BitWriter(Bytes& out) : out_(out) {}

    void bits(std::uint32_t value, int count)
    {
        held_ |= static_cast<std::uint64_t>(value) << size_;
        size_ += count;
        while (size_ >= 8) {
            out_.push_back(static_cast<std::uint8_t>(held_));
            held_ >>= 8;
            size_ -= 8;
        }
    }

    // Mã Huffman đi từ bit cao.
    void code(std::uint32_t value, int count)
    {
        std::uint32_t reversed = 0;
        for (int i = 0; i < count; ++i)
            reversed |= ((value >> i) & 1) << (count - 1 - i);
        bits(reversed, count);
    }

    void finish()
    {
        if (size_ > 0)
            bits(0, 8 - size_);
    }

private:
    Bytes& out_;
    std::uint64_t held_ = 0;
    int size_ = 0;
};

// Bảng Huffman cố định của deflate.
void symbol(BitWriter& out, int value)
{
    if (value < 144)
        out.code(static_cast<std::uint32_t>(0x30 + value), 8);
    else if (value < 256)
        out.code(static_cast<std::uint32_t>(0x190 + value - 144), 9);
    else if (value < 280)
        out.code(static_cast<std::uint32_t>(value - 256), 7);
    else
        out.code(static_cast<std::uint32_t>(0xC0 + value - 280), 8);
}

constexpr std::array<int, 29> lengthBase = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                            31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr std::array<int, 29> lengthBits = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
constexpr std::array<int, 30> distanceBase = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                                              193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
constexpr std::array<int, 30> distanceBits = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

template <std::size_t N>
int slotOf(const std::array<int, N>& base, int value)
{
    return static_cast<int>(std::upper_bound(base.begin(), base.end(), value) - base.begin()) - 1;
}

// Nén kiểu zlib: tìm đoạn lặp gần nhất, đủ tốt cho ảnh có nhiều mảng cùng màu.
Bytes compress(const Bytes& data)
{
    Bytes out = {0x78, 0x01};
    BitWriter bits(out);
    bits.bits(1, 1);  // khối cuối
    bits.bits(1, 2);  // bảng Huffman cố định
    constexpr std::size_t window = 32768;
    std::vector<std::size_t> last(std::size_t{1} << 15, 0);  // vị trí + 1 của lần gặp gần nhất
    for (std::size_t i = 0; i < data.size();) {
        std::size_t length = 0;
        std::size_t distance = 0;
        if (i + 3 <= data.size()) {
            const std::uint32_t key = (data[i] | data[i + 1] << 8 | static_cast<std::uint32_t>(data[i + 2]) << 16) * 2654435761u >> 17;
            const std::size_t before = last[key];
            last[key] = i + 1;
            if (before != 0 && i + 1 - before <= window) {
                distance = i + 1 - before;
                const std::size_t most = std::min<std::size_t>(258, data.size() - i);
                while (length < most && data[i + length] == data[i + length - distance])
                    ++length;
            }
        }
        if (length < 3) {
            symbol(bits, data[i++]);
            continue;
        }
        const int a = slotOf(lengthBase, static_cast<int>(length));
        symbol(bits, 257 + a);
        bits.bits(static_cast<std::uint32_t>(length) - static_cast<std::uint32_t>(lengthBase[static_cast<std::size_t>(a)]), lengthBits[static_cast<std::size_t>(a)]);
        const int b = slotOf(distanceBase, static_cast<int>(distance));
        bits.code(static_cast<std::uint32_t>(b), 5);
        bits.bits(static_cast<std::uint32_t>(distance) - static_cast<std::uint32_t>(distanceBase[static_cast<std::size_t>(b)]), distanceBits[static_cast<std::size_t>(b)]);
        i += length;
    }
    symbol(bits, 256);
    bits.finish();

    std::uint32_t a = 1;
    std::uint32_t b = 0;
    for (const std::uint8_t byte : data) {
        a = (a + byte) % 65521;
        b = (b + a) % 65521;
    }
    for (const std::uint32_t half : {b, a}) {
        out.push_back(static_cast<std::uint8_t>(half >> 8));
        out.push_back(static_cast<std::uint8_t>(half));
    }
    return out;
}

void number(Bytes& out, std::size_t value)
{
    for (const int shift : {24, 16, 8, 0})
        out.push_back(static_cast<std::uint8_t>(value >> shift));
}

void chunk(Bytes& out, const char* type, const Bytes& data)
{
    static const std::array<std::uint32_t, 256> table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k)
                c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    number(out, data.size());
    const auto start = static_cast<std::ptrdiff_t>(out.size());
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());
    std::uint32_t crc = 0xFFFFFFFFu;
    std::for_each(out.begin() + start, out.end(), [&](std::uint8_t byte) { crc = table[(crc ^ byte) & 0xFF] ^ (crc >> 8); });
    number(out, crc ^ 0xFFFFFFFFu);
}

}  // namespace

Bytes encodePng(const Bytes& rgb, int width, int height)
{
    const std::size_t row = static_cast<std::size_t>(width) * 3;
    // Mỗi hàng ghi phần chênh so với hàng trên, nên mảng cùng màu thành toàn số 0.
    Bytes filtered;
    filtered.reserve((row + 1) * static_cast<std::size_t>(height));
    for (std::size_t y = 0; y < static_cast<std::size_t>(height); ++y) {
        filtered.push_back(2);
        for (std::size_t x = y * row; x < (y + 1) * row; ++x)
            filtered.push_back(static_cast<std::uint8_t>(rgb[x] - (y == 0 ? 0 : rgb[x - row])));
    }
    Bytes header;
    number(header, static_cast<std::size_t>(width));
    number(header, static_cast<std::size_t>(height));
    header.insert(header.end(), {8, 2, 0, 0, 0});  // 8 bit mỗi màu, RGB

    Bytes out = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    chunk(out, "IHDR", header);
    chunk(out, "IDAT", compress(filtered));
    chunk(out, "IEND", {});
    return out;
}
