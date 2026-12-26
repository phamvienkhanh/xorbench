#include "nodes/nodes.h"

#include "core/parse.h"

FlipBitsNode::FlipBitsNode()
    : Node("Flip Bits", BodyKind::Preview,
           {{"data", ValueType::Bytes, InputKind::Hex},
            {"byte", ValueType::Number, InputKind::Line, toBytes("0")},
            {"bit", ValueType::Number, InputKind::Line, toBytes("0")}},
           {{"result", ValueType::Bytes}}, {}, {{"Flip", {"One bit", "Whole byte"}}})
{
}

void FlipBitsNode::choiceChanged()
{
    showInput(2, choices()[0].selected == 0);
}

std::string FlipBitsNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    const Bytes& data = inputValue(0);
    if (data.empty()) {
        setStatus(connected[0] ? "No data" : "Enter data");
        return {};
    }
    const NumberInput byte = parseNumber(inputValue(1));
    if (!byte.value)
        return "byte must be a whole number";
    const auto size = static_cast<std::int64_t>(data.size());
    const std::int64_t index = *byte.value < 0 ? *byte.value + size : *byte.value;  // số âm đếm từ cuối
    if (index < 0 || index >= size)
        return "Byte " + std::to_string(*byte.value) + " is outside the data (" + std::to_string(size) + " bytes)";

    std::uint8_t mask = 0xFF;
    if (choices()[0].selected == 0) {
        const NumberInput bit = parseNumber(inputValue(2));
        if (!bit.value || *bit.value < 0 || *bit.value > 7)
            return "bit must be 0 to 7";
        mask = static_cast<std::uint8_t>(1 << *bit.value);
    }
    out[0] = data;
    const std::uint8_t before = data[index];
    out[0][index] = before ^ mask;
    const auto hex = [](std::uint8_t value) {
        return std::string{"0123456789abcdef"[value >> 4], "0123456789abcdef"[value & 15]};
    };
    setStatus("Byte " + std::to_string(index) + ": " + hex(before) + " -> " + hex(before ^ mask));
    return {};
}
