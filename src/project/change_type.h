#pragma once

#include "project/project.h"

// Đổi một node sang loại khác mà giữ dây, giá trị và các thiết lập có ở cả hai loại.

// Có đổi được không, và mọi dây của node có chỗ nối ở loại mới không.
bool canChangeType(const Graph& graph, NodeId id, std::unique_ptr<Node> to);

struct TypeChange {
    NodeId id;     // node mới, nằm đúng chỗ của node cũ
    int lost = 0;  // số dây không nối lại được
};
TypeChange changeType(Graph& graph, std::vector<ProjectNode>& placed, NodeId id, int type, const std::vector<NodeType>& types);
