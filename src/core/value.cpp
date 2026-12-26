#include "core/value.h"

namespace {

// Độ dài ký tự UTF-8 hợp lệ bắt đầu tại i, 0 nếu không hợp lệ.
std::size_t charSize(const Bytes& b, std::size_t i)
{
    const std::uint8_t c = b[i];
    if (c < 0x80)
        return c == 0 ? 0 : 1;
    const std::size_t size = c >= 0xC2 && c <= 0xDF ? 2 : c >= 0xE0 && c <= 0xEF ? 3 : c >= 0xF0 && c <= 0xF4 ? 4 : 0;
    if (size == 0 || i + size > b.size())
        return 0;
    // Byte thứ hai có giới hạn riêng: loại dạng mã hóa thừa, surrogate và mã > U+10FFFF.
    const std::uint8_t low = c == 0xE0 ? 0xA0 : c == 0xF0 ? 0x90 : 0x80;
    const std::uint8_t high = c == 0xED ? 0x9F : c == 0xF4 ? 0x8F : 0xBF;
    if (b[i + 1] < low || b[i + 1] > high)
        return 0;
    for (std::size_t k = 2; k < size; ++k)
        if ((b[i + k] & 0xC0) != 0x80)
            return 0;
    return size;
}

}  // namespace

bool isUtf8(const Bytes& bytes)
{
    for (std::size_t i = 0; i < bytes.size();) {
        const std::size_t size = charSize(bytes, i);
        if (size == 0)
            return false;
        i += size;
    }
    return true;
}

std::string toUtf8(const Bytes& bytes)
{
    std::string text;
    text.reserve(bytes.size());
    for (std::size_t i = 0; i < bytes.size();) {
        const std::size_t size = charSize(bytes, i);
        if (size == 0) {
            text += "\xEF\xBF\xBD";
            ++i;
            continue;
        }
        text.append(reinterpret_cast<const char*>(&bytes[i]), size);
        i += size;
    }
    return text;
}
