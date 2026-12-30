#pragma once

#include <functional>
#include <set>
#include <string>
#include <vector>

#include "core/graph.h"
#include "project/project.h"
#include "project/protocol.h"

// Bản tóm tắt dạng Markdown để dán vào ghi chép: từng node theo thứ tự dữ liệu đi qua, kèm lựa chọn, input,
// output và lỗi. ids là các node cần ghi, node bên trong một nhóm được chọn cũng được ghi.
std::string projectReport(const Graph& graph, const std::vector<ProjectNode>& placed, const std::set<NodeId>& ids,
                          const std::string& name, const std::function<std::string(NodeId)>& titleOf,
                          const Protocol& protocol = {});
