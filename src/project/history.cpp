#include "project/history.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "core/evaluator.h"

namespace {

constexpr std::size_t maxSteps = 100;

}  // namespace

bool History::matches(const NodeState& state, const Node& node, const ProjectNode& placed)
{
    // Click vào node mà không kéo có thể làm vị trí lệch một chút vì sai số float.
    if (state.type != placed.type || std::fabs(state.x - placed.x) > 0.01f || std::fabs(state.y - placed.y) > 0.01f
        || state.group != placed.group || state.shape != placed.shape || state.name != node.name())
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
        NodeState state{p.type, p.x, p.y, p.group, p.shape, node.name(), {}, {}, {}, {}, {}, {}, node.stored()};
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
    if (!canUndo())
        return;
    ++version_;
    apply(steps_[--current_], graph, placed, types);
}

void History::redo(Graph& graph, std::vector<ProjectNode>& placed, const std::vector<NodeType>& types)
{
    if (!canRedo())
        return;
    ++version_;
    apply(steps_[++current_], graph, placed, types);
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
