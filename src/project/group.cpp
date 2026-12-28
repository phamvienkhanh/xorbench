#include "project/group.h"

#include <functional>
#include <tuple>

#include "core/group_test.h"
#include "project/repeat.h"

namespace {

constexpr float nodeWidth = 200.0f;  // chỉ để ước lượng chỗ đặt node
constexpr float gap = 80.0f;

NodeId addNode(Graph& graph, std::vector<ProjectNode>& placed, const std::vector<NodeType>& types,
               const std::string& name, float x, float y, NodeId group)
{
    const auto type = std::find_if(types.begin(), types.end(), [&](const NodeType& t) { return t.name == name; });
    const NodeId id = graph.add(type->make());
    placed.push_back({id, static_cast<int>(type - types.begin()), x, y, group});
    return id;
}

void copyState(const Node& from, Node& to)
{
    for (int i = 0; i < static_cast<int>(from.choices().size()); ++i)
        to.setChoice(i, from.choices()[i].selected);
    for (int i = 0; i < static_cast<int>(from.inputs().size()); ++i) {
        to.setLocal(i, from.inputs()[i].local);
        to.setInputLabel(i, from.inputs()[i].label);
    }
    for (int i = 0; i < static_cast<int>(from.toggles().size()); ++i)
        to.setToggle(i, from.toggles()[i].on && !from.toggles()[i].actsOutside);  // bản sao không tự ghi file
    for (int i = 0; i < static_cast<int>(from.numbers().size()); ++i)
        to.setNumber(i, from.numbers()[i].value);
    for (int i = 0; i < static_cast<int>(from.outputs().size()); ++i)
        to.setOutputLabel(i, from.outputs()[i].label);
    to.setName(from.name());
    to.setBypassed(from.bypassed());
    to.setStored(from.stored());
}

std::set<NodeId> withoutEnds(const Graph& graph, std::set<NodeId> ids)
{
    std::erase_if(ids, [&](NodeId id) {
        const GroupRole role = graph.nodes().at(id)->groupRole();
        return role == GroupRole::Inputs || role == GroupRole::Outputs;
    });
    return ids;
}

// Có đường đi từ trong nhóm ra ngoài rồi quay lại nhóm không.
bool loopsBack(const Graph& graph, const std::set<NodeId>& inside)
{
    std::set<NodeId> outside;
    for (bool grown = true; grown;) {
        grown = false;
        for (const Link& l : graph.links()) {
            const bool fromOutside = outside.contains(l.from);
            if (!fromOutside && !inside.contains(l.from))
                continue;
            if (inside.contains(l.to)) {
                if (fromOutside)
                    return true;
                continue;
            }
            if (!graph.nodes().at(l.to)->inputs()[l.toPort].nextRound)
                grown = outside.insert(l.to).second || grown;
        }
    }
    return false;
}

// Tên chưa dùng ở port nào khác của node.
std::string freeLabel(const Node& end, const std::string& wanted)
{
    const auto used = [&](const std::string& label) {
        return std::any_of(end.inputs().begin(), end.inputs().end(),
                           [&](const InputPort& p) { return p.visible && p.label == label; });
    };
    std::string label = wanted;
    for (int i = 2; used(label); ++i)
        label = wanted + " " + std::to_string(i);
    return label;
}

// Thêm port có tên, trả về vị trí.
int namedPort(Node& end, const std::string& name)
{
    const std::string label = freeLabel(end, name);
    addPort(end);
    const int port = end.stored().back();
    end.setInputLabel(port, label);
    return port;
}

}  // namespace

bool addPort(Node& end)
{
    Bytes ports = end.stored();
    // Port mới nằm dưới cùng nếu còn chỗ, nếu không thì lấp chỗ trống.
    const auto limit = static_cast<int>(end.inputs().size());
    int port = ports.empty() ? 0 : *std::max_element(ports.begin(), ports.end()) + 1;
    if (port >= limit)
        for (port = 0; port < limit && end.inputs()[port].visible;)
            ++port;
    if (port >= limit)
        return false;
    ports.push_back(static_cast<std::uint8_t>(port));
    end.setStored(std::move(ports));
    return true;
}

void removePort(Node& end, int port)
{
    Bytes ports = end.stored();
    std::erase(ports, static_cast<std::uint8_t>(port));
    end.setLocal(port, {});
    end.setInputLabel(port, "");
    end.setStored(std::move(ports));
}

GroupResult makeGroup(Graph& graph, std::vector<ProjectNode>& placed, const std::set<NodeId>& ids,
                      const std::vector<NodeType>& types)
{
    const std::set<NodeId> members = withoutEnds(graph, ids);
    if (members.empty())
        return {0, "Select the nodes to group"};
    const std::set<NodeId> inside = withContents(placed, members);
    if (loopsBack(graph, inside))
        return {0, "Cannot group: a wire leaves these nodes and comes back. Select the nodes in between too"};

    // Một output bên ngoài nối vào nhiều input cùng kiểu thì dùng chung một port.
    std::vector<Link> entering;
    std::vector<Link> leaving;
    std::set<std::tuple<NodeId, int, ValueType>> sources;
    std::set<std::pair<NodeId, int>> results;
    const auto typeOf = [&](const Link& l) { return graph.nodes().at(l.to)->inputs()[l.toPort].type; };
    for (const Link& l : graph.links()) {
        if (inside.contains(l.to) && !inside.contains(l.from)) {
            entering.push_back(l);
            sources.emplace(l.from, l.fromPort, typeOf(l));
        } else if (inside.contains(l.from) && !inside.contains(l.to)) {
            leaving.push_back(l);
            results.emplace(l.from, l.fromPort);
        }
    }

    float left = 0;
    float right = 0;
    float top = 0;
    NodeId parent = 0;
    bool first = true;
    for (const ProjectNode& p : placed) {
        if (!members.contains(p.id))
            continue;
        left = first ? p.x : std::min(left, p.x);
        right = first ? p.x : std::max(right, p.x);
        top = first ? p.y : std::min(top, p.y);
        parent = p.group;
        first = false;
    }
    const NodeId shell = addNode(graph, placed, types, "Group", (left + right) * 0.5f, top, parent);
    const NodeId in = addNode(graph, placed, types, "Group Inputs", left - nodeWidth - gap, top, shell);
    const NodeId out = addNode(graph, placed, types, "Group Outputs", right + nodeWidth + gap, top, shell);
    const auto limit = graph.find(in)->inputs().size();
    if (sources.size() > limit || results.size() > limit) {
        removeNodes(graph, placed, {shell});
        return {0, "Cannot group: more than " + std::to_string(limit) + " wires on one side"};
    }
    for (ProjectNode& p : placed)
        if (members.contains(p.id))
            p.group = shell;

    std::map<std::tuple<NodeId, int, ValueType>, int> inPorts;
    for (const Link& l : entering) {
        const std::tuple key(l.from, l.fromPort, typeOf(l));
        const auto known = inPorts.find(key);
        const int port = known != inPorts.end()
                             ? known->second
                             : namedPort(*graph.find(in), graph.find(l.to)->inputs()[l.toPort].shownName());
        inPorts[key] = port;
        graph.connect(in, port, l.to, l.toPort);
        graph.connect(l.from, l.fromPort, in, port);
    }
    std::map<std::pair<NodeId, int>, int> outPorts;
    for (const Link& l : leaving) {
        const std::pair key(l.from, l.fromPort);
        const auto known = outPorts.find(key);
        const int port = known != outPorts.end()
                             ? known->second
                             : namedPort(*graph.find(out), graph.find(l.from)->outputs()[l.fromPort].shownName());
        outPorts[key] = port;
        graph.connect(l.from, l.fromPort, out, port);
        graph.connect(out, port, l.to, l.toPort);
    }
    return {shell, {}};
}

std::set<NodeId> ungroup(Graph& graph, std::vector<ProjectNode>& placed, NodeId group)
{
    const NodeId in = endOf(graph, placed, group, GroupRole::Inputs);
    const NodeId out = endOf(graph, placed, group, GroupRole::Outputs);
    // Nối thẳng qua từng node chuyển tiếp. Inputs trước, vì nó có thể nối thẳng tới Outputs.
    for (const NodeId end : {in, out}) {
        const std::vector<Link> links = graph.links();
        for (const Link& l : links) {
            if (l.from != end)
                continue;
            if (const Link* outer = graph.linkTo(end, l.fromPort)) {
                const Link source = *outer;
                graph.connect(source.from, source.fromPort, l.to, l.toPort);
            } else {
                // Giá trị nhập ở khung nhóm chuyển vào node bên trong.
                const Bytes local = graph.find(end)->inputs()[l.fromPort].local;
                graph.disconnect(l.to, l.toPort);
                if (!local.empty())
                    graph.find(l.to)->setLocal(l.toPort, local);
            }
        }
    }

    const ProjectNode shell = *std::find_if(placed.begin(), placed.end(), [&](const ProjectNode& p) { return p.id == group; });
    std::set<NodeId> members;
    float left = 0;
    float top = 0;
    for (const ProjectNode& p : placed) {
        if (p.group != group || p.id == in || p.id == out)
            continue;
        left = members.empty() ? p.x : std::min(left, p.x);
        top = members.empty() ? p.y : std::min(top, p.y);
        members.insert(p.id);
    }
    for (ProjectNode& p : placed) {
        if (!members.contains(p.id))
            continue;
        p.x += shell.x - left;
        p.y += shell.y - top;
        p.group = shell.group;
    }
    for (const NodeId id : {in, out, group})
        graph.remove(id);
    std::erase_if(placed, [&](const ProjectNode& p) { return p.id == in || p.id == out || p.id == group; });
    return members;
}

void removeAndReconnect(Graph& graph, std::vector<ProjectNode>& placed, const std::set<NodeId>& ids)
{
    // Từng node một, để dây đi xuyên qua cả một chuỗi node bị xóa.
    for (const NodeId id : ids) {
        const Node* node = graph.find(id);
        if (node == nullptr)  // đã bị xóa cùng nhóm của nó
            continue;
        const int through = node->bypassInput();
        if (const Link* into = through >= 0 ? graph.linkTo(id, through) : nullptr) {
            const Link source = *into;
            const std::vector<Link> leaving = graph.linksFrom(id);
            for (const Link& link : leaving)
                if (link.fromPort == 0)
                    graph.connect(source.from, source.fromPort, link.to, link.toPort);
        }
        removeNodes(graph, placed, {id});
    }
}

void removeNodes(Graph& graph, std::vector<ProjectNode>& placed, const std::set<NodeId>& ids)
{
    const std::set<NodeId> doomed = withContents(placed, withoutEnds(graph, ids));
    for (const NodeId id : doomed)
        graph.remove(id);
    std::erase_if(placed, [&](const ProjectNode& p) { return doomed.contains(p.id); });
}

std::set<NodeId> copyNodes(const Graph& source, std::vector<ProjectNode> from, const std::set<NodeId>& ids, bool wires,
                           Graph& target, std::vector<ProjectNode>& to, NodeId group, float shift,
                           const std::vector<NodeType>& types)
{
    const std::set<NodeId> top = withoutEnds(source, ids);
    const std::set<NodeId> all = withContents(from, top);
    const std::vector<Link> links = source.links();
    std::map<NodeId, NodeId> copies;
    for (const ProjectNode& p : from) {
        if (!all.contains(p.id))
            continue;
        const NodeId id = target.add(types[p.type].make());
        copyState(*source.nodes().at(p.id), *target.find(id));
        copies[p.id] = id;
        const float move = top.contains(p.id) ? shift : 0.0f;
        to.push_back({id, p.type, p.x + move, p.y + move, p.group, p.shape});
    }
    for (ProjectNode& p : to) {
        const auto original = std::find_if(copies.begin(), copies.end(), [&](const auto& c) { return c.second == p.id; });
        if (original != copies.end())
            p.group = top.contains(original->first) ? group : copies.at(p.group);
    }
    // Node thử nhóm đi theo bản sao của nhóm. Nhóm không được chép thì vẫn là nhóm cũ, nếu còn ở cùng sơ đồ.
    for (const auto& [from_, id] : copies)
        if (auto* const test = dynamic_cast<GroupTestNode*>(target.find(id)))
            test->mapGroups([&](std::int64_t group) {
                const auto found = std::find_if(copies.begin(), copies.end(), [&](const auto& c) { return c.first == group; });
                return found != copies.end() ? found->second : &source == &target ? static_cast<NodeId>(group) : 0;
            });
    for (const Link& l : links) {
        if (!all.contains(l.from) || !all.contains(l.to))
            continue;
        if (wires || !top.contains(boxOf(source, from, l.from, false)))
            target.connect(copies.at(l.from), l.fromPort, copies.at(l.to), l.toPort);
    }
    std::set<NodeId> made;
    for (const NodeId id : top)
        made.insert(copies.at(id));
    return made;
}

std::vector<NodeId> inFlowOrder(const Graph& graph, const std::vector<NodeId>& ids)
{
    std::vector<NodeId> ordered;
    std::set<NodeId> visited;
    const std::function<void(NodeId)> visit = [&](NodeId id) {
        if (!visited.insert(id).second)
            return;
        for (const Link& link : graph.links())
            if (link.to == id && !graph.nodes().at(id)->inputs()[link.toPort].nextRound)
                visit(link.from);
        if (std::find(ids.begin(), ids.end(), id) != ids.end())
            ordered.push_back(id);
    };
    for (const NodeId id : ids)
        visit(id);
    return ordered;
}

void runQueued(Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types,
               std::vector<NodeId>& queue)
{
    while (!queue.empty()) {
        const NodeId id = queue.front();
        if (Node* node = graph.find(id)) {
            std::set<NodeId> before{id};
            for (bool grown = true; grown;) {
                grown = false;
                for (const Link& link : graph.links())
                    grown = (before.contains(link.to) && !graph.find(link.to)->inputs()[link.toPort].nextRound
                             && before.insert(link.from).second)
                            || grown;
            }
            before.erase(id);
            if (std::any_of(before.begin(), before.end(), [&](NodeId b) { return graph.find(b)->busy(); }))
                return;
            node->runAction();
            evaluateGroups(graph, placed, types);
        }
        queue.erase(queue.begin());
    }
}

std::string purposeOf(const Graph& graph, NodeId id)
{
    const Node& source = *graph.nodes().at(id);
    if (!source.isSource() || (!source.inputs().empty() && graph.linkTo(id, 0) != nullptr))
        return {};
    std::set<std::string> names;
    const std::function<void(NodeId, int)> follow = [&](NodeId from, int port) {
        for (const Link& l : graph.links()) {
            if (l.from != from || l.fromPort != port)
                continue;
            const Node& target = *graph.nodes().at(l.to);
            const InputPort& input = target.inputs()[l.toPort];
            const bool border = target.groupRole() == GroupRole::Inputs || target.groupRole() == GroupRole::Outputs;
            if (border && input.label.empty())
                follow(l.to, l.toPort);
            else
                names.insert(input.shownName());
            // Tên do người dùng đặt thì luôn có nghĩa.
            if (!input.label.empty())
                continue;
            static const std::set<std::string> vague = {"data", "bytes", "text", "value", "number", "next", "start"};
            if (input.name.size() == 1 || vague.contains(input.name) || input.name.starts_with("field "))
                names.insert("");
        }
    };
    follow(id, 0);
    return names.size() == 1 ? *names.begin() : std::string();
}
