#pragma once

#include <vector>

#include "core/group_end.h"
#include "core/graph.h"
#include "core/registry.h"
#include "project/project.h"

// Chạy một nhóm nhiều vòng. Lựa chọn nằm trên node Outputs của nhóm. Node Previous Round bên trong giữ một giá trị
// cho vòng sau, node Round Number cho số thứ tự vòng; cả hai theo nhóm gần nhất đang bật Repeat.
// Output lấy của vòng cuối hoặc ghép lại từ mọi vòng. Riêng bool và number không ghép được nên luôn lấy của vòng cuối.

// Nhóm có khung `group` được lặp ra sao; on = false nếu không lặp.
RepeatPlan repeatPlan(const Graph& graph, const std::vector<ProjectNode>& placed, NodeId group);

// Input này cắt thành khối được, tức là có dữ liệu bytes hoặc text.
bool canSplit(const Node& in, int port);

// Như evaluate(), và chạy các nhóm lặp ở nền. Gọi evaluate() thường thì nhóm lặp chờ tới lần gọi hàm này.
void evaluateGroups(Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types);
