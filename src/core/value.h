#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Mọi giá trị đi qua dây đều là một dãy byte; kiểu của port cho biết cách hiểu nó.
// Bytes và Text nối được với nhau theo cả hai chiều, dữ liệu giữ nguyên từng byte.
// Bool nối vào Bytes hoặc Text thì thành chữ "true"/"false"; Number thì thành chữ số thập phân.
// State nối vào Bytes hoặc Text thì còn lại dữ liệu, không có hình dạng.
// Port Bool, Number và State chỉ nhận đúng kiểu của nó.
using Bytes = std::vector<std::uint8_t>;
// Giá trị trên dây không đổi sau khi tạo ra, nên các node và các luồng dùng chung một bản thay vì chép.
using SharedBytes = std::shared_ptr<const Bytes>;

inline SharedBytes share(Bytes value)
{
    static const SharedBytes empty = std::make_shared<const Bytes>();
    return value.empty() ? empty : std::make_shared<const Bytes>(std::move(value));
}

enum class ValueType {
    Bytes,
    Text,  // UTF-8
    Bool,  // một byte 0 hoặc 1; rỗng = chưa có kết quả
    Number,  // số nguyên viết bằng chữ số thập phân; rỗng = chưa có kết quả
    State,  // mảng hoặc ma trận, xem core/state.h; rỗng = chưa có kết quả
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

// Port kiểu này không nhận kiểu khác.
inline bool isStrict(ValueType type)
{
    return isShort(type) || type == ValueType::State;
}

// Text, bytes và state coi như cùng kiểu: đều là một dãy byte.
inline bool sameFamily(ValueType a, ValueType b)
{
    return a == b || (!isShort(a) && !isShort(b));
}

inline bool canConvert(ValueType from, ValueType to)
{
    return from == to || from == ValueType::None || !isStrict(to);
}

SharedBytes convert(const SharedBytes& value, ValueType from, ValueType to);

// "1 byte", "16 bytes".
inline std::string byteCount(std::size_t n)
{
    return std::to_string(n) + (n == 1 ? " byte" : " bytes");
}

// Độ dài ký tự UTF-8 hợp lệ bắt đầu tại i, 0 nếu không hợp lệ.
std::size_t charSize(const Bytes& bytes, std::size_t i);

// Không có byte nào toUtf8() phải thay.
bool isUtf8(const Bytes& bytes);

// Text để hiển thị: byte không phải UTF-8 hợp lệ và byte 0 được thay bằng U+FFFD.
std::string toUtf8(const Bytes& bytes);
