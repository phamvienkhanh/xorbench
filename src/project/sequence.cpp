#include "project/sequence.h"

#include <algorithm>
#include <map>
#include <set>
#include <utility>

#include "project/group.h"

namespace {

using Port = std::pair<NodeId, int>;

// Một tin nhắn: các mũi tên của nó, dữ liệu xuất phát từ đâu và tới những input nào.
struct Message {
    std::vector<SequenceArrow> arrows;
    Port start;
    std::vector<Port> ends;
    std::pair<float, float> place;  // y rồi x trên canvas, để xếp các tin nhắn không phụ thuộc nhau
};

using Leaving = std::map<NodeId, std::vector<Link>>;

// Hai đầu của nhóm chuyển từng port riêng; node khác thì mọi output đều phụ thuộc mọi input.
bool passesPorts(const Graph& graph, NodeId id)
{
    const GroupRole role = graph.nodes().at(id)->groupRole();
    return role == GroupRole::Inputs || role == GroupRole::Outputs;
}

// Mọi input mà dữ liệu ở `ends` đi tới.
std::set<Port> reachedFrom(const Graph& graph, const Leaving& leaving, const std::vector<Port>& ends)
{
    std::set<Port> reached(ends.begin(), ends.end());
    std::vector<Port> next = ends;
    while (!next.empty()) {
        const Port at = next.back();
        next.pop_back();
        const auto links = leaving.find(at.first);
        if (links == leaving.end())
            continue;
        const bool forwards = passesPorts(graph, at.first);
        for (const Link& link : links->second)
            if ((!forwards || link.fromPort == at.second) && reached.insert({link.to, link.toPort}).second)
                next.push_back({link.to, link.toPort});
    }
    return reached;
}

bool feeds(const Graph& graph, const std::set<Port>& reached, const Port& start)
{
    if (passesPorts(graph, start.first))
        return reached.contains(start);
    const auto first = reached.lower_bound({start.first, 0});
    return first != reached.end() && first->first == start.first;
}

std::string messageName(const Graph& graph, NodeId send)
{
    const Node& node = *graph.nodes().at(send);
    if (!node.name().empty())
        return node.name();
    const Link* link = graph.linkTo(send, 0);
    return link == nullptr ? node.inputs()[0].shownName() : graph.nodes().at(link->from)->outputs()[link->fromPort].shownName();
}

std::vector<std::string> columnsOf(const Graph& graph, const std::vector<ProjectNode>& placed, NodeId level)
{
    std::vector<const ProjectNode*> frames;
    for (const ProjectNode& p : placed)
        if (p.group == level && graph.nodes().at(p.id)->protocolRole() == ProtocolRole::Party)
            frames.push_back(&p);
    std::stable_sort(frames.begin(), frames.end(), [](const ProjectNode* a, const ProjectNode* b) { return a->x < b->x; });
    std::vector<std::string> columns;
    for (const ProjectNode* frame : frames)
        if (const std::string name = partyName(*graph.nodes().at(frame->id)); std::ranges::find(columns, name) == columns.end())
            columns.push_back(name);
    return columns;
}

}  // namespace

Sequence makeSequence(const Graph& graph, const std::vector<ProjectNode>& placed, const Protocol& protocol, NodeId level)
{
    std::map<NodeId, const ProjectNode*> places;
    for (const ProjectNode& p : placed)
        places[p.id] = &p;
    const auto placeOf = [&](NodeId id) { return std::pair(places.at(id)->y, places.at(id)->x); };

    std::map<NodeId, Message> sent;
    std::set<NodeId> crossed;  // Send có dữ liệu tới được bên khác, đúng cách hay không
    std::vector<Message> waiting;
    for (const Crossing& crossing : protocol.crossings) {
        const Link& link = crossing.link;
        if (places.at(crossing.node)->group != level)
            continue;
        crossed.insert(crossing.send);
        SequenceArrow arrow{0, crossing.from, crossing.to, "", "", "", link.from, link.fromPort, crossing.node};
        for (const NodeId id : crossing.via) {
            const Node& node = *graph.nodes().at(id);
            arrow.via += (arrow.via.empty() ? "" : ", ") + (node.name().empty() ? node.label() : node.name());
        }
        const Node& target = *graph.nodes().at(link.to);
        const bool receives = target.protocolRole() == ProtocolRole::Receive;
        if (crossing.send != 0 && receives) {
            arrow.name = messageName(graph, crossing.send);
            arrow.node = crossing.send;
            Message& message = sent[crossing.send];
            message.arrows.push_back(arrow);
            message.ends.push_back({link.to, link.toPort});
            continue;
        }
        arrow.fault = crossing.send == 0 ? "without Send" : "without Receive";
        arrow.name = crossing.send != 0 ? messageName(graph, crossing.send)
                     : receives         ? graph.nodes().at(link.from)->outputs()[link.fromPort].shownName()
                                        : target.inputs()[link.toPort].shownName();
        const Port start = crossing.send != 0 ? Port{crossing.send, 0} : Port{link.from, link.fromPort};
        waiting.push_back({{arrow}, start, {{link.to, link.toPort}}, placeOf(boxOf(graph, placed, start.first, false))});
    }
    for (const auto& [id, party] : protocol.parties)
        if (graph.nodes().at(id)->protocolRole() == ProtocolRole::Send && places.at(id)->group == level && !crossed.contains(id))
            sent[id].arrows.push_back({0, party, "", messageName(graph, id), "", "", id, 0, id});
    for (auto& [id, message] : sent) {
        message.start = {id, 0};
        message.place = placeOf(id);
        waiting.push_back(std::move(message));
    }
    std::stable_sort(waiting.begin(), waiting.end(), [](const Message& a, const Message& b) { return a.place < b.place; });

    Leaving leaving;
    for (const Link& link : graph.links())
        if (!graph.nodes().at(link.to)->inputs()[link.toPort].nextRound)  // vòng lặp quay về vòng sau
            leaving[link.from].push_back(link);
    std::vector<std::set<Port>> reached;
    for (const Message& message : waiting)
        reached.push_back(reachedFrom(graph, leaving, message.ends));

    Sequence sequence{columnsOf(graph, placed, level), {}};
    std::vector<bool> done(waiting.size());
    int number = 0;
    for (std::size_t count = 0; count < waiting.size(); ++count) {
        const auto ready = [&](std::size_t i) {
            for (std::size_t j = 0; j < waiting.size(); ++j)
                if (!done[j] && j != i && feeds(graph, reached[j], waiting[i].start))
                    return false;
            return true;
        };
        // Dây không tạo vòng, nên luôn có tin nhắn tới lượt.
        std::size_t next = 0;
        while (done[next] || !ready(next))
            ++next;
        done[next] = true;
        if (waiting[next].arrows.front().fault.empty())
            ++number;
        for (SequenceArrow& arrow : waiting[next].arrows) {
            arrow.number = arrow.fault.empty() ? number : 0;
            sequence.arrows.push_back(std::move(arrow));
        }
    }
    return sequence;
}
