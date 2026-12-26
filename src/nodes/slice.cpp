#include "nodes/nodes.h"

#include "nodes/parse.h"

// Ghép và cắt dữ liệu.

namespace {

constexpr int maxParts = 8;
constexpr int separatorInput = maxParts;

std::vector<InputPort> concatInputs()
{
    std::vector<InputPort> inputs;
    for (int i = 0; i < maxParts; ++i)
        inputs.push_back({std::string(1, static_cast<char>('a' + i)), ValueType::Bytes, InputKind::Hex, {}, i < 2});
    inputs.push_back({"separator", ValueType::Bytes, InputKind::Hex});
    return inputs;
}

// Vị trí byte bắt đầu của từng ký tự UTF-8, kèm vị trí cuối dữ liệu.
std::vector<std::size_t> characterStarts(const Bytes& text)
{
    std::vector<std::size_t> starts;
    for (std::size_t i = 0; i < text.size(); ++i)
        if (i == 0 || (text[i] & 0xC0) != 0x80)
            starts.push_back(i);
    starts.push_back(text.size());
    return starts;
}

}  // namespace

ConcatNode::ConcatNode()
    : Node("Concat", BodyKind::Preview, concatInputs(), {{"result", ValueType::Bytes}}, {},
           {{"Inputs", {"2", "3", "4", "5", "6", "7", "8"}}, {"Join as", {"Bytes", "Text"}}})
{
}

void ConcatNode::choiceChanged()
{
    for (int i = 0; i < maxParts; ++i)
        showInput(i, i < choices()[0].selected + 2);
    const bool text = choices()[1].selected == 1;
    for (int i = 0; i <= separatorInput; ++i)
        setInputType(i, text ? ValueType::Text : ValueType::Bytes, text ? InputKind::Text : InputKind::Hex);
    setOutputType(0, text ? ValueType::Text : ValueType::Bytes);
}

std::string ConcatNode::label() const
{
    return "Concat " + choices()[1].value();
}

std::string ConcatNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    const Bytes& separator = inputValue(separatorInput);
    for (int i = 0; i < maxParts && inputs()[i].visible; ++i) {
        if (i > 0)
            out[0].insert(out[0].end(), separator.begin(), separator.end());
        out[0].insert(out[0].end(), inputValue(i).begin(), inputValue(i).end());
    }
    return {};
}

SliceNode::SliceNode()
    : Node("Slice", BodyKind::Preview,
           {{"data", ValueType::Bytes, InputKind::Hex},
            {"start", ValueType::Text, InputKind::Line},
            {"length", ValueType::Text, InputKind::Line}},
           {{"result", ValueType::Bytes}}, {}, {{"Slice as", {"Bytes", "Text"}}})
{
}

void SliceNode::choiceChanged()
{
    const bool text = choices()[0].selected == 1;
    setInputType(0, text ? ValueType::Text : ValueType::Bytes, text ? InputKind::Text : InputKind::Hex);
    setOutputType(0, text ? ValueType::Text : ValueType::Bytes);
}

std::string SliceNode::label() const
{
    return "Slice " + choices()[0].value();
}

std::string SliceNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    const NumberInput startInput = parseNumber(inputValue(1));
    const NumberInput lengthInput = parseNumber(inputValue(2));
    if (!startInput.empty && !startInput.value)
        return "Start must be a whole number";
    if (!lengthInput.empty && (!lengthInput.value || *lengthInput.value < 0))
        return "Length must be a whole number, 0 or more";

    const Bytes& data = inputValue(0);
    if (data.empty() && !connected[0]) {
        setStatus("Enter data");
        return {};
    }

    // Ở chế độ Text mọi vị trí tính theo ký tự, để không cắt đôi một chữ nhiều byte.
    const bool text = choices()[0].selected == 1;
    const std::vector<std::size_t> starts = text ? characterStarts(data) : std::vector<std::size_t>{};
    const auto size = static_cast<std::int64_t>(text ? starts.size() - 1 : data.size());
    const std::string available = std::to_string(size) + (text ? " characters" : " bytes");

    const std::int64_t asked = startInput.value.value_or(0);
    if (asked > size || asked < -size)
        return "Start " + std::to_string(asked) + " is outside the data (" + available + ")";
    const std::int64_t start = asked < 0 ? size + asked : asked;
    const std::int64_t length = lengthInput.value.value_or(size - start);
    if (length > size - start)
        return "Only " + std::to_string(size - start) + " of " + std::to_string(length) + (text ? " characters" : " bytes")
               + " left after start";

    const auto at = [&](std::int64_t i) {
        const auto index = static_cast<std::size_t>(i);
        return data.begin() + static_cast<std::ptrdiff_t>(text ? starts[index] : index);
    };
    out[0].assign(at(start), at(start + length));
    setStatus(std::to_string(length) + " of " + available + ", from " + std::to_string(start));
    return {};
}
