#include "nodes/nodes.h"

namespace {

Choice colorChoice()
{
    return {"Color", {"Yellow", "Blue", "Green", "Red", "Purple", "Gray"}};
}

}  // namespace

// Chữ nằm trong name(); kích thước và màu là number và choice nên được lưu, chép và undo như mọi node.
NoteNode::NoteNode()
    : Node("Note", BodyKind::Note, {}, {}, {}, {colorChoice()},
           {{"width", -1, "", 280}, {"height", -1, "", 140}})
{
}

PartyNode::PartyNode()
    : Node("Party", BodyKind::Note, {}, {}, {}, {colorChoice()}, {{"width", -1, "", 560}, {"height", -1, "", 440}})
{
}
