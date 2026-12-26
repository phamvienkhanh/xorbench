#include "nodes/nodes.h"

HexNode::HexNode()
    : Node("Hex", BodyKind::Hex, {{"data", ValueType::Bytes, InputKind::Hex}}, {{"data", ValueType::Bytes}})
{
}

std::string HexNode::compute(const std::vector<bool>&, std::vector<Bytes>&)
{
    passInput(0, 0);
    return {};
}
