#include "nodes/nodes.h"

#include <iterator>

#include "core/state.h"

namespace {

enum StateChoice { Shape, ElementSize, ByteOrder, Fill };
enum StateNumber { Length, Rows, Columns };
constexpr int elementBits[] = {1, 4, 8, 16, 32, 64};

}  // namespace

StateNode::StateNode()
    : Node("State", BodyKind::State, {{"data", ValueType::Bytes, InputKind::Hex}}, {{"state", ValueType::State}}, {},
           {{"Shape", {"Array", "Matrix"}, 1},
            {"Element size", {"1 bit", "4 bits", "8 bits", "16 bits", "32 bits", "64 bits"}, 2},
            {"Byte order", {"Big endian", "Little endian"}},
            {"Fill", {"By rows", "By columns"}}},
           // Array dùng Length, Matrix dùng hai số còn lại; panel chọn theo số output âm.
           {{"Length", arrayNumbers, "elements", 16}, {"Rows", matrixNumbers, "rows", 4}, {"Columns", matrixNumbers, "columns", 4}})
{
}

StateShape StateNode::shape() const
{
    const auto number = [&](StateNumber i) {
        const std::int64_t value = numbers()[i].value.value_or(0);
        return value < 0 || value > maxStateElements ? 0 : static_cast<int>(value);  // 0 = không hợp lệ
    };
    const bool matrix = choices()[Shape].selected == 1;
    return {matrix, matrix ? number(Rows) : number(Length), matrix ? number(Columns) : 1,
            elementBits[choices()[ElementSize].selected], choices()[ByteOrder].selected == 1,
            matrix && choices()[Fill].selected == 1};
}

std::string StateNode::label() const
{
    return shapeError(shape()).empty() ? "State " + shape().text() : "State";
}

void StateNode::choiceChanged()
{
    showChoice(Fill, choices()[Shape].selected == 1);
}

std::string StateNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    const StateShape wanted = shape();
    if (std::string error = shapeError(wanted); !error.empty())
        return error;
    if (connected[0]) {
        if (inputValue(0).size() != wanted.bytes())
            return wanted.text() + " needs " + byteCount(wanted.bytes()) + ", got " + byteCount(inputValue(0).size());
        out[0] = makeState(wanted, inputValue(0));
        return {};
    }
    Bytes data = inputValue(0);  // gõ tay thì luôn đủ: thiếu thì thêm 0
    data.resize(wanted.bytes());
    out[0] = makeState(wanted, data);
    return {};
}
