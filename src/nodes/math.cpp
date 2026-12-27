#include "nodes/nodes.h"
#include "nodes/wide.h"

namespace {

enum Operation { Add, Subtract, Multiply, Divide, Modulo };
enum ShiftOperation { ShiftLeft, ShiftRight, RotateLeft, RotateRight };

constexpr int maxDigits = 64;

}  // namespace

MathNode::MathNode()
    : Node("Math", BodyKind::Preview, {{"a", ValueType::Number, InputKind::Line}, {"b", ValueType::Number, InputKind::Line}},
           {{"result", ValueType::Number}}, {},
           {{"Operation", {"a + b", "a - b", "a * b", "a / b", "a mod b"}}})
{
}

std::string MathNode::label() const
{
    return "Math " + choices()[0].value();
}

std::string MathNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    const WideInput inputs[] = {parseWide(inputValue(0)), parseWide(inputValue(1))};
    if (inputs[0].empty || inputs[1].empty) {
        setStatus("Enter a and b");
        return {};
    }
    for (const int i : {0, 1})
        if (!inputs[i].value)
            return this->inputs()[i].name + " must be a whole number that fits in 64 bits";
    const Wide a = *inputs[0].value;
    const Wide b = *inputs[1].value;
    Wide result = 0;
    bool overflow = false;
    switch (choices()[0].selected) {
    case Add: result = a + b; break;
    case Subtract: result = a - b; break;
    case Multiply: overflow = __builtin_mul_overflow(a, b, &result); break;
    case Divide:
    case Modulo: {
        if (b == 0)
            return "Cannot divide by zero";
        // Số dư luôn từ 0 tới |b| - 1, kể cả khi a âm.
        const Wide rest = (a % b + (b < 0 ? -b : b)) % b;
        result = choices()[0].selected == Modulo ? rest : (a - rest) / b;
        break;
    }
    }
    if (overflow || !fitsNumber(result))
        return "The result does not fit in 64 bits";
    out[0] = toBytes(wideText(result));
    return {};
}

ShiftNode::ShiftNode()
    : Node("Shift / Rotate", BodyKind::Preview, {{"a", ValueType::Number, InputKind::Line}, {"b", ValueType::Number, InputKind::Line}},
           {{"result", ValueType::Number}}, {},
           {{"Operation", {"a << b", "a >> b", "a rotate left b", "a rotate right b"}}, bitsChoice(true)})
{
}

std::string ShiftNode::label() const
{
    return choices()[0].value() + " (" + std::to_string(bitsOf(choices()[1])) + " bits)";
}

std::string ShiftNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    const WideInput a = parseWide(inputValue(0));
    const WideInput b = parseWide(inputValue(1));
    if (a.empty || b.empty) {
        setStatus("Enter a and b");
        return {};
    }
    const int bits = bitsOf(choices()[1]);
    const Wide mask = (Wide{1} << bits) - 1;
    if (!a.value || *a.value < 0 || *a.value > mask)
        return outsideBits("a", bits);
    if (!b.value || *b.value < 0 || *b.value >= bits)
        return "b must be 0 to " + std::to_string(bits - 1);
    const Wide value = *a.value;
    const auto count = static_cast<int>(*b.value);
    // Bit bị đẩy ra ngoài: phép dịch thì bỏ, phép xoay thì đưa về đầu kia.
    Wide result = 0;
    switch (choices()[0].selected) {
    case ShiftLeft: result = value << count; break;
    case ShiftRight: result = value >> count; break;
    case RotateLeft: result = value << count | value >> (bits - count); break;
    case RotateRight: result = value >> count | value << (bits - count); break;
    }
    out[0] = toBytes(wideText(result & mask));
    return {};
}

NumberToTextNode::NumberToTextNode()
    : Node("Number to Text", BodyKind::Preview,
           {{"number", ValueType::Number, InputKind::Line}, {"digits", ValueType::Number, InputKind::Line, toBytes("1")}},
           {{"text", ValueType::Text}}, {}, {{"Base", {"Decimal", "Hex"}}})
{
}

std::string NumberToTextNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    const WideInput number = parseWide(inputValue(0));
    const WideInput digits = parseWide(inputValue(1));
    if (number.empty) {
        setStatus("Enter a number");
        return {};
    }
    if (!number.value)
        return "number must be a whole number that fits in 64 bits";
    if (!digits.value || *digits.value < 1 || *digits.value > maxDigits)
        return "digits must be 1 to " + std::to_string(maxDigits);
    out[0] = toBytes(wideText(*number.value, choices()[0].selected == 0 ? 10 : 16, static_cast<std::size_t>(*digits.value)));
    return {};
}
