#include "core/evaluator.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <set>
#include <utility>

void evaluate(Graph& graph)
{
    static std::atomic<std::uint64_t> clock = 0;  // các nhóm lặp cũng tính ở luồng khác
    graph.dropHiddenLinks();
    for (const auto& entry : graph.nodes())
        entry.second->pollJob();
    // Hầu hết các lần gọi là khi không có gì đổi.
    if (std::none_of(graph.nodes().begin(), graph.nodes().end(), [](const auto& entry) { return entry.second->dirty_; }))
        return;
    std::set<NodeId> visited;

    const auto visit = [&](const auto& self, NodeId id) -> void {
        if (!visited.insert(id).second)
            return;
        // Chép ra trước: tính node phía trước có thể làm đổi danh sách dây.
        std::vector<NodeId> sources;
        const std::vector<InputPort>& inputs = graph.find(id)->inputs();
        for (int i = 0; i < static_cast<int>(inputs.size()); ++i)
            if (const Link* link = graph.linkTo(id, i); link != nullptr && !inputs[i].nextRound)
                sources.push_back(link->from);
        for (const NodeId source : sources)
            self(self, source);

        Node& node = *graph.find(id);
        if (!node.dirty_)
            return;
        node.dirty_ = false;
        node.computed_ = ++clock;

        std::vector<bool> connected(node.inputs().size(), false);
        for (int i = 0; i < static_cast<int>(node.inputs().size()); ++i) {
            const Link* link = graph.linkTo(id, i);
            if (link == nullptr) {
                if (*node.inputValues_[i] != node.inputs()[i].local)
                    node.inputValues_[i] = share(node.inputs()[i].local);
                continue;
            }
            const Node& source = *graph.find(link->from);
            connected[i] = true;
            if (node.inputs()[i].nextRound) {
                node.inputValues_[i] = share({});
                continue;
            }
            node.inputValues_[i] =
                convert(source.outputValues_[link->fromPort], source.outputs()[link->fromPort].type, node.inputs()[i].type);
        }
        const int through = node.bypassed_ ? node.bypassInput() : -1;
        bool waiting = false;
        bool inactive = false;
        for (int i = 0; i < static_cast<int>(node.inputs().size()); ++i) {
            node.inputStates_[i] = OutputState::Ready;
            if (!connected[i] || node.inputs()[i].nextRound)
                continue;
            const Link* link = graph.linkTo(id, i);
            const OutputState state = graph.find(link->from)->outputState(link->fromPort);
            node.inputStates_[i] = state;
            if (through >= 0 ? i != through : !node.needsInput(i))
                continue;
            waiting = waiting || state == OutputState::Waiting;
            inactive = inactive || state == OutputState::Inactive;
        }

        std::vector<Bytes> out(node.outputs().size());
        node.inactive_ = inactive;
        node.waiting_ = waiting && !inactive;
        node.outputStates_.assign(out.size(), inactive  ? OutputState::Inactive
                                              : waiting ? OutputState::Waiting
                                                        : OutputState::Ready);
        node.status_.clear();
        node.error_.clear();
        node.keyInfo_.clear();
        if (!waiting && !inactive && through >= 0) {
            node.passed_[0] = convert(node.inputValues_[through], node.inputs()[through].type, node.outputs()[0].type);
            std::fill(node.outputStates_.begin() + 1, node.outputStates_.end(), OutputState::Inactive);
            node.status_ = "Bypassed";
        } else if (!waiting && !inactive) {
            node.computeOrStart(connected, out);
        }
        if (!node.inputMoves_.empty()) {
            graph.moveInputs(id, node.inputMoves_);
            node.inputMoves_.clear();
            graph.dropHiddenLinks();
            node.passed_.assign(node.passed_.size(), nullptr);
            visited.erase(id);
            self(self, id);
            return;
        }
        if (!node.outputMoves_.empty()) {
            // Sửa dây ngay, trước khi node phía sau đọc nhầm output.
            graph.moveOutputs(id, node.outputMoves_);
            graph.dropHiddenLinks();
            node.outputMoves_.clear();
        }
        bool changed = false;
        for (std::size_t i = 0; i < out.size(); ++i) {
            const SharedBytes passed = std::exchange(node.passed_[i], nullptr);
            SharedBytes value = !node.error_.empty() ? share({}) : passed != nullptr ? passed : share(std::move(out[i]));
            if (value == node.outputValues_[i] || *value == *node.outputValues_[i])
                continue;
            node.outputValues_[i] = std::move(value);
            changed = true;
        }
        if (changed)
            ++node.revision_;

        if (std::exchange(node.keepDependents_, false))
            return;
        for (const Link& link : graph.linksFrom(id))
            if (!graph.find(link.to)->inputs()[link.toPort].nextRound)
                graph.find(link.to)->dirty_ = true;
    };

    for (const auto& entry : graph.nodes())
        visit(visit, entry.first);
}
