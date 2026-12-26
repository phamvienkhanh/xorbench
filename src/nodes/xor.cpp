#include "nodes/nodes.h"

#include <algorithm>

XorNode::XorNode()
    : Node("XOR", BodyKind::Preview,
           {{"a", ValueType::Bytes, InputKind::Hex}, {"b", ValueType::Bytes, InputKind::Hex}},
           {{"result", ValueType::Bytes}}, {{"Allow different lengths"}})
{
}

std::string XorNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    const Bytes& a = inputValue(0);
    const Bytes& b = inputValue(1);
    if (a.size() != b.size() && !toggles()[0].on)
        return "Lengths differ: a = " + std::to_string(a.size()) + " bytes, b = " + std::to_string(b.size())
               + " bytes";

    out[0].resize(std::min(a.size(), b.size()));
    for (std::size_t i = 0; i < out[0].size(); ++i)
        out[0][i] = a[i] ^ b[i];
    return {};
}
