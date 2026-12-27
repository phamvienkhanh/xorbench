#include "nodes/nodes.h"
#include "core/inspect.h"
#include "nodes/wide.h"

#include <algorithm>

namespace {

// Dòng và cột (đếm theo ký tự UTF-8, từ 1) của byte thứ index.
std::string textPosition(const Bytes& text, std::size_t index)
{
    std::size_t line = 1;
    std::size_t column = 1;
    // Chỗ khác có thể nằm giữa một ký tự nhiều byte: lùi về đầu ký tự đó.
    while (index > 0 && index < text.size() && (text[index] & 0xC0) == 0x80)
        --index;
    for (std::size_t i = 0; i < index; ++i) {
        if (text[i] == '\n') {
            ++line;
            column = 1;
        } else if ((text[i] & 0xC0) != 0x80) {
            ++column;
        }
    }
    return "line " + std::to_string(line) + ", column " + std::to_string(column);
}

}  // namespace

CompareNode::CompareNode()
    : Node("Compare", BodyKind::Preview,
           {{"a", ValueType::Bytes, InputKind::Hex}, {"b", ValueType::Bytes, InputKind::Hex}},
           {{"result", ValueType::Bool}}, {},
           {{"Compare as", {"Bytes", "Text", "Number"}}, {"Condition", {"a = b", "a < b", "a > b"}, 0, false}})
{
}

void CompareNode::choiceChanged()
{
    constexpr ValueType types[] = {ValueType::Bytes, ValueType::Text, ValueType::Number};
    constexpr InputKind kinds[] = {InputKind::Hex, InputKind::Text, InputKind::Line};
    const int selected = choices()[0].selected;
    for (const int i : {0, 1})
        setInputType(i, types[selected], kinds[selected]);
    showChoice(1, selected == 2);
}

std::string CompareNode::label() const
{
    return "Compare " + choices()[choices()[0].selected == 2 ? 1 : 0].value();
}

std::string CompareNode::compareNumbers(Bytes& result)
{
    const WideInput a = parseWide(inputValue(0));
    const WideInput b = parseWide(inputValue(1));
    if (a.empty || b.empty) {
        setStatus("Enter a and b");
        return {};
    }
    if (!a.value || !b.value)
        return std::string(a.value ? "b" : "a") + " must be a whole number that fits in 64 bits";
    const int condition = choices()[1].selected;
    result = boolBytes(condition == 0 ? *a.value == *b.value : condition == 1 ? *a.value < *b.value : *a.value > *b.value);
    return {};
}

std::string CompareNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    if (choices()[0].selected == 2)
        return compareNumbers(out[0]);
    const Bytes& a = inputValue(0);
    const Bytes& b = inputValue(1);
    if (a.empty() && b.empty() && !connected[0] && !connected[1]) {
        setStatus("Enter a and b");
        return {};
    }
    if (a == b) {
        out[0] = boolBytes(true);
        return {};
    }
    out[0] = boolBytes(false);
    const auto index =
        static_cast<std::size_t>(std::mismatch(a.begin(), a.end(), b.begin(), b.end()).first - a.begin());
    std::string status = "First difference at "
                         + (choices()[0].selected == 1 ? textPosition(index < a.size() ? a : b, index)
                                                       : "byte " + std::to_string(index));
    if (a.size() != b.size())
        status += "\na: " + std::to_string(a.size()) + " bytes, b: " + std::to_string(b.size()) + " bytes";
    else if (choices()[0].selected == 0)
        status += "\n" + differentBits(a, b);
    setStatus(status);
    return {};
}
