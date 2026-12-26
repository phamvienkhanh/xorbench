#include "nodes/nodes.h"

HexNode::HexNode()
    : Node("Hex", BodyKind::Hex, {{"data", ValueType::Bytes, InputKind::Hex}}, {{"data", ValueType::Bytes}})
{
}

std::string HexNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    out[0] = inputValue(0);
    return {};
}
