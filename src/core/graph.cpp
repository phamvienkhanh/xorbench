#include "core/graph.h"

#include <algorithm>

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
    if (!canConvert(source->second->outputs()[fromPort].type, target->second->inputs()[toPort].type))
        return false;
    if (!source->second->outputs()[fromPort].visible || !target->second->inputs()[toPort].visible)
        return false;
    return !reaches(to, from);
}

bool Graph::connect(NodeId from, int fromPort, NodeId to, int toPort)
{
    if (!canConnect(from, fromPort, to, toPort))
        return false;

    disconnect(to, toPort);
    links_.push_back({from, fromPort, to, toPort});
    find(to)->dirty_ = true;
    return true;
}

void Graph::disconnect(NodeId to, int toPort)
{
    const auto removed = std::erase_if(links_, [&](const Link& l) { return l.to == to && l.toPort == toPort; });
    if (removed > 0)
        nodes_.at(to)->dirty_ = true;
}

void Graph::dropHiddenLinks()
{
    std::erase_if(links_, [this](const Link& l) {
        Node& target = *nodes_.at(l.to);
        const OutputPort& output = nodes_.at(l.from)->outputs()[l.fromPort];
        const InputPort& input = target.inputs()[l.toPort];
        if (output.visible && input.visible && canConvert(output.type, input.type))
            return false;
        target.dirty_ = true;
        return true;
    });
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
                       [&](const Link& l) { return l.from == from && reaches(l.to, target); });
}
