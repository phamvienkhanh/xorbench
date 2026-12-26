#include "nodes/nodes.h"

// Ghép, cắt và đo dữ liệu.

namespace {

constexpr int maxParts = 8;
constexpr int separatorInput = maxParts;

std::vector<InputPort> concatInputs()
{
    std::vector<InputPort> inputs;
    for (int i = 0; i < maxParts; ++i)
        inputs.push_back({std::string(1, static_cast<char>('a' + i)), ValueType::Bytes, InputKind::Hex, {}, i < 2, true});
    inputs.push_back({"separator", ValueType::Bytes, InputKind::Hex, {}, true, true});
    return inputs;
}

// "start", "start 2", ... Output đầu không đánh số, giống file project lưu khi Slice chỉ có một output.
std::string numbered(const std::string& name, int output)
{
    return output == 0 ? name : name + " " + std::to_string(output + 1);
}

std::vector<OutputPort> sliceOutputs()
{
    std::vector<OutputPort> outputs;
    for (int i = 0; i < maxParts; ++i)
        outputs.push_back({numbered("result", i), ValueType::Bytes, i == 0, true});
    return outputs;
}

std::vector<Number> sliceNumbers()
{
    std::vector<Number> numbers;
    for (int i = 0; i < maxParts; ++i) {
        numbers.push_back({numbered("start", i), i, "0"});
        numbers.push_back({numbered("length", i), i, "to the end"});
    }
    return numbers;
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
    : Node("Concat", BodyKind::Preview, concatInputs(), {{"result", ValueType::Bytes, true, true}}, {},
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
    : Node("Slice", BodyKind::Preview, {{"data", ValueType::Bytes, InputKind::Hex}}, sliceOutputs(), {},
           {{"Outputs", {"1", "2", "3", "4", "5", "6", "7", "8"}}, {"Slice as", {"Bytes", "Text"}}}, sliceNumbers())
{
}

void SliceNode::choiceChanged()
{
    const bool text = choices()[1].selected == 1;
    setInputType(0, text ? ValueType::Text : ValueType::Bytes, text ? InputKind::Text : InputKind::Hex);
    for (int i = 0; i < maxParts; ++i) {
        showOutput(i, i <= choices()[0].selected);
        setOutputType(i, text ? ValueType::Text : ValueType::Bytes);
    }
}

std::string SliceNode::label() const
{
    return "Slice " + choices()[1].value();
}

std::string SliceNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    const Bytes& data = inputValue(0);
    if (data.empty() && !connected[0]) {
        setStatus("Enter data");
        return {};
    }

    // Ở chế độ Text mọi vị trí tính theo ký tự, để không cắt đôi một chữ nhiều byte.
    const bool text = choices()[1].selected == 1;
    const std::vector<std::size_t> starts = text ? characterStarts(data) : std::vector<std::size_t>{};
    const auto size = static_cast<std::int64_t>(text ? starts.size() - 1 : data.size());
    const std::string unit = text ? " characters" : " bytes";
    const auto at = [&](std::int64_t i) {
        const auto index = static_cast<std::size_t>(i);
        return data.begin() + static_cast<std::ptrdiff_t>(text ? starts[index] : index);
    };

    for (int i = 0; i <= choices()[0].selected; ++i) {
        const std::string name = choices()[0].selected == 0 ? "" : outputs()[i].shownName() + ": ";
        const std::int64_t asked = numbers()[i * 2].value.value_or(0);
        if (asked > size || asked < -size)
            return name + "Start " + std::to_string(asked) + " is outside the data (" + std::to_string(size) + unit + ")";
        const std::int64_t start = asked < 0 ? size + asked : asked;
        const std::int64_t length = numbers()[i * 2 + 1].value.value_or(size - start);
        if (length < 0)
            return name + "Length must be 0 or more";
        if (length > size - start)
            return name + "Only " + std::to_string(size - start) + " of " + std::to_string(length) + unit
                   + " left after start";
        out[i].assign(at(start), at(start + length));
    }
    return {};
}

LengthNode::LengthNode()
    : Node("Length", BodyKind::Preview, {{"data", ValueType::Text, InputKind::Text}}, {{"length", ValueType::Number}},
           {}, {{"Input as", {"Bytes", "Text"}, 1}, {"Count", {"Bytes", "UTF-8 characters"}}})
{
}

void LengthNode::choiceChanged()
{
    const bool text = choices()[0].selected == 1;
    setInputType(0, text ? ValueType::Text : ValueType::Bytes, text ? InputKind::Text : InputKind::Hex);
    showChoice(1, text);
}

std::string LengthNode::label() const
{
    return countsCharacters() ? "Length in characters" : "Length in bytes";
}

std::string LengthNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    const Bytes& data = inputValue(0);
    if (data.empty() && !connected[0]) {
        setStatus("Enter data");
        return {};
    }
    // Đếm giống Slice, để kết quả khớp với start và length ở đó.
    const bool characters = countsCharacters();
    out[0] = toBytes(std::to_string(characters ? characterStarts(data).size() - 1 : data.size()));
    if (characters && toUtf8(data) != toString(data))
        setStatus("Some bytes are not UTF-8 text");
    return {};
}
