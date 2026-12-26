#pragma once

#include <vector>

#include "core/group_end.h"
#include "core/graph.h"
#include "core/registry.h"
#include "project/project.h"

// Chạy một nhóm nhiều vòng. Lựa chọn nằm trên node Outputs của nhóm. Input và output cùng tên thì nối với nhau:
// kết quả của vòng này là input của vòng sau. Input kiểu number tên "round" nhận số thứ tự vòng.
// Khi lặp theo khối, output nào không đi vào vòng sau thì được ghép lại từ mọi vòng.
// Riêng bool và number không ghép được nên lấy của vòng cuối.

// Nhóm có khung `group` được lặp ra sao; on = false nếu không lặp.
RepeatPlan repeatPlan(const Graph& graph, const std::vector<ProjectNode>& placed, NodeId group);

// Input này cắt thành khối được: có dữ liệu bytes hoặc text và không dùng vào việc khác.
bool canSplit(const RepeatPlan& plan, const Node& in, int port);
// Output này là kết quả của mọi khối ghép lại.
bool joinsBlocks(const RepeatPlan& plan, const Node& out, int port);

// Như evaluate(), và chạy các nhóm lặp ở nền. Gọi evaluate() thường thì nhóm lặp chờ tới lần gọi hàm này.
void evaluateGroups(Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types);
