#include "nodes/nodes.h"

// Chữ nằm trong name(); kích thước và màu là number và choice nên được lưu, chép và undo như mọi node.
NoteNode::NoteNode()
    : Node("Note", BodyKind::Note, {}, {}, {}, {{"Color", {"Yellow", "Blue", "Green", "Red", "Purple", "Gray"}}},
           {{"width", -1, "", 280}, {"height", -1, "", 140}})
{
}
