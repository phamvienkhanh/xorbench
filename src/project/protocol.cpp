#include "project/protocol.h"

#include <algorithm>
#include <utility>

#include "project/group.h"

namespace {

// Dữ liệu của một bên; send = 0 khi nó chưa được gửi.
struct Origin {
    std::string party;
    NodeId send;

    auto operator<=>(const Origin&) const = default;
};

struct Wire {
    NodeId from;
    NodeId to;
    Link link;
};

std::string joined(const std::set<std::string>& names)
{
    std::string text;
    for (const std::string& name : names)
        text += (text.empty() ? "" : ", ") + name;
    return text;
}

ProtocolRole roleOf(const Graph& graph, NodeId id)
{
    return graph.nodes().at(id)->protocolRole();
}

void findParties(const Graph& graph, const std::vector<NodeId>& level, const std::map<NodeId, NodeBox>& boxes, Protocol& result)
{
    for (const NodeId id : level) {
        if (graph.nodes().at(id)->body() == BodyKind::Note)
            continue;
        const NodeBox& box = boxes.at(id);
        const float x = box.x + box.width * 0.5f;
        const float y = box.y + box.height * 0.5f;
        float smallest = 0;
        for (const NodeId frame : level) {
            if (roleOf(graph, frame) != ProtocolRole::Party)
                continue;
            const NodeBox& area = boxes.at(frame);
            const float size = area.width * area.height;
            if (x < area.x || x >= area.x + area.width || y < area.y || y >= area.y + area.height
                || (result.frames.contains(id) && size >= smallest))
                continue;
            smallest = size;
            result.frames[id] = frame;
            result.parties[id] = partyName(*graph.nodes().at(frame));
        }
    }
}

void checkLevel(const Graph& graph, const std::vector<NodeId>& level, const std::vector<Wire>& wires, Protocol& result)
{
    const auto partyOf = [&](NodeId id) {
        const auto found = result.parties.find(id);
        return found == result.parties.end() ? std::string() : found->second;
    };
    std::map<NodeId, std::vector<const Wire*>> leaving;
    for (const Wire& wire : wires)
        leaving[wire.from].push_back(&wire);

    // Node ngoài khung không là của ai, nên dữ liệu đi qua nó vẫn là của các bên ở phía trước.
    std::map<NodeId, std::set<Origin>> passing;
    const auto given = [&](NodeId id) -> std::set<Origin> {
        const ProtocolRole role = roleOf(graph, id);
        if (const std::string party = partyOf(id); !party.empty())
            return {{party, role == ProtocolRole::Send ? id : 0}};
        // Send và Receive ngoài khung đã bị báo, không báo thêm những dây sau nó.
        return role == ProtocolRole::None ? passing[id] : std::set<Origin>{};
    };
    std::vector<NodeId> next = level;
    while (!next.empty()) {
        const NodeId id = next.back();
        next.pop_back();
        const std::set<Origin> data = given(id);
        for (const Wire* wire : leaving[id]) {
            if (!partyOf(wire->to).empty())
                continue;
            std::set<Origin>& at = passing[wire->to];
            const std::size_t before = at.size();
            at.insert(data.begin(), data.end());
            if (at.size() != before)
                next.push_back(wire->to);
        }
    }

    // Các node ngoài khung mà dữ liệu này đi qua trước khi tới `last`.
    const auto passedBy = [&](const Origin& origin, NodeId last) {
        std::vector<NodeId> path;
        std::vector<NodeId> back = {last};
        while (!back.empty()) {
            const NodeId id = back.front();
            back.erase(back.begin());
            if (!partyOf(id).empty() || !given(id).contains(origin) || std::ranges::find(path, id) != path.end())
                continue;
            path.push_back(id);
            for (const Wire& wire : wires)
                if (wire.to == id)
                    back.push_back(wire.from);
        }
        std::ranges::reverse(path);
        return path;
    };

    for (const NodeId id : level) {
        const ProtocolRole role = roleOf(graph, id);
        if ((role == ProtocolRole::Send || role == ProtocolRole::Receive) && partyOf(id).empty())
            result.warnings.push_back({id, std::nullopt, "Put this node inside a Party"});
    }
    for (const Wire& wire : wires) {
        const std::string party = partyOf(wire.to);
        if (party.empty())
            continue;
        const bool receives = roleOf(graph, wire.to) == ProtocolRole::Receive;
        std::set<std::string> unsent;
        bool unreceived = false;
        for (const Origin& origin : given(wire.from)) {
            if (origin.send != 0 && receives) {
                result.peers[wire.to].insert(origin.party);
                result.peers[origin.send].insert(party);
            } else if (origin.party == party) {
                continue;
            } else {
                if (origin.send == 0)
                    unsent.insert(origin.party);
                else
                    unreceived = true;
            }
            result.crossings.push_back({wire.to, wire.link, origin.party, party, origin.send, passedBy(origin, wire.from)});
        }
        if (!unsent.empty())
            result.warnings.push_back({wire.to, wire.link, joined(unsent) + "'s data reaches " + party + " without Send"});
        else if (unreceived)
            result.warnings.push_back({wire.to, wire.link, party + " uses a message without Receive"});
    }
}

}  // namespace

const ProtocolWarning* Protocol::warningOf(NodeId node) const
{
    const auto found = std::find_if(warnings.begin(), warnings.end(), [&](const ProtocolWarning& w) { return !w.link && w.node == node; });
    return found == warnings.end() ? nullptr : &*found;
}

const ProtocolWarning* Protocol::warningOf(const Link& link) const
{
    const auto found = std::find_if(warnings.begin(), warnings.end(), [&](const ProtocolWarning& w) { return w.link == link; });
    return found == warnings.end() ? nullptr : &*found;
}

std::set<NodeId> protocolLevels(const Graph& graph, const std::vector<ProjectNode>& placed)
{
    std::set<NodeId> levels;
    for (const ProjectNode& p : placed)
        if (roleOf(graph, p.id) != ProtocolRole::None)
            levels.insert(p.group);
    return levels;
}

Protocol checkProtocol(const Graph& graph, const std::vector<ProjectNode>& placed, const std::map<NodeId, NodeBox>& boxes)
{
    Protocol result;
    const std::set<NodeId> levels = protocolLevels(graph, placed);
    if (levels.empty())
        return result;
    std::map<NodeId, std::vector<NodeId>> nodes;
    std::map<NodeId, NodeId> levelOf;
    for (const ProjectNode& p : placed) {
        levelOf[p.id] = p.group;
        if (levels.contains(p.group))
            nodes[p.group].push_back(p.id);
    }
    std::map<NodeId, std::vector<Wire>> wires;
    for (const Link& link : graph.links()) {
        const NodeId from = boxOf(graph, placed, link.from, false);
        if (levels.contains(levelOf.at(from)))
            wires[levelOf.at(from)].push_back({from, boxOf(graph, placed, link.to, true), link});
    }
    for (const NodeId level : levels) {
        findParties(graph, nodes[level], boxes, result);
        checkLevel(graph, nodes[level], wires[level], result);
    }
    return result;
}

std::string partyName(const Node& party)
{
    return party.name().empty() ? party.title() : party.name();
}

void introduceParty(const Graph& graph, Node& party)
{
    std::set<std::string> used;
    for (const auto& [id, node] : graph.nodes())
        if (node->protocolRole() == ProtocolRole::Party)
            used.insert(node->name());
    const std::vector<std::string> names = {"Alice", "Bob", "Carol", "Dave"};
    int index = 0;
    const auto name = [&] {
        return index < static_cast<int>(names.size()) ? names[static_cast<std::size_t>(index)] : "Party " + std::to_string(index + 1);
    };
    while (used.contains(name()))
        ++index;
    party.setName(name());
    party.setChoice(0, (index + 1) % static_cast<int>(party.choices()[0].options.size()));
}
