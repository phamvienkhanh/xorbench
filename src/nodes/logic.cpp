#include "nodes/nodes.h"

#include <algorithm>
#include <charconv>
#include <cstdint>

// Các node tạo điều kiện (Check, Logic) và dùng điều kiện (Branch, Select).

namespace {

const char* missingCondition(bool connected)
{
    return connected ? "Condition has no result yet" : "Connect a condition";
}

bool isTrue(const Bytes& value)
{
    return !value.empty() && value[0] != 0;
}

}  // namespace

BranchNode::BranchNode()
    : Node("Branch", BodyKind::Preview,
           {{"condition", ValueType::Bool, InputKind::Data}, {"data", ValueType::Bytes, InputKind::Hex}},
           {{"true", ValueType::Bytes}, {"false", ValueType::Bytes}})
{
}

std::string BranchNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    if (inputValue(0).empty()) {
        // Chưa biết điều kiện thì không đi vào nhánh nào, kể cả nhánh false.
        setOutputState(0, OutputState::Waiting);
        setOutputState(1, OutputState::Waiting);
        setStatus(missingCondition(connected[0]));
        return {};
    }
    const int taken = isTrue(inputValue(0)) ? 0 : 1;
    out[taken] = inputValue(1);
    setOutputState(1 - taken, OutputState::Inactive);
    setStatus("Data goes to \"" + outputs()[taken].name + "\"");
    return {};
}

SelectNode::SelectNode()
    : Node("Select", BodyKind::Preview,
           {{"condition", ValueType::Bool, InputKind::Data},
            {"a", ValueType::Bytes, InputKind::Hex},
            {"b", ValueType::Bytes, InputKind::Hex}},
           {{"result", ValueType::Bytes}})
{
}

bool SelectNode::needsInput(int i) const
{
    return i == 0 || (!inputValue(0).empty() && i == (isTrue(inputValue(0)) ? 1 : 2));
}

std::string SelectNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    if (inputValue(0).empty()) {
        setOutputState(0, OutputState::Waiting);
        setStatus(missingCondition(connected[0]));
        return {};
    }
    const int chosen = isTrue(inputValue(0)) ? 1 : 2;
    out[0] = inputValue(chosen);
    setStatus("Using " + inputs()[chosen].name);
    return {};
}

namespace {

enum CheckKind { IsEmpty, Contains, StartsWith, LengthIs, LengthAtLeast, LengthAtMost };

}  // namespace

CheckNode::CheckNode()
    : Node("Check", BodyKind::Preview,
           {{"data", ValueType::Bytes, InputKind::Hex},
            {"value", ValueType::Bytes, InputKind::Hex, {}, false},
            {"length", ValueType::Text, InputKind::Text, {}, false}},
           {{"result", ValueType::Bool}}, {},
           {{"Condition", {"Is empty", "Contains", "Starts with", "Length is", "Length at least", "Length at most"}},
            {"Check as", {"Bytes", "Text"}}})
{
}

void CheckNode::choiceChanged()
{
    const int kind = choices()[0].selected;
    showInput(1, kind == Contains || kind == StartsWith);
    showInput(2, kind >= LengthIs);
    const bool text = choices()[1].selected == 1;
    for (const int i : {0, 1})
        setInputType(i, text ? ValueType::Text : ValueType::Bytes, text ? InputKind::Text : InputKind::Hex);
}

std::string CheckNode::label() const
{
    return "Check: " + choices()[0].value();
}

std::string CheckNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    const Bytes& data = inputValue(0);
    if (data.empty() && !connected[0]) {
        setStatus("Enter data");
        return {};
    }

    const int kind = choices()[0].selected;
    if (kind == IsEmpty) {
        out[0] = boolBytes(data.empty());
        return {};
    }

    if (kind == Contains || kind == StartsWith) {
        const Bytes& value = inputValue(1);
        // Dữ liệu nào cũng "chứa" chuỗi rỗng; trả về true ở đây sẽ mở nhầm nhánh.
        if (value.empty()) {
            setStatus("Enter a value to look for");
            return {};
        }
        if (kind == StartsWith) {
            out[0] = boolBytes(data.size() >= value.size() && std::equal(value.begin(), value.end(), data.begin()));
            return {};
        }
        const auto found = std::search(data.begin(), data.end(), value.begin(), value.end());
        out[0] = boolBytes(found != data.end());
        if (found != data.end())
            setStatus("Found at byte " + std::to_string(found - data.begin()));
        return {};
    }

    std::string text = toString(inputValue(2));
    text.erase(0, text.find_first_not_of(" \t\r\n"));
    text.erase(text.find_last_not_of(" \t\r\n") + 1);
    if (text.empty()) {
        setStatus("Enter a length in bytes");
        return {};
    }
    std::uint64_t length = 0;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), length);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size())
        return "Length must be a whole number";
    out[0] = boolBytes(kind == LengthIs        ? data.size() == length
                       : kind == LengthAtLeast ? data.size() >= length
                                               : data.size() <= length);
    setStatus("Data is " + std::to_string(data.size()) + " bytes");
    return {};
}

LogicNode::LogicNode()
    : Node("Logic", BodyKind::Preview,
           {{"a", ValueType::Bool, InputKind::Data}, {"b", ValueType::Bool, InputKind::Data}},
           {{"result", ValueType::Bool}}, {}, {{"Operation", {"AND", "OR", "NOT"}}})
{
}

void LogicNode::choiceChanged()
{
    showInput(1, choices()[0].value() != "NOT");
}

std::string LogicNode::label() const
{
    return choices()[0].value();
}

std::string LogicNode::compute(const std::vector<bool>& connected, std::vector<Bytes>& out)
{
    const std::string& operation = choices()[0].value();
    const bool one = operation == "NOT";
    if (inputValue(0).empty() || (!one && inputValue(1).empty())) {
        setStatus(missingCondition(connected[0] && (one || connected[1])));
        return {};
    }
    const bool a = isTrue(inputValue(0));
    const bool b = isTrue(inputValue(1));
    out[0] = boolBytes(one ? !a : operation == "AND" ? a && b : a || b);
    return {};
}
