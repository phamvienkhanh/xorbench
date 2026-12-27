#pragma once

#include <algorithm>
#include <cctype>
#include <optional>
#include <string>

#include "core/state.h"
#include "editor/hex_edit.h"

// Gõ vào lưới của state. cursor.index là ô theo thứ tự hiển thị, bằng số ô khi đã gõ hết ô cuối;
// cursor.nibble là số chữ số đã gõ trong ô, -1 = chưa gõ. Không có vùng chọn.

// Gõ một chữ số: ghi đè chữ số đó, hết ô thì sang ô kế. Trả về true nếu data đổi.
inline bool typeState(const StateShape& shape, Bytes& data, HexCursor& cursor, unsigned int c)
{
    const int digit = hexDigit(c);
    if (digit < 0 || (shape.bits == 1 && digit > 1) || cursor.index >= static_cast<std::size_t>(shape.size()))
        return false;
    int typed = std::max(cursor.nibble, 0);
    const int element = shape.elementOf(static_cast<int>(cursor.index));
    const int shift = 4 * (shape.digits() - 1 - typed);
    const std::uint64_t value = stateElement(shape, data, element);
    setStateElement(shape, data, element, (value & ~(std::uint64_t{15} << shift)) | static_cast<std::uint64_t>(digit) << shift);
    if (++typed == shape.digits())
        cursor = {cursor.index + 1, -1};
    else
        cursor.nibble = typed;
    return true;
}

// Xóa chữ số vừa gõ trong ô; chưa gõ gì thì lùi về ô trước và đưa nó về 0.
inline bool backspaceState(const StateShape& shape, Bytes& data, HexCursor& cursor)
{
    const auto cells = static_cast<std::size_t>(shape.size());
    if (cursor.nibble > 0 && cursor.index < cells) {
        const int element = shape.elementOf(static_cast<int>(cursor.index));
        --cursor.nibble;
        const int shift = 4 * (shape.digits() - 1 - cursor.nibble);
        setStateElement(shape, data, element, stateElement(shape, data, element) & ~(std::uint64_t{15} << shift));
        return true;
    }
    if (cursor.index == 0)
        return false;
    cursor = {std::min(cursor.index, cells) - 1, -1};
    setStateElement(shape, data, shape.elementOf(static_cast<int>(cursor.index)), 0);
    return true;
}

// Dán từ con trỏ trở đi. Mỗi số đứng riêng và ngắn hơn một ô ("1 2 0x3") thì được thêm 0 ở đầu.
// Có ký tự lạ thì không đổi gì và trả về false. Phần dài quá state thì bỏ.
inline bool pasteState(const StateShape& shape, Bytes& data, HexCursor& cursor, const std::string& text)
{
    Bytes result = data;
    HexCursor at = cursor;
    bool any = false;
    for (std::size_t i = 0; i < text.size();) {
        if (std::isspace(static_cast<unsigned char>(text[i])) || std::string("[]{},;:").find(text[i]) != std::string::npos) {
            ++i;
            continue;
        }
        if (text[i] == '0' && i + 1 < text.size() && (text[i + 1] == 'x' || text[i + 1] == 'X'))
            i += 2;
        std::string word;
        while (i < text.size() && hexDigit(static_cast<unsigned char>(text[i])) >= 0)
            word += text[i++];
        if (word.empty() || (shape.bits == 1 && word.find_first_not_of("01") != std::string::npos))
            return false;
        if (at.nibble <= 0 && word.size() < static_cast<std::size_t>(shape.digits()))
            word.insert(0, static_cast<std::size_t>(shape.digits()) - word.size(), '0');
        for (const char c : word)
            typeState(shape, result, at, static_cast<unsigned char>(c));
        any = true;
    }
    if (!any)
        return false;
    data = std::move(result);
    cursor = at;
    return true;
}

// Mọi phần tử, mỗi hàng của ma trận một dòng.
inline std::string stateText(const StateShape& shape, const Bytes& data, int columns)
{
    std::string text;
    for (int cell = 0; cell < shape.size(); ++cell) {
        if (cell > 0)
            text += cell % columns == 0 ? "\n" : " ";
        text += elementText(shape, data, shape.elementOf(cell));
    }
    return text;
}
