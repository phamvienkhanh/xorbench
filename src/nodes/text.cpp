#include "nodes/nodes.h"

TextNode::TextNode()
    : Node("Text", BodyKind::Text, {{"text", ValueType::Text, InputKind::Text}}, {{"text", ValueType::Text}})
{
}

std::string TextNode::compute(const std::vector<bool>&, std::vector<Bytes>& out)
{
    out[0] = inputValue(0);  // giữ nguyên byte, kể cả khi không phải UTF-8
    if (toUtf8(out[0]) != toString(out[0]))
        setStatus("Some bytes are not UTF-8 text");
    return {};
}
