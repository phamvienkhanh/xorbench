#include "nodes/nodes.h"

// Send và Receive chỉ chuyển dữ liệu đi nguyên vẹn; ai gửi cho ai thì xem project/protocol.h.

SendNode::SendNode()
    : Node("Send", BodyKind::Preview, {{"data", ValueType::Bytes, InputKind::Hex}}, {{"message", ValueType::Bytes}}, {},
           {{"Type", {"Bytes", "Text"}}})
{
}

void SendNode::adoptType(ValueType type, bool fixed)
{
    const int selected = type == ValueType::Text ? 1 : 0;
    if (choices()[0].selected != selected)
        setChoice(0, selected);
    showChoice(0, !fixed);
}

void SendNode::choiceChanged()
{
    const bool text = choices()[0].selected == 1;
    setInputType(0, text ? ValueType::Text : ValueType::Bytes, text ? InputKind::Text : InputKind::Hex);
    setOutputType(0, text ? ValueType::Text : ValueType::Bytes);
}

std::string SendNode::compute(const std::vector<bool>&, std::vector<Bytes>&)
{
    passInput(0, 0);
    return {};
}

ReceiveNode::ReceiveNode()
    : Node("Receive", BodyKind::Preview, {{"message", ValueType::Bytes, InputKind::Data}}, {{"data", ValueType::Bytes}})
{
}

void ReceiveNode::adoptType(ValueType type, bool)
{
    const ValueType taken = type == ValueType::Text ? ValueType::Text : ValueType::Bytes;
    setInputType(0, taken, InputKind::Data);
    setOutputType(0, taken);
}

std::string ReceiveNode::compute(const std::vector<bool>& connected, std::vector<Bytes>&)
{
    if (connected[0])
        passInput(0, 0);
    else
        setOutputState(0, OutputState::Waiting);
    return {};
}
