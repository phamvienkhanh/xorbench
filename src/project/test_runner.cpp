#include "project/test_runner.h"

#include <algorithm>
#include <chrono>

#include "core/state.h"
#include "project/group.h"

namespace {

TestOutcome runTest(const GroupCall& call, const TestVector& test, const std::vector<TestPort>& inputs, const std::vector<TestPort>& outputs,
                    RepeatProgress& progress)
{
    TestOutcome outcome;
    std::vector<SharedBytes> values(maxGroupPorts);
    for (const TestPort& port : inputs) {
        const auto value = test.inputs.find(port.slot);
        if (port.type == ValueType::None)  // không nối vào đâu bên trong
            continue;
        if (value == test.inputs.end()) {
            outcome.error = "\"" + port.name + "\" has no value";
            return outcome;
        }
        values[static_cast<std::size_t>(port.slot)] = share(value->second);
    }
    const RepeatResult result = call.run(values, progress);
    outcome.error = result.error;
    int checked = 0;
    for (const TestPort& port : outputs) {
        const auto slot = static_cast<std::size_t>(port.slot);
        const bool ready = result.error.empty() && result.states[slot] == OutputState::Ready;
        if (ready)
            outcome.got[port.slot] = port.type == ValueType::State ? stateData(result.values[slot]) : result.values[slot];
        const auto expected = test.outputs.find(port.slot);
        if (expected == test.outputs.end())
            continue;
        ++checked;
        if (!outcome.error.empty())
            continue;
        const std::string wrong = ready ? differenceText(port.type, expected->second, outcome.got[port.slot]) : "no value";
        if (!wrong.empty())
            outcome.error = "\"" + port.name + "\": " + wrong;
    }
    if (outcome.error.empty() && checked == 0)
        outcome.error = "Nothing to compare: fill in an output";
    return outcome;
}

}  // namespace

std::vector<TestPort> testPorts(const Graph& graph, const std::vector<ProjectNode>& placed, NodeId group, bool inputs)
{
    const Node& end = *graph.nodes().at(endOf(graph, placed, group, inputs ? GroupRole::Inputs : GroupRole::Outputs));
    std::vector<TestPort> ports;
    for (int i = 0; i < maxGroupPorts; ++i) {
        if (inputs ? !end.inputs()[i].visible : !end.outputs()[i].visible)
            continue;
        const ValueType type = inputs ? end.inputs()[i].type : end.outputs()[i].type;
        ports.push_back({i, inputs ? end.inputs()[i].shownName() : end.outputs()[i].shownName(), type});
        if (!inputs || type != ValueType::State)
            continue;
        // Chưa có state nào nối vào thì lấy hình dạng đã dùng trong bảng.
        ports.back().shape = shapeOf(end.inputValue(i));
        if (ports.back().shape)
            continue;
        for (const TestVector& test : loadTests(graph.nodes().at(group)->stored()))
            if (const auto value = test.inputs.find(i); !ports.back().shape && value != test.inputs.end())
                ports.back().shape = shapeOf(value->second);
    }
    return ports;
}

TestVector currentTest(const Graph& graph, const std::vector<ProjectNode>& placed, NodeId group)
{
    TestVector test;
    const Node& in = *graph.nodes().at(endOf(graph, placed, group, GroupRole::Inputs));
    const Node& out = *graph.nodes().at(endOf(graph, placed, group, GroupRole::Outputs));
    for (const TestPort& port : testPorts(graph, placed, group, true))
        if (in.outputState(port.slot) == OutputState::Ready)
            test.inputs[port.slot] = in.inputValue(port.slot);
    for (const TestPort& port : testPorts(graph, placed, group, false))
        if (out.outputState(port.slot) == OutputState::Ready)
            test.outputs[port.slot] = port.type == ValueType::State ? stateData(out.outputValue(port.slot)) : out.outputValue(port.slot);
    return test;
}

TestRunner::~TestRunner()
{
    for (auto& [id, group] : groups_)
        if (group.job)
            group.job->progress->cancel = true;  // future chờ việc kết thúc khi bị hủy
}

bool TestRunner::finished(const Job& job)
{
    return job.results.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
}

void TestRunner::update(const Graph& graph, const std::vector<ProjectNode>& placed, const std::vector<NodeType>& types)
{
    std::erase_if(left_, finished);
    std::erase_if(groups_, [&](auto& entry) {
        const auto node = graph.nodes().find(entry.first);
        if (node != graph.nodes().end() && !node->second->stored().empty())
            return false;
        if (entry.second.job) {
            entry.second.job->progress->cancel = true;
            left_.push_back(std::move(*entry.second.job));
        }
        return true;
    });
    for (const ProjectNode& p : placed) {
        const Node& shell = *graph.nodes().at(p.id);
        if (shell.groupRole() != GroupRole::Shell || shell.stored().empty())
            continue;
        Group& group = groups_[p.id];
        if (group.job && finished(*group.job)) {
            Results results = group.job->results.get();
            if (!group.job->progress->cancel) {
                group.done = std::move(results);
                group.doneKey = std::move(group.job->key);
            }
            group.job.reset();
            group.computed = 0;  // xem lại nội dung, có thể đã đổi trong lúc chạy
        }
        std::uint64_t computed = 0;
        for (const NodeId id : withContents(placed, {p.id}))
            computed = std::max(computed, graph.nodes().at(id)->computed());
        if (computed == group.computed)
            continue;
        group.computed = computed;
        auto call = std::make_shared<const GroupCall>(graph, placed, types, p.id);
        group.key = call->key() + "\n" + toString(shell.stored());
        if (group.job && group.job->key != group.key)
            group.job->progress->cancel = true;
        if (group.job || group.key == group.doneKey)
            continue;
        const auto progress = std::make_shared<RepeatProgress>();
        group.job = Job{group.key, progress, std::async(std::launch::async, [call, progress, tests = loadTests(shell.stored()),
                                                                          inputs = testPorts(graph, placed, p.id, true),
                                                                          outputs = testPorts(graph, placed, p.id, false)] {
            Results results;
            results.outcomes.resize(tests.size());
            inParallel(static_cast<std::int64_t>(tests.size()), *progress, [&](std::int64_t i) {
                const auto index = static_cast<std::size_t>(i);
                results.outcomes[index] = runTest(*call, tests[index], inputs, outputs, *progress);
                return true;
            });
            results.passed = static_cast<int>(std::count_if(results.outcomes.begin(), results.outcomes.end(), [](const TestOutcome& o) { return o.error.empty(); }));
            return results;
        })};
    }
}

const TestRunner::Results* TestRunner::results(NodeId group) const
{
    const auto found = groups_.find(group);
    return found != groups_.end() && found->second.key == found->second.doneKey && !found->second.key.empty() ? &found->second.done : nullptr;
}

bool TestRunner::busy() const
{
    return !left_.empty() || std::any_of(groups_.begin(), groups_.end(), [](const auto& entry) { return entry.second.job.has_value(); });
}
