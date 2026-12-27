#include "core/graph.h"

#include <algorithm>
#include <functional>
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
    for (const Link& link : linksFrom(id))
        nodes_.at(link.to)->dirty_ = true;
    if (outgoing_.contains(id) || incoming_.contains(id)) {
        std::erase_if(links_, [id](const Link& l) { return l.from == id || l.to == id; });
        for (const Link& link : linksFrom(id))
            std::erase(incoming_[link.to], link);
        if (const auto in = incoming_.find(id); in != incoming_.end())
            for (const Link& link : in->second)
                std::erase(outgoing_[link.from], link);
        outgoing_.erase(id);
        incoming_.erase(id);
    }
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
    const Link link{from, fromPort, to, toPort};
    links_.push_back(link);
    outgoing_[from].push_back(link);
    incoming_[to].push_back(link);
    find(to)->dirty_ = true;
    // Kiểu của các node adaptsType() chỉ đi theo dây giữa chúng, kể cả qua ranh giới nhóm.
    const auto passes = [this](NodeId id) { return nodes_.at(id)->adaptsType() || nodes_.at(id)->forwards(); };
    if (passes(from) || passes(to))
        updateAdaptedTypes();
    updateGroupTypes();
    return true;
}

void Graph::disconnect(NodeId to, int toPort)
{
    const Link* const found = linkTo(to, toPort);
    if (found == nullptr)
        return;
    const Link link = *found;
    std::erase(links_, link);
    std::erase(outgoing_[link.from], link);
    std::erase(incoming_[to], link);
    nodes_.at(to)->dirty_ = true;
    updateGroupTypes();
}

int Graph::fittingPort(NodeId id, int port, bool fromInput, std::unique_ptr<Node> candidate)
{
    // Tạm đặt node vào sơ đồ để dùng đúng luật nối dây.
    const NodeId probe = nextId_;
    nodes_.emplace(probe, std::move(candidate));
    const int found = fittingPort(id, port, fromInput, probe);
    nodes_.erase(probe);
    return found;
}

int Graph::fittingPort(NodeId id, int port, bool fromInput, NodeId candidate) const
{
    const Node& node = *nodes_.at(candidate);
    const Node& end = *nodes_.at(id);
    const ValueType type = fromInput ? end.inputs()[port].type : end.outputs()[port].type;
    int best = -1;
    for (int i = 0; i < static_cast<int>(fromInput ? node.outputs().size() : node.inputs().size()); ++i) {
        if (fromInput ? !canConnect(candidate, i, id, port) : !canConnect(id, port, candidate, i))
            continue;
        const ValueType own = fromInput ? node.outputs()[i].type : node.inputs()[i].type;
        if (own == ValueType::None)  // port nhóm chưa nối vào đâu ở bên trong
            continue;
        if (own == type)
            return i;
        if (best < 0)
            best = i;
    }
    return best;
}

// Đi ngược qua các node chuyển tiếp tới output thật, hoặc tới port đầu tiên chưa nối vào đâu.
Graph::Origin Graph::origin(NodeId id, int port) const
{
    while (nodes_.at(id)->forwards()) {
        const Link* link = linkTo(id, port);
        if (link == nullptr)
            break;
        id = link->from;
        port = link->fromPort;
    }
    return {id, port};
}

// Kiểu của output thật ở đầu chuỗi các node chuyển tiếp, None nếu chưa có hoặc còn đổi được.
ValueType Graph::sourceType(NodeId id, int port) const
{
    std::set<NodeId> seen;
    return sourceType(id, port, seen);
}

ValueType Graph::sourceType(NodeId id, int port, std::set<NodeId>& seen) const
{
    const Origin source = origin(id, port);
    const Node& node = *nodes_.at(source.id);
    return node.forwards() || undecided(source.id, seen) ? ValueType::None : node.outputs()[source.port].type;
}

// Node adaptsType() chưa có dữ liệu nào nên kiểu của nó còn đổi được.
bool Graph::undecided(NodeId id) const
{
    std::set<NodeId> seen;
    return undecided(id, seen);
}

// seen: các node đã xét. Gặp một node đã có kiểu là cả chuỗi phía sau nó có kiểu và việc tìm dừng ngay,
// nên node gặp lại lần nữa chắc chắn chưa có kiểu. Không nhớ thì số đường đi có thể tăng gấp đôi sau mỗi node.
bool Graph::undecided(NodeId id, std::set<NodeId>& seen) const
{
    const Node& node = *nodes_.at(id);
    if (!node.adaptsType())
        return false;
    if (!seen.insert(id).second)
        return true;
    for (int i = 0; i < static_cast<int>(node.inputs().size()); ++i) {
        const Link* link = linkTo(id, i);
        if (link == nullptr ? !node.inputs()[i].local.empty() : sourceType(link->from, link->fromPort, seen) != ValueType::None)
            return false;
    }
    return true;
}

// Output này đi tới (kể cả qua các node chuyển tiếp) một input chỉ nhận một kiểu thì trả về kiểu đó, không thì None.
ValueType Graph::strictTarget(NodeId id, int port) const
{
    for (const Link& l : linksFrom(id)) {
        if (l.fromPort != port)
            continue;
        const Node& target = *nodes_.at(l.to);
        const ValueType type = target.forwards() ? strictTarget(l.to, l.toPort) : target.inputs()[l.toPort].type;
        if (isStrict(type))
            return type;
    }
    return ValueType::None;
}

// Input này, và mọi nơi nó dẫn tới qua ranh giới nhóm, nhận được kiểu `from` không.
// changing: các node adaptsType() sẽ phải đổi sang kiểu đó.
bool Graph::suits(NodeId id, int port, ValueType from, std::set<NodeId>& changing) const
{
    const Node& node = *nodes_.at(id);
    const auto suitsTargets = [&](int output) {
        const std::vector<Link>& links = linksFrom(id);
        return std::all_of(links.begin(), links.end(), [&](const Link& l) {
            return l.fromPort != output || suits(l.to, l.toPort, from, changing);
        });
    };
    if (node.forwards())
        return suitsTargets(port);
    if (!node.adaptsType())
        return canConvert(from, node.inputs()[port].type);
    // Cổng logic đưa ra state thì phải còn một input là state.
    if (!isStrict(from) && node.outputs()[0].type == ValueType::State && strictTarget(id, 0) == ValueType::State) {
        bool other = false;
        for (int i = 0; i < static_cast<int>(node.inputs().size()); ++i)
            if (const Link* link = i == port ? nullptr : linkTo(id, i); link != nullptr)
                other = other || sourceType(link->from, link->fromPort) == ValueType::State;
        if (!other)
            return false;
    }
    if (sameFamily(from, node.inputs()[port].type) || !changing.insert(id).second)
        return true;
    for (int i = 0; i < static_cast<int>(node.inputs().size()); ++i) {
        const Link* link = i == port ? nullptr : linkTo(id, i);
        if (link == nullptr || changing.contains(origin(link->from, link->fromPort).id))
            continue;
        const ValueType other = sourceType(link->from, link->fromPort);
        if (other != ValueType::None && !sameFamily(other, from))
            return false;
    }
    return suitsTargets(0);
}

// Qua ranh giới nhóm thì xét hai đầu thật của dây, vì kiểu của port nhóm chỉ suy ra từ chúng.
bool Graph::compatible(const Link& link) const
{
    const Node& target = *nodes_.at(link.to);
    // Kiểu của port ra đi theo dây bên trong; dây bên ngoài không còn hợp thì tự ngắt.
    if (target.groupRole() == GroupRole::Outputs)
        return true;
    if (const ValueType from = sourceType(link.from, link.fromPort); from != ValueType::None) {
        std::set<NodeId> changing;
        return suits(link.to, link.toPort, from, changing);
    }

    // Chưa có nguồn: một port không thể vừa là bool vừa là number.
    const ValueType to = target.forwards()     ? strictTarget(link.to, link.toPort)
                         : undecided(link.to) ? ValueType::None
                                              : target.inputs()[link.toPort].type;
    if (!isStrict(to))
        return true;
    const Origin source = origin(link.from, link.fromPort);
    const ValueType other = strictTarget(source.id, source.port);
    return other == ValueType::None || other == to;
}

// Cùng nghĩa với !undecided(), nhưng tính một lần cho cả sơ đồ: đi xuôi từ những node có dữ liệu.
std::set<NodeId> Graph::decided() const
{
    std::set<NodeId> known;
    std::vector<NodeId> next;
    for (const auto& [id, node] : nodes_) {
        for (int i = 0; node->adaptsType() && i < static_cast<int>(node->inputs().size()); ++i) {
            const Link* link = linkTo(id, i);
            bool has = !node->inputs()[i].local.empty();
            if (link != nullptr) {
                const Origin source = origin(link->from, link->fromPort);
                const Node& from = *nodes_.at(source.id);
                has = !from.forwards() && !from.adaptsType() && from.outputs()[source.port].type != ValueType::None;
            }
            if (has) {
                known.insert(id);
                next.push_back(id);
                break;
            }
        }
    }
    const std::function<void(NodeId, int)> spread = [&](NodeId from, int port) {
        for (const Link& l : linksFrom(from)) {
            if (l.fromPort != port)
                continue;
            const Node& to = *nodes_.at(l.to);
            if (to.forwards())
                spread(l.to, l.toPort);
            else if (to.adaptsType() && known.insert(l.to).second)
                next.push_back(l.to);
        }
    };
    while (!next.empty()) {
        const NodeId id = next.back();
        next.pop_back();
        spread(id, 0);
    }
    return known;
}

// Kiểu của các node adaptsType(): theo dây nối vào, chưa có dữ liệu nào thì theo nơi nó nối tới.
void Graph::updateAdaptedTypes()
{
    const std::set<NodeId> known = decided();
    const auto typeFrom = [&](const Link& link) {
        const Origin source = origin(link.from, link.fromPort);
        const Node& node = *nodes_.at(source.id);
        const bool open = node.forwards() || (node.adaptsType() && !known.contains(source.id));
        return open ? ValueType::None : node.outputs()[source.port].type;
    };
    const auto wanted = [&](NodeId id) -> std::optional<ValueType> {
        const Node& node = *nodes_.at(id);
        std::optional<ValueType> type;
        for (int i = 0; i < static_cast<int>(node.inputs().size()); ++i) {
            const Link* link = linkTo(id, i);
            const ValueType source = link == nullptr ? ValueType::None : typeFrom(*link);
            if (source == ValueType::None)
                continue;
            if (type && !sameFamily(*type, source))
                return node.outputs()[0].type;  // dây không hợp sẽ bị ngắt, xem dropHiddenLinks()
            const bool state = type == ValueType::State || source == ValueType::State;
            type = state ? ValueType::State : type && *type != source ? ValueType::Bytes : source;
        }
        if (type || known.contains(id))
            return type;
        const std::function<std::optional<ValueType>(NodeId, int)> target = [&](NodeId from, int port) {
            std::optional<ValueType> found;
            for (const Link& l : linksFrom(from)) {
                if (found || l.fromPort != port)
                    continue;
                const Node& to = *nodes_.at(l.to);
                if (to.forwards())
                    found = target(l.to, l.toPort);
                else if (to.adaptsType())
                    found = to.inputs()[l.toPort].type;
            }
            return found;
        };
        const ValueType needed = strictTarget(id, 0);
        return needed != ValueType::None ? needed : target(id, 0);
    };
    // Node này đổi kiểu thì node kề nó có thể đổi theo; mỗi lượt đi được ít nhất một node.
    bool changed = true;
    for (std::size_t round = 0; changed && round <= nodes_.size(); ++round) {
        changed = false;
        for (const auto& [id, node] : nodes_) {
            if (!node->adaptsType())
                continue;
            const std::optional<ValueType> type = wanted(id);
            const ValueType before = node->outputs()[0].type;
            node->adoptType(type.value_or(before), type.has_value());
            changed = changed || node->outputs()[0].type != before;
        }
    }
    // Cổng đưa ra state nhận state ở input này và bytes ở input kia, nên kiểu của từng input theo dây của nó.
    for (const auto& [id, node] : nodes_) {
        if (!node->adaptsType() || node->outputs()[0].type != ValueType::State)
            continue;
        for (int i = 0; i < static_cast<int>(node->inputs_.size()); ++i) {
            const Link* link = linkTo(id, i);
            const bool state = link != nullptr && typeFrom(*link) == ValueType::State;
            InputPort& input = node->inputs_[i];
            if (state == (input.type == ValueType::State))
                continue;
            input.type = state ? ValueType::State : ValueType::Bytes;
            input.kind = state ? InputKind::Data : InputKind::Hex;
            node->dirty_ = true;
        }
    }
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
    // Có nơi chỉ nhận một kiểu thì cả port phải là kiểu đó. unknown: có node nhận chưa rõ kiểu.
    const auto fromTargets = [&](NodeId id, int port, bool& unknown) {
        ValueType best = strictTarget(id, port);
        if (best != ValueType::None)
            return best;
        for (const Link& l : linksFrom(id)) {
            if (l.fromPort != port)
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
    updateAdaptedTypes();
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
    indexLinks();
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
    indexLinks();
}

void Graph::moveInputs(NodeId id, const std::vector<int>& moves)
{
    std::erase_if(links_, [&](Link& l) {
        if (l.to != id)
            return false;
        l.toPort = moves[l.toPort];
        return l.toPort < 0;
    });
    indexLinks();
    nodes_.at(id)->dirty_ = true;
}

const Link* Graph::linkTo(NodeId to, int toPort) const
{
    const auto links = incoming_.find(to);
    if (links == incoming_.end())
        return nullptr;
    const auto it = std::find_if(links->second.begin(), links->second.end(), [&](const Link& l) { return l.toPort == toPort; });
    return it == links->second.end() ? nullptr : &*it;
}

const std::vector<Link>& Graph::linksFrom(NodeId id) const
{
    static const std::vector<Link> none;
    const auto links = outgoing_.find(id);
    return links == outgoing_.end() ? none : links->second;
}

void Graph::indexLinks()
{
    outgoing_.clear();
    incoming_.clear();
    for (const Link& link : links_) {
        outgoing_[link.from].push_back(link);
        incoming_[link.to].push_back(link);
    }
}

// Có đường đi theo chiều dây từ `from` tới `target` không (kể cả from == target).
bool Graph::reaches(NodeId from, NodeId target) const
{
    std::set<NodeId> seen{from};
    std::vector<NodeId> next{from};
    while (!next.empty()) {
        const NodeId id = next.back();
        next.pop_back();
        if (id == target)
            return true;
        for (const Link& l : linksFrom(id))
            if (!nodes_.at(l.to)->inputs()[l.toPort].nextRound && seen.insert(l.to).second)
                next.push_back(l.to);
    }
    return false;
}
