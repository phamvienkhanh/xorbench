#include "project/history.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

#include "core/evaluator.h"

namespace {

constexpr std::size_t maxSteps = 100;

}  // namespace

bool History::matches(const NodeState& state, const Node& node, const ProjectNode& placed)
{
    // Click vào node mà không kéo có thể làm vị trí lệch một chút vì sai số float.
    if (state.type != placed.type || std::fabs(state.x - placed.x) > 0.01f || std::fabs(state.y - placed.y) > 0.01f
        || state.group != placed.group || state.shape != placed.shape || state.name != node.name() || state.bypassed != node.bypassed())
        return false;
    return std::equal(state.choices.begin(), state.choices.end(), node.choices().begin(),
                      [](int selected, const Choice& choice) { return selected == choice.selected; })
           && std::equal(state.toggles.begin(), state.toggles.end(), node.toggles().begin(),
                         [](bool on, const Toggle& toggle) { return on == toggle.on; })
           && std::equal(state.numbers.begin(), state.numbers.end(), node.numbers().begin(),
                         [](const auto& value, const Number& number) { return value == number.value; })
           && std::equal(state.inputLabels.begin(), state.inputLabels.end(), node.inputs().begin(),
                         [](const std::string& label, const InputPort& input) { return label == input.label; })
           && std::equal(state.outputLabels.begin(), state.outputLabels.end(), node.outputs().begin(),
                         [](const std::string& label, const OutputPort& output) { return label == output.label; })
           && std::equal(state.locals.begin(), state.locals.end(), node.inputs().begin(),
                         [](const Bytes& local, const InputPort& input) { return local == input.local; })
           && state.stored == node.stored();
}

void History::record(const Graph& graph, const std::vector<ProjectNode>& placed)
{
    const Step& last = steps_[current_];
    if (same(last, graph, placed))
        return;
    Step step;
    for (const ProjectNode& p : placed) {
        const Node& node = *graph.nodes().at(p.id);
        const auto old = last.nodes.find(p.id);
        if (old != last.nodes.end() && matches(*old->second, node, p)) {
            step.nodes.insert(*old);
            continue;
        }
        NodeState state{p.type, p.x, p.y, p.group, p.shape, node.name(), {}, {}, {}, {}, {}, {}, node.stored(), node.bypassed()};
        for (const Choice& choice : node.choices())
            state.choices.push_back(choice.selected);
        for (const InputPort& input : node.inputs()) {
            state.locals.push_back(input.local);
            state.inputLabels.push_back(input.label);
        }
        for (const Toggle& toggle : node.toggles())
            state.toggles.push_back(toggle.on);
        for (const Number& number : node.numbers())
            state.numbers.push_back(number.value);
        for (const OutputPort& output : node.outputs())
            state.outputLabels.push_back(output.label);
        step.nodes.emplace(p.id, std::make_shared<const NodeState>(std::move(state)));
    }
    step.links.insert(graph.links().begin(), graph.links().end());
    ++version_;

    steps_.erase(steps_.begin() + static_cast<std::ptrdiff_t>(current_) + 1, steps_.end());
    steps_.push_back(std::move(step));
    if (steps_.size() > maxSteps + 1)
        steps_.erase(steps_.begin());
    current_ = steps_.size() - 1;
}

void History::reset(const Graph& graph, const std::vector<ProjectNode>& placed)
{
    record(graph, placed);
    ++version_;
    steps_ = {Step(steps_[current_])};
    current_ = 0;
    saved_ = steps_[0];
}

void History::markSaved(const Graph& graph, const std::vector<ProjectNode>& placed)
{
    record(graph, placed);
    saved_ = steps_[current_];
}

bool History::isSaved(const Graph& graph, const std::vector<ProjectNode>& placed) const
{
    return saved_ && same(*saved_, graph, placed);
}

bool History::same(const Step& step, const Graph& graph, const std::vector<ProjectNode>& placed)
{
    if (placed.size() != step.nodes.size() || graph.links().size() != step.links.size())
        return false;
    return std::all_of(placed.begin(), placed.end(),
                       [&](const ProjectNode& p) {
                           const auto it = step.nodes.find(p.id);
                           return it != step.nodes.end() && matches(*it->second, *graph.nodes().at(p.id), p);
                       })
           && std::all_of(graph.links().begin(), graph.links().end(),
                          [&](const Link& link) { return step.links.contains(link); });
}

void History::undo(Graph& graph, std::vector<ProjectNode>& placed, const std::vector<NodeType>& types)
{
    if (canUndo())
        goTo(current_ - 1, graph, placed, types);
}

void History::redo(Graph& graph, std::vector<ProjectNode>& placed, const std::vector<NodeType>& types)
{
    if (canRedo())
        goTo(current_ + 1, graph, placed, types);
}

void History::goTo(std::size_t step, Graph& graph, std::vector<ProjectNode>& placed, const std::vector<NodeType>& types)
{
    if (step >= steps_.size() || step == current_)
        return;
    ++version_;
    current_ = step;
    apply(steps_[step], graph, placed, types);
}

// Tên người dùng đặt, không có thì tên loại node. Với ghi chú thì name là cả nội dung.
std::string History::nameOf(const NodeState& state, const std::vector<NodeType>& types)
{
    return state.name.empty() || types[state.type].icon == NodeIcon::Note ? types[state.type].name : state.name;
}

// Một node có ở cả hai bước nhưng khác nhau.
std::string History::describeChange(const NodeState& before, const NodeState& after, const std::vector<NodeType>& types)
{
    if (before.type != after.type)
        return "Change " + nameOf(before, types) + " to " + types[after.type].name;
    if (before.name != after.name)
        return types[after.type].icon == NodeIcon::Note ? "Edit a note"
               : after.name.empty()                     ? "Remove the name of " + types[after.type].name
                                                        : "Rename " + nameOf(before, types) + " to " + after.name;

    if (before.bypassed != after.bypassed)
        return (after.bypassed ? "Bypass " : "Stop bypassing ") + nameOf(after, types);

    // Tên của thuộc tính lấy từ một node mới; port thêm sau này thì node mới không có.
    const std::unique_ptr<Node> node = types[after.type].make();
    const std::string name = nameOf(after, types);
    const auto changed = [](const auto& a, const auto& b) {
        std::size_t i = 0;
        while (i < a.size() && i < b.size() && a[i] == b[i])
            ++i;
        return i;
    };
    if (const std::size_t i = changed(before.choices, after.choices); i < after.choices.size() && i < node->choices().size()) {
        const Choice& choice = node->choices()[i];
        const auto option = static_cast<std::size_t>(after.choices[i]);
        return name + ": " + choice.label + (option < choice.options.size() ? " " + choice.options[option] : "");
    }
    if (const std::size_t i = changed(before.toggles, after.toggles); i < after.toggles.size() && i < node->toggles().size())
        return name + ": " + node->toggles()[i].label + (after.toggles[i] ? " on" : " off");
    if (const std::size_t i = changed(before.locals, after.locals); i < after.locals.size())
        return "Edit " + (i < node->inputs().size() ? node->inputs()[i].name + " of " : "") + name;
    if (before.stored != after.stored)
        return (types[after.type].group.empty() ? "Edit " : "New value in ") + name;
    if (before.inputLabels != after.inputLabels || before.outputLabels != after.outputLabels)
        return "Rename a port of " + name;
    if (before.numbers != after.numbers)
        return types[after.type].icon == NodeIcon::Note    ? "Resize a note"
               : types[after.type].icon == NodeIcon::Party ? "Resize " + name
                                                           : "Edit " + name;
    if (before.group != after.group)
        return "Move " + name + " to another group";
    if (before.shape.flipped != after.shape.flipped)
        return "Flip the ports of " + name;
    return (before.shape != after.shape ? "Resize " : "Move ") + name;
}

std::string History::describe(std::size_t step, const std::vector<NodeType>& types) const
{
    if (step == 0)
        return "Start";
    const Step& before = steps_[step - 1];
    const Step& after = steps_[step];

    // Nhóm được thêm hay xóa cùng những gì bên trong thì chỉ kể nhóm.
    const auto missing = [](const Step& from, const Step& in) {
        std::vector<const NodeState*> found;
        for (const auto& [id, state] : from.nodes)
            if (!in.nodes.contains(id) && (!from.nodes.contains(state->group) || in.nodes.contains(state->group)))
                found.push_back(state.get());
        return found;
    };
    const auto names = [&](const std::vector<const NodeState*>& states) {
        return states.size() == 1 ? nameOf(*states[0], types) : std::to_string(states.size()) + " nodes";
    };
    std::vector<std::pair<const NodeState*, const NodeState*>> changed;
    bool regrouped = false;
    bool moved = true;
    for (const auto& [id, state] : after.nodes) {
        const auto old = before.nodes.find(id);
        if (old == before.nodes.end() || old->second == state)
            continue;
        changed.emplace_back(old->second.get(), state.get());
        regrouped = regrouped || old->second->group != state->group;
        moved = moved && describeChange(*old->second, *state, types).starts_with("Move ");
    }
    const std::vector<const NodeState*> added = missing(after, before);
    const std::vector<const NodeState*> removed = missing(before, after);
    if (regrouped && !added.empty())
        return "Group nodes" + (added[0]->name.empty() ? "" : " as " + added[0]->name);
    if (regrouped && !removed.empty())
        return "Ungroup " + names(removed);
    if (!added.empty())
        return "Add " + names(added);
    if (!removed.empty())
        return "Delete " + names(removed);
    if (changed.size() == 1)
        return describeChange(*changed[0].first, *changed[0].second, types);
    if (!changed.empty())
        return (moved ? "Move " : "Change ") + std::to_string(changed.size()) + " nodes";

    const auto wires = [&](const Step& from, const Step& in, const char* one, const char* between, const char* many) -> std::string {
        std::vector<Link> found;
        std::set_difference(from.links.begin(), from.links.end(), in.links.begin(), in.links.end(), std::back_inserter(found));
        if (found.empty())
            return {};
        if (found.size() > 1)
            return many + std::to_string(found.size()) + " wires";
        return one + nameOf(*from.nodes.at(found[0].from), types) + between + nameOf(*from.nodes.at(found[0].to), types);
    };
    const std::string connected = wires(after, before, "Connect ", " to ", "Connect ");
    return !connected.empty() ? connected : wires(before, after, "Disconnect ", " from ", "Disconnect ");
}

void History::apply(const Step& step, Graph& graph, std::vector<ProjectNode>& placed,
                    const std::vector<NodeType>& types)
{
    // Sau khi import, một id có thể thuộc về node loại khác.
    std::erase_if(placed, [&](const ProjectNode& p) {
        const auto it = step.nodes.find(p.id);
        if (it != step.nodes.end() && it->second->type == p.type)
            return false;
        graph.remove(p.id);
        return true;
    });

    std::vector<std::pair<Node*, int>> turnOn;
    for (const auto& [id, state] : step.nodes) {
        auto it = std::find_if(placed.begin(), placed.end(), [&](const ProjectNode& p) { return p.id == id; });
        if (it == placed.end()) {
            graph.restore(id, types[state->type].make());
            it = placed.insert(placed.end(), ProjectNode{id, state->type, 0, 0});
        }
        it->x = state->x;
        it->y = state->y;
        it->group = state->group;
        it->shape = state->shape;

        Node& node = *graph.find(id);
        node.setName(state->name);
        node.setBypassed(state->bypassed);
        for (int i = 0; i < static_cast<int>(state->choices.size()); ++i)
            if (node.choices()[i].selected != state->choices[i])
                node.setChoice(i, state->choices[i]);
        for (int i = 0; i < static_cast<int>(state->locals.size()); ++i)
            if (node.inputs()[i].local != state->locals[i])
                node.setLocal(i, state->locals[i]);
        for (int i = 0; i < static_cast<int>(state->toggles.size()); ++i) {
            if (node.toggles()[i].on == state->toggles[i])
                continue;
            if (state->toggles[i] && node.toggles()[i].actsOutside)
                turnOn.emplace_back(&node, i);
            else
                node.setToggle(i, state->toggles[i]);
        }
        for (int i = 0; i < static_cast<int>(state->numbers.size()); ++i)
            if (node.numbers()[i].value != state->numbers[i])
                node.setNumber(i, state->numbers[i]);
        for (int i = 0; i < static_cast<int>(state->inputLabels.size()); ++i)
            if (node.inputs()[i].label != state->inputLabels[i])
                node.setInputLabel(i, state->inputLabels[i]);
        for (int i = 0; i < static_cast<int>(state->outputLabels.size()); ++i)
            if (node.outputs()[i].label != state->outputLabels[i])
                node.setOutputLabel(i, state->outputLabels[i]);
        if (node.stored() != state->stored)
            node.setStored(state->stored);
    }

    const std::vector<Link> links = graph.links();
    for (const Link& link : links)
        if (!step.links.contains(link))
            graph.disconnect(link.to, link.toPort);
    for (const Link& link : step.links)
        if (graph.linkTo(link.to, link.toPort) == nullptr)
            graph.connect(link.from, link.fromPort, link.to, link.toPort);

    // Bật Auto write sau khi node đã thấy dữ liệu, để việc khôi phục node không ghi đè file.
    evaluate(graph);
    for (const auto& [node, toggle] : turnOn)
        node->restoreToggle(toggle);
}
