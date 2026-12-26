#include "core/graph.h"

#include <algorithm>
#include <iterator>
#include <map>
#include <utility>

NodeId Graph::add(std::unique_ptr<Node> node)
{
    const NodeId id = nextId_++;
    nodes_.emplace(id, std::move(node));
    return id;
}

void Graph::restore(NodeId id, std::unique_ptr<Node> node)
{
    nodes_.emplace(id, std::move(node));
    nextId_ = std::max(nextId_, id + 1);
}

void Graph::remove(NodeId id)
{
    for (const Link& link : links_)
        if (link.from == id)
            nodes_.at(link.to)->dirty_ = true;
    std::erase_if(links_, [id](const Link& l) { return l.from == id || l.to == id; });
    nodes_.erase(id);
}

Node* Graph::find(NodeId id)
{
    const auto it = nodes_.find(id);
    return it == nodes_.end() ? nullptr : it->second.get();
}

bool Graph::canConnect(NodeId from, int fromPort, NodeId to, int toPort) const
{
    const auto source = nodes_.find(from);
    const auto target = nodes_.find(to);
    if (source == nodes_.end() || target == nodes_.end())
        return false;
    if (fromPort < 0 || fromPort >= static_cast<int>(source->second->outputs().size()))
        return false;
    if (toPort < 0 || toPort >= static_cast<int>(target->second->inputs().size()))
        return false;
    if (!compatible({from, fromPort, to, toPort}))
        return false;
    if (!source->second->outputs()[fromPort].visible || !target->second->inputs()[toPort].visible)
        return false;
    return target->second->inputs()[toPort].nextRound || !reaches(to, from);
}

bool Graph::connect(NodeId from, int fromPort, NodeId to, int toPort)
{
    if (!canConnect(from, fromPort, to, toPort))
        return false;

    disconnect(to, toPort);
    links_.push_back({from, fromPort, to, toPort});
    find(to)->dirty_ = true;
    updateGroupTypes();
    return true;
}

void Graph::disconnect(NodeId to, int toPort)
{
    const auto removed = std::erase_if(links_, [&](const Link& l) { return l.to == to && l.toPort == toPort; });
    if (removed == 0)
        return;
    nodes_.at(to)->dirty_ = true;
    updateGroupTypes();
}

// Kiểu của output thật ở đầu chuỗi các node chuyển tiếp, None nếu chuỗi chưa nối vào đâu.
ValueType Graph::sourceType(NodeId id, int port) const
{
    while (nodes_.at(id)->forwards()) {
        const Link* link = linkTo(id, port);
        if (link == nullptr)
            return ValueType::None;
        id = link->from;
        port = link->fromPort;
    }
    return nodes_.at(id)->outputs()[port].type;
}

// Output này đi tới (kể cả qua các node chuyển tiếp) một input bool hoặc number thì trả về kiểu đó, không thì None.
ValueType Graph::shortTarget(NodeId id, int port) const
{
    for (const Link& l : links_) {
        if (l.from != id || l.fromPort != port)
            continue;
        const Node& target = *nodes_.at(l.to);
        const ValueType type = target.forwards() ? shortTarget(l.to, l.toPort) : target.inputs()[l.toPort].type;
        if (isShort(type))
            return type;
    }
    return ValueType::None;
}

// Qua ranh giới nhóm thì xét hai đầu thật của dây, vì kiểu của port nhóm chỉ suy ra từ chúng.
bool Graph::compatible(const Link& link) const
{
    const Node& target = *nodes_.at(link.to);
    // Kiểu của port ra đi theo dây bên trong; dây bên ngoài không còn hợp thì tự ngắt.
    if (target.groupRole() == GroupRole::Outputs)
        return true;
    const ValueType to = target.forwards() ? shortTarget(link.to, link.toPort) : target.inputs()[link.toPort].type;
    const ValueType from = sourceType(link.from, link.fromPort);
    if (from != ValueType::None || !isShort(to))
        return canConvert(from, to);

    // Chưa có nguồn: một port không thể vừa là bool vừa là number.
    NodeId id = link.from;
    int port = link.fromPort;
    while (const Link* outer = linkTo(id, port)) {
        id = outer->from;
        port = outer->fromPort;
    }
    const ValueType other = shortTarget(id, port);
    return other == ValueType::None || other == to;
}

// Kiểu của port nhóm: theo dây ở bên trong nhóm, chưa có thì theo dây ở bên ngoài.
void Graph::updateGroupTypes()
{
    std::map<std::pair<NodeId, int>, ValueType> types;
    for (const auto& [id, node] : nodes_)
        if (node->forwards())
            for (int i = 0; i < static_cast<int>(node->inputs_.size()); ++i)
                types[{id, i}] = ValueType::None;
    if (types.empty())
        return;

    const auto typeOf = [&](NodeId id, int port, bool input) {
        const auto known = types.find({id, port});
        if (known != types.end())
            return known->second;
        return input ? nodes_.at(id)->inputs_[port].type : nodes_.at(id)->outputs_[port].type;
    };
    // Có nơi nhận bool hoặc number thì cả port phải là kiểu đó. unknown: có node nhận chưa rõ kiểu.
    const auto fromTargets = [&](NodeId id, int port, bool& unknown) {
        ValueType best = shortTarget(id, port);
        if (best != ValueType::None)
            return best;
        for (const Link& l : links_) {
            if (l.from != id || l.fromPort != port)
                continue;
            const ValueType type = typeOf(l.to, l.toPort, true);
            unknown = unknown || type == ValueType::None;
            if (best == ValueType::None)
                best = type;
        }
        return best;
    };
    const auto fromSource = [&](NodeId id, int port) {
        const Link* link = linkTo(id, port);
        return link == nullptr ? ValueType::None : typeOf(link->from, link->fromPort, false);
    };
    // Mỗi lượt chỉ điền thêm port chưa có kiểu, nên chắc chắn dừng.
    enum { Inner, InnerPartly, Outer };
    const auto fill = [&](int pass) {
        bool changed = false;
        for (auto& [key, type] : types) {
            if (type != ValueType::None)
                continue;
            const bool toTargets = (nodes_.at(key.first)->groupRole() == GroupRole::Inputs) == (pass != Outer);
            bool unknown = false;
            const ValueType found =
                toTargets ? fromTargets(key.first, key.second, unknown) : fromSource(key.first, key.second);
            if (found == ValueType::None || (unknown && pass == Inner))
                continue;
            type = found;
            changed = true;
        }
        return changed;
    };
    while (fill(Inner) || fill(InnerPartly) || fill(Outer)) {
    }

    for (const auto& [key, type] : types) {
        Node& node = *nodes_.at(key.first);
        InputPort& input = node.inputs_[key.second];
        if (input.type == type)
            continue;
        input.type = type;
        input.kind = type == ValueType::Bytes    ? InputKind::Hex
                     : type == ValueType::Text   ? InputKind::Text
                     : type == ValueType::Number ? InputKind::Line
                                                 : InputKind::Data;
        node.outputs_[key.second].type = type;
        node.dirty_ = true;
    }
}

void Graph::dropHiddenLinks()
{
    updateGroupTypes();
    // Lọc trên bản chụp: compatible() cũng đọc links_.
    std::vector<Link> kept;
    std::copy_if(links_.begin(), links_.end(), std::back_inserter(kept), [this](const Link& l) {
        Node& target = *nodes_.at(l.to);
        const OutputPort& output = nodes_.at(l.from)->outputs()[l.fromPort];
        const InputPort& input = target.inputs()[l.toPort];
        if (output.visible && input.visible && compatible(l))
            return true;
        target.dirty_ = true;
        return false;
    });
    if (kept.size() == links_.size())
        return;
    links_ = std::move(kept);
    dropHiddenLinks();  // mất dây có thể làm đổi kiểu port của nhóm
}

void Graph::moveOutputs(NodeId id, const std::vector<int>& moves)
{
    std::erase_if(links_, [&](Link& l) {
        if (l.from != id)
            return false;
        nodes_.at(l.to)->dirty_ = true;
        l.fromPort = moves[l.fromPort];
        return l.fromPort < 0;
    });
}

void Graph::moveInputs(NodeId id, const std::vector<int>& moves)
{
    std::erase_if(links_, [&](Link& l) {
        if (l.to != id)
            return false;
        l.toPort = moves[l.toPort];
        return l.toPort < 0;
    });
    nodes_.at(id)->dirty_ = true;
}

const Link* Graph::linkTo(NodeId to, int toPort) const
{
    const auto it = std::find_if(links_.begin(), links_.end(),
                                 [&](const Link& l) { return l.to == to && l.toPort == toPort; });
    return it == links_.end() ? nullptr : &*it;
}

// Có đường đi theo chiều dây từ `from` tới `target` không (kể cả from == target).
bool Graph::reaches(NodeId from, NodeId target) const
{
    if (from == target)
        return true;
    return std::any_of(links_.begin(), links_.end(),
                       [&](const Link& l) {
                           return l.from == from && !nodes_.at(l.to)->inputs()[l.toPort].nextRound && reaches(l.to, target);
                       });
}
