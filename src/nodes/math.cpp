#include "nodes/nodes.h"
#include "nodes/wide.h"

namespace {

enum Operation { Add, Subtract, Multiply, Divide, Modulo, And, Or, Xor, ShiftLeft, ShiftRight };

constexpr int maxDigits = 64;

}  // namespace

MathNode::MathNode()
    : Node("Math", BodyKind::Preview, {{"a", ValueType::Number, InputKind::Line}, {"b", ValueType::Number, InputKind::Line}},
           {{"result", ValueType::Number}}, {},
           {{"Operation",
             {"a + b", "a - b", "a * b", "a / b", "a mod b", "a AND b", "a OR b", "a XOR b", "a << b", "a >> b"}}})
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
    case And: result = a & b; break;
    case Or: result = a | b; break;
    case Xor: result = a ^ b; break;
    case ShiftLeft:
    case ShiftRight:
        if (b < 0 || b > 63)
            return "b must be 0 to 63";
        result = choices()[0].selected == ShiftLeft ? a << static_cast<int>(b) : a >> static_cast<int>(b);
        break;
    }
    if (overflow || !fitsNumber(result))
        return "The result does not fit in 64 bits";
    out[0] = toBytes(wideText(result));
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
