#pragma once

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "core/graph.h"
#include "core/registry.h"
#include "project/project.h"

// Nhóm node. Mọi node ở chung một graph; nhóm chỉ quyết định node hiện ở đâu.
// Mỗi nhóm có một node khung (Shell) hiện bên ngoài, và bên trong có hai node chuyển tiếp:
// Inputs đưa dữ liệu từ ngoài vào, Outputs đưa dữ liệu ra. Khung không có port riêng:
// port bên trái của nó là input của Inputs, port bên phải là output của Outputs.

// Node hiện ra port này trên canvas: khung nhóm nếu port nằm ở mặt ngoài của nhóm.
template <class Items>
NodeId boxOf(const Graph& graph, const Items& placed, NodeId id, bool input)
{
    const GroupRole role = graph.nodes().at(id)->groupRole();
    if (role != (input ? GroupRole::Inputs : GroupRole::Outputs))
        return id;
    return std::find_if(placed.begin(), placed.end(), [id](const auto& p) { return p.id == id; })->group;
}

// Node Inputs hoặc Outputs của một nhóm.
template <class Items>
NodeId endOf(const Graph& graph, const Items& placed, NodeId group, GroupRole role)
{
    return std::find_if(placed.begin(), placed.end(), [&](const auto& p) {
               return p.group == group && graph.nodes().at(p.id)->groupRole() == role;
           })->id;
}

// ids và mọi node nằm trong các nhóm đó, kể cả nhóm lồng nhau.
template <class Items>
std::set<NodeId> withContents(const Items& placed, std::set<NodeId> ids)
{
    for (bool grown = true; grown;) {
        grown = false;
        for (const auto& p : placed)
            grown = (ids.contains(p.group) && ids.insert(p.id).second) || grown;
    }
    return ids;
}

// Những node có nút hành động (Generate, Write...) bên trong một nhóm, kể cả nhóm lồng nhau.
template <class Items>
std::vector<NodeId> actionsIn(const Graph& graph, const Items& placed, NodeId group)
{
    std::vector<NodeId> found;
    for (const NodeId id : withContents(placed, {group}))
        if (graph.nodes().at(id)->groupRole() == GroupRole::None && graph.nodes().at(id)->actionLabel() != nullptr)
            found.push_back(id);
    return found;
}

// Xếp lại để node phía trước đứng trước, ví dụ tạo khóa rồi mới ghi khóa ra file.
std::vector<NodeId> inFlowOrder(const Graph& graph, const std::vector<NodeId>& ids);

// Chạy hành động của các node trong hàng đợi, lần lượt từ đầu. Dừng ở node còn phải chờ một việc chạy nền
// phía trước nó, gọi lại sau để chạy tiếp. Node không chạy được (đang chờ input, ở nhánh tắt) thì bỏ qua.
void runQueued(Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types,
               std::vector<NodeId>& queue);

struct GroupResult {
    NodeId id = 0;      // khung của nhóm mới
    std::string error;  // rỗng = thành công
};

// Gom các node cùng một chỗ thành nhóm; dây đi qua ranh giới trở thành port.
GroupResult makeGroup(Graph& graph, std::vector<ProjectNode>& placed, const std::set<NodeId>& ids,
                      const std::vector<NodeType>& types);

// Bỏ nhóm, đưa các node bên trong ra ngoài. Trả về các node đó.
std::set<NodeId> ungroup(Graph& graph, std::vector<ProjectNode>& placed, NodeId group);

// Xóa node, nối thẳng dây vào của nó với dây ra khi node bỏ qua được (xem Node::bypassInput).
void removeAndReconnect(Graph& graph, std::vector<ProjectNode>& placed, const std::set<NodeId>& ids);

// Xóa node cùng những gì bên trong. Node Inputs và Outputs chỉ bị xóa cùng với nhóm.
void removeNodes(Graph& graph, std::vector<ProjectNode>& placed, const std::set<NodeId>& ids);

// Chép node cùng những gì bên trong sang target, có thể là chính graph đó. Trả về các bản sao của ids.
// wires: giữ cả dây giữa các node trong ids. Dây bên trong nhóm luôn được giữ.
std::set<NodeId> copyNodes(const Graph& source, std::vector<ProjectNode> from, const std::set<NodeId>& ids, bool wires,
                           Graph& target, std::vector<ProjectNode>& to, NodeId group, float shift,
                           const std::vector<NodeType>& types);

// Thêm một port vào node Inputs hoặc Outputs; false nếu đã đủ số port.
bool addPort(Node& end);
void removePort(Node& end, int port);

// Tên port mà mọi dây của node nguồn này cùng đi tới, ví dụ "key"; nhìn xuyên qua ranh giới nhóm.
// Rỗng nếu node không phải nguồn, các port khác tên nhau, hoặc tên port không nói lên điều gì (data, a, b).
std::string purposeOf(const Graph& graph, NodeId id);
