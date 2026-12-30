#pragma once

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "core/graph.h"
#include "project/project.h"

// Các bên của giao thức: node nào thuộc bên nào, tin nhắn đi từ ai tới ai, và dữ liệu nào sang bên khác mà
// không được gửi. Mỗi cấp (ngoài cùng, hoặc bên trong một nhóm) được xét riêng, nhóm là một node.

struct NodeBox {
    float x;
    float y;
    float width;
    float height;
};

struct ProtocolWarning {
    NodeId node;               // node hiện trên canvas
    std::optional<Link> link;  // dây bị báo; không có = báo chính node
    std::string text;

    bool operator==(const ProtocolWarning&) const = default;
};

// Dữ liệu của một bên sang bên khác, xem project/sequence.h.
struct Crossing {
    NodeId node;  // node nhận hiện trên canvas
    Link link;    // dây đi vào node đó
    std::string from;
    std::string to;
    NodeId send;               // 0 = chưa được gửi
    std::vector<NodeId> via;  // các node ngoài khung ở giữa, theo chiều dữ liệu đi

    bool operator==(const Crossing&) const = default;
};

struct Protocol {
    std::map<NodeId, NodeId> frames;               // node -> khung Party chứa nó
    std::map<NodeId, std::string> parties;         // node -> tên bên của nó
    std::map<NodeId, std::set<std::string>> peers; // Send -> các bên nhận, Receive -> các bên gửi
    std::vector<ProtocolWarning> warnings;
    std::vector<Crossing> crossings;

    bool operator==(const Protocol&) const = default;
    const ProtocolWarning* warningOf(NodeId node) const;
    const ProtocolWarning* warningOf(const Link& link) const;
};

// Những cấp có Party, Send hoặc Receive. Chỉ các cấp này cần được xét.
std::set<NodeId> protocolLevels(const Graph& graph, const std::vector<ProjectNode>& placed);

// boxes: vị trí của mọi node ở các cấp trên.
Protocol checkProtocol(const Graph& graph, const std::vector<ProjectNode>& placed, const std::map<NodeId, NodeBox>& boxes);

std::string partyName(const Node& party);

// Đặt tên và màu cho một Party mới: Alice, Bob, ... tên đầu tiên chưa có khung nào dùng.
void introduceParty(const Graph& graph, Node& party);
