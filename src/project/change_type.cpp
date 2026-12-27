#include "project/change_type.h"

#include <algorithm>

namespace {

// Luật nối dây đầy đủ nằm trong Graph::connect(); đây chỉ để chọn port.
bool fits(ValueType from, ValueType to)
{
    return from == to || from == ValueType::None || to == ValueType::None || (!isStrict(from) && !isStrict(to));
}

// Thiết lập trùng tên thì giữ. Lựa chọn quyết định port nào hiện nên phải đặt trước khi ghép port.
void copySettings(const Node& from, Node& to)
{
    for (int i = 0; i < static_cast<int>(to.choices().size()); ++i)
        for (const Choice& choice : from.choices()) {
            const auto& options = to.choices()[i].options;
            const auto option = std::find(options.begin(), options.end(), choice.value());
            if (choice.label == to.choices()[i].label && option != options.end())
                to.setChoice(i, static_cast<int>(option - options.begin()));
        }
    for (int i = 0; i < static_cast<int>(to.numbers().size()); ++i)
        for (const Number& number : from.numbers())
            if (number.label == to.numbers()[i].label && number.value)
                to.setNumber(i, number.value);
    for (int i = 0; i < static_cast<int>(to.toggles().size()); ++i)
        for (const Toggle& toggle : from.toggles())
            if (toggle.label == to.toggles()[i].label && !toggle.actsOutside && !to.toggles()[i].actsOutside)
                to.setToggle(i, toggle.on);
    to.setName(from.name());
    to.setBypassed(from.bypassed());
}

// Port mới cho từng port cũ đang dùng: cùng tên trước, rồi tới port đầu tiên còn trống và hợp kiểu. -1 = không có.
template <class Ports>
std::vector<int> matchPorts(const Ports& from, const std::vector<bool>& used, const Ports& to, bool anyType)
{
    std::vector<int> found(from.size(), -1);
    std::vector<bool> taken(to.size(), false);
    for (const bool byName : {true, false})
        for (std::size_t i = 0; i < from.size(); ++i)
            for (std::size_t j = 0; used[i] && found[i] < 0 && j < to.size(); ++j)
                if (to[j].visible && !taken[j] && (!byName || from[i].name == to[j].name)
                    && (anyType || fits(from[i].type, to[j].type))) {
                    found[i] = static_cast<int>(j);
                    taken[j] = true;
                }
    return found;
}

struct Match {
    std::vector<int> inputs;
    std::vector<int> outputs;
};

Match match(const Graph& graph, NodeId id, const Node& to)
{
    const Node& from = *graph.nodes().at(id);
    std::vector<bool> inputs(from.inputs().size());
    std::vector<bool> outputs(from.outputs().size());
    for (std::size_t i = 0; i < inputs.size(); ++i)
        inputs[i] = !from.inputs()[i].local.empty();
    for (const Link& link : graph.links()) {
        if (link.to == id)
            inputs[static_cast<std::size_t>(link.toPort)] = true;
        if (link.from == id)
            outputs[static_cast<std::size_t>(link.fromPort)] = true;
    }
    return {matchPorts(from.inputs(), inputs, to.inputs(), to.adaptsType()),
            matchPorts(from.outputs(), outputs, to.outputs(), to.adaptsType())};
}

}  // namespace

bool canChangeType(const Graph& graph, NodeId id, std::unique_ptr<Node> to)
{
    const Node& from = *graph.nodes().at(id);
    const auto keepsPlace = [](const Node& node) {
        return node.groupRole() == GroupRole::None && node.body() != BodyKind::Note
               && std::none_of(node.inputs().begin(), node.inputs().end(), [](const InputPort& port) { return port.nextRound; });
    };
    if (!keepsPlace(from) || !keepsPlace(*to) || from.title() == to->title())
        return false;
    copySettings(from, *to);
    const Match ports = match(graph, id, *to);
    return std::none_of(graph.links().begin(), graph.links().end(), [&](const Link& link) {
        return (link.to == id && ports.inputs[static_cast<std::size_t>(link.toPort)] < 0)
               || (link.from == id && ports.outputs[static_cast<std::size_t>(link.fromPort)] < 0);
    });
}

TypeChange changeType(Graph& graph, std::vector<ProjectNode>& placed, NodeId id, int type, const std::vector<NodeType>& types)
{
    std::unique_ptr<Node> made = types[static_cast<std::size_t>(type)].make();
    const Node& from = *graph.nodes().at(id);
    copySettings(from, *made);
    const Match ports = match(graph, id, *made);
    for (std::size_t i = 0; i < ports.inputs.size(); ++i) {
        const int port = ports.inputs[i];
        if (port >= 0 && fits(from.inputs()[i].type, made->inputs()[static_cast<std::size_t>(port)].type))
            made->setLocal(port, from.inputs()[i].local);
    }

    std::vector<Link> links;
    for (const Link& link : graph.links())
        if (link.from == id || link.to == id)
            links.push_back(link);
    graph.remove(id);
    TypeChange change{graph.add(std::move(made))};
    for (const Link& link : links) {
        const bool in = link.to == id;
        const int port = in ? ports.inputs[static_cast<std::size_t>(link.toPort)] : ports.outputs[static_cast<std::size_t>(link.fromPort)];
        if (port < 0 || !(in ? graph.connect(link.from, link.fromPort, change.id, port) : graph.connect(change.id, port, link.to, link.toPort)))
            ++change.lost;
    }
    ProjectNode& node = *std::find_if(placed.begin(), placed.end(), [id](const ProjectNode& p) { return p.id == id; });
    node.id = change.id;
    node.type = type;
    return change;
}
