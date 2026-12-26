#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// Mọi giá trị đi qua dây đều là một dãy byte; kiểu của port cho biết cách hiểu nó.
// Bytes và Text nối được với nhau theo cả hai chiều, dữ liệu giữ nguyên từng byte.
// Bool nối vào Bytes hoặc Text thì thành chữ "true"/"false"; Number thì thành chữ số thập phân.
// Port Bool chỉ nhận Bool, port Number chỉ nhận Number.
using Bytes = std::vector<std::uint8_t>;

enum class ValueType {
    Bytes,
    Text,  // UTF-8
    Bool,  // một byte 0 hoặc 1; rỗng = chưa có kết quả
    Number,  // số nguyên viết bằng chữ số thập phân; rỗng = chưa có kết quả
    None,  // port của nhóm chưa nối vào đâu nên chưa biết kiểu
};

inline Bytes toBytes(std::string_view text)
{
    return Bytes(text.begin(), text.end());
}

inline std::string toString(const Bytes& bytes)
{
    return std::string(bytes.begin(), bytes.end());
}

// Không đặt tên là toBytes: chuỗi ký tự sẽ âm thầm chuyển thành bool.
inline Bytes boolBytes(bool value)
{
    return Bytes{static_cast<std::uint8_t>(value ? 1 : 0)};
}

// "true", "false" hoặc rỗng nếu chưa có kết quả.
inline std::string boolText(const Bytes& value)
{
    if (value.empty())
        return "";
    return value[0] != 0 ? "true" : "false";
}

// Giá trị ngắn, hiện trên một dòng thay vì lưới hex hay ô text.
inline bool isShort(ValueType type)
{
    return type == ValueType::Bool || type == ValueType::Number;
}

// Text và bytes coi như cùng kiểu.
inline bool sameFamily(ValueType a, ValueType b)
{
    return a == b || (!isShort(a) && !isShort(b));
}

inline bool canConvert(ValueType from, ValueType to)
{
    return from == to || from == ValueType::None || (to != ValueType::Bool && to != ValueType::Number);
}

inline Bytes convert(const Bytes& value, ValueType from, ValueType to)
{
    return from == ValueType::Bool && to != ValueType::Bool ? toBytes(boolText(value)) : value;
}

// Text để hiển thị: byte không phải UTF-8 hợp lệ và byte 0 được thay bằng U+FFFD.
std::string toUtf8(const Bytes& bytes);
