#include "nodes/nodes.h"

// Khung của một nhóm. Hai node chuyển tiếp ở ranh giới của nó nằm ở core/group_end.h, xem project/group.h.

GroupNode::GroupNode() : Node("Group", BodyKind::Group, {}, {}) {}

std::string GroupNode::label() const
{
    return name().empty() ? title() : name();
}
