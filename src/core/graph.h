#pragma once

#include <compare>
#include <map>
#include <memory>
#include <set>
#include <unordered_map>
#include <vector>

#include "core/node.h"

using NodeId = int;  // bắt đầu từ 1; 0 = không có

struct Link {
    NodeId from;
    int fromPort;
    NodeId to;
    int toPort;

    auto operator<=>(const Link&) const = default;
};

class Graph {
public:
    NodeId add(std::unique_ptr<Node> node);
    void restore(NodeId id, std::unique_ptr<Node> node);  // thêm lại node với id cũ, đang không dùng
    void remove(NodeId id);

    Node* find(NodeId id);
    const std::map<NodeId, std::unique_ptr<Node>>& nodes() const { return nodes_; }
    const std::vector<Link>& links() const { return links_; }

    // Port tồn tại, đang hiện, hợp kiểu và dây không tạo vòng lặp. Dây vào port nextRound thì được nối ngược.
    // Dây nối vào node adaptsType() làm nó đổi kiểu, nếu các dây khác của nó cho phép.
    // Port của nhóm lấy kiểu theo port mà nó nối tới, tự cập nhật khi dây đổi.
    bool canConnect(NodeId from, int fromPort, NodeId to, int toPort) const;

    // Trả về false nếu port không tồn tại, đang ẩn, sai kiểu hoặc tạo vòng lặp.
    // Input đã có dây thì dây cũ bị thay.
    bool connect(NodeId from, int fromPort, NodeId to, int toPort);
    void disconnect(NodeId to, int toPort);

    // Port của một node chưa thêm vào mà nối được với port này: input nếu port này là output, và ngược lại.
    // Ưu tiên port cùng kiểu. -1 nếu không có. fromInput: port này là input.
    int fittingPort(NodeId id, int port, bool fromInput, std::unique_ptr<Node> candidate);
    int fittingPort(NodeId id, int port, bool fromInput, NodeId candidate) const;  // node đã có trong sơ đồ
    void dropHiddenLinks();  // ngắt dây ở những port đang ẩn hoặc không còn hợp kiểu
    void moveOutputs(NodeId id, const std::vector<int>& moves);  // dây ở output i sang moves[i], -1 = ngắt
    void moveInputs(NodeId id, const std::vector<int>& moves);
    const Link* linkTo(NodeId to, int toPort) const;
    const std::vector<Link>& linksFrom(NodeId id) const;  // theo thứ tự nối

private:
    struct Origin {
        NodeId id;
        int port;
    };
    Origin origin(NodeId id, int port) const;
    bool undecided(NodeId id) const;
    bool undecided(NodeId id, std::set<NodeId>& seen) const;
    bool suits(NodeId id, int port, ValueType from, std::set<NodeId>& changing) const;
    void updateAdaptedTypes();
    bool reaches(NodeId from, NodeId target) const;
    ValueType sourceType(NodeId id, int port) const;
    ValueType sourceType(NodeId id, int port, std::set<NodeId>& seen) const;
    ValueType strictTarget(NodeId id, int port) const;
    bool compatible(const Link& link) const;
    void updateGroupTypes();
    std::set<NodeId> decided() const;  // các node adaptsType() đã có kiểu

    // links_ đổi thì phải đổi outgoing_ và incoming_ theo.
    void indexLinks();

    std::map<NodeId, std::unique_ptr<Node>> nodes_;
    std::vector<Link> links_;
    std::unordered_map<NodeId, std::vector<Link>> outgoing_;  // dây trong links_, tra theo node ở mỗi đầu
    std::unordered_map<NodeId, std::vector<Link>> incoming_;
    NodeId nextId_ = 1;
};
