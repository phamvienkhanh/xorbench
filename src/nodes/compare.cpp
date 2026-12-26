#include "nodes/nodes.h"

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
           {{"result", ValueType::Bool}}, {}, {{"Compare as", {"Bytes", "Text"}}})
{
}

void CompareNode::choiceChanged()
{
    const bool text = choices()[0].selected == 1;
    for (const int i : {0, 1})
        setInputType(i, text ? ValueType::Text : ValueType::Bytes, text ? InputKind::Text : InputKind::Hex);
}

std::string CompareNode::label() const
{
    return "Compare " + choices()[0].value();
}

std::string CompareNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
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
    setStatus(status);
    return {};
}
